import math
import json
import queue
import subprocess
import threading
import uuid
from collections import deque

import hardware as hw
from alignment import candidate, require_same, restore_plan, save, seat_matrix, validate
from measure_pose import gap, np

MOVES = {"left": (0,-1), "right": (0,1), "down": (1,-1), "up": (1,1),
         "forward": (2,-1), "back": (2,1), "yawLeft": (3,1), "yawRight": (3,-1)}
STEPS = ((10,1), (1,.1), (.25,.025))
LABELS = {"start":"Fresh barcode setup", "confirmSpace":"Use this reset", "restore":"Restore from cards", "aligned":"Cockpit aligned — scan cards",
          "save":"Save alignment", "backToTune":"Adjust the view", "cancel":"Discard setup", "stop":"Stop capture",
          "left":"Move left", "right":"Move right", "up":"Move up", "down":"Move down", "forward":"Move forward",
          "back":"Move back", "yawLeft":"Turn left", "yawRight":"Turn right", "step":"Change step",
          "reset":"Reset adjustments", "undo":"Undo"}


class Workflow:
    def __init__(self, data):
        self.data = data
        self.path = data/"barcode-profile.json"
        self.profile = None
        self.reader_updated = False
        self.operation = self.restart = None
        self.closing = False
        self.lock = threading.RLock()
        self.phase = "Ready"
        self.message = "Enter VR in the cockpit pilot view and select Fresh barcode setup."
        self.key = uuid.uuid4().hex[:12]
        self.revision = 0
        self.recent = deque(maxlen=96)
        self.cancellable = False
        self.cancel = threading.Event()
        self.manual_serial = None
        self.worker = None
        self.setup = self.proposal = None
        self.history = []
        self.step = 0
        if self.path.exists():
            try:
                self.profile = validate(json.loads(self.path.read_text(encoding="utf-8")))
                self.message = "In the VR pilot seat, press Space to start or restart the scan, or select Restore from cards."
            except (ValueError, KeyError, TypeError, OSError):
                self.message = "The saved barcode calibration could not be read. Start a fresh setup."

    @property
    def busy(self):
        return self.operation is not None

    def actions(self):
        if self.closing:
            return []
        if self.busy:
            if self.restart:
                return ["stop"]
            if self.phase=="Manual Spacebar" and self.manual_serial is not None and not self.cancel.is_set():
                return ["confirmSpace","stop"]
            return ["stop"] if self.cancellable and not self.cancel.is_set() else []
        if self.phase == "Tune viewpoint":
            return ["aligned", *MOVES, "step", *(["undo","reset"] if self.history else []), "cancel"]
        if self.phase == "Review setup":
            return ["save","backToTune","cancel"]
        return (["restore"] if self.profile else []) + ["start"]

    def state(self):
        with self.lock:
            actions = self.actions()
            mm, deg = STEPS[self.step]
            return dict(phase=self.phase, message=self.message, ticket=f"{self.key}-{self.revision}",
                        actions=[[a, LABELS[a]] for a in actions], step=f"{mm:g} mm / {deg:g}°",
                        hasProfile=bool(self.profile), verified=bool(self.profile and self.profile["verified"]))

    def update(self, phase, message):
        with self.lock:
            self.phase, self.message = phase, message
            self.revision += 1

    def say(self, phase, message, word):
        self.update(phase, message)
        hw.voice(word)

    def announce(self, word):
        # Saving or recording a visual result has already succeeded, even if USB disconnects.
        try:
            hw.voice(word)
        except (OSError, RuntimeError, subprocess.TimeoutExpired):
            pass

    def request(self, req):
        with self.lock:
            action, ident = req.get("action"), req.get("id")
            if (req.get("v")==1 and isinstance(ident,str) and 0<len(ident)<=96 and action!="status"
                    and ident not in self.recent and req.get("ticket")==self.state()["ticket"]
                    and action in self.actions()):
                self.recent.append(ident)
                self.revision += 1
                if action=="stop":
                    self.restart = None
                    self.cancel.set()
                    self.message = "Stopping the current measurement…"
                elif action=="confirmSpace":
                    self.approvals.put(self.manual_serial)
                    self.manual_serial = None
                    self.message = "Confirming your last reset…"
                elif action=="step":
                    self.step = (self.step+1)%len(STEPS)
                elif action=="backToTune":
                    self.proposal = None
                    self.update("Tune viewpoint", "Adjust the viewpoint, then select Cockpit aligned.")
                else:
                    self.start_worker(action)
            return dict(self.state(), id=ident)

    def start_worker(self, action, space_pid=None):
        self.cancel = hw.ScanCancel() if action in ("restore","aligned") else threading.Event()
        self.operation = action
        self.cancellable = action in ("start","aligned","restore")
        self.worker = threading.Thread(target=self.execute, args=(action,self.phase,space_pid),daemon=True)
        self.worker.start()

    def shutdown(self):
        with self.lock:
            self.closing = True
            self.restart = None
            if self.cancellable:
                self.cancel.set()

    def on_space(self, pid):
        with self.lock:
            if self.closing:
                return
            if self.operation == "restore":
                self.restart = pid
                self.cancel.set()
                self.update("Restarting scan","Spacebar received. Stopping the previous restore to restart at card A.")
            elif "restore" in self.actions():
                self.revision += 1
                self.start_worker("restore",pid)

    def manual_progress(self, state, serial):
        messages = {
            "pending":"Checking your latest Spacebar reset…",
            "ready":"Reset captured. Press Space again to adjust, or select Use this reset to fine-tune.",
            "retry":"MSFS did not confirm that reset. Face along the cockpit and press Space again."
        }
        with self.lock:
            self.manual_serial = serial if state=="ready" else None
            self.update("Manual Spacebar",messages[state])

    def ensure_mapping(self):
        now = hw.native(self.pid,"mapping")
        require_same(self.setup,now)
        expected = seat_matrix(self.setup["basis"]) @ np.linalg.inv(seat_matrix(self.target))
        drift = gap(expected,seat_matrix(now["mapping"]))
        if drift[0] > .5 or drift[1] > .05:
            raise ValueError("The active camera correction changed. Discard this setup and start fresh.")

    def tune(self, target, move):
        plan = dict(self.setup, initial=self.setup["seat"], target=target, move=move)
        return hw.native(self.pid,"tune",plan)["target"]

    def read_pair(self, now):
        readings = {}
        with hw.reader(self.pid,self.cancel):
            for card in ("A","B"):
                readings[card] = hw.observe(self.pid,card,self.cancel,
                    lambda msg,word: self.say("Reading card "+card,msg,word))
                if list(map(int,readings[card]["meta"][:5])) != now["epoch"]:
                    raise ValueError("Tracking origin changed during the wall scan. Retry from the cockpit.")
        hw.stopped(self.cancel)
        require_same(now,hw.native(self.pid,"status"))
        return readings

    def execute(self, action, prior, space_pid=None):
        checking_space = space_pid is not None
        try:
            if action=="start":
                self.setup = self.proposal = None
                self.step, self.history = 0,[]
                self.update("Starting setup","Checking pilot view and Quest USB connection…")
                self.pid = hw.pilot_pid()
                hw.native(self.pid,"status")
                hw.vd_component()
                self.manual_serial = None
                self.approvals = queue.Queue()
                self.setup = hw.manual(self.pid,self.cancel,
                    lambda: self.say("Manual Spacebar","Face along the cockpit. Press Space as often as needed, then select Use this reset.","seat"),
                    self.manual_progress,self.approvals)
                hw.stopped(self.cancel)
                self.target = self.setup["seat"]
                self.ensure_mapping()
                self.say("Tune viewpoint","Align the yoke and both ends of the instrument panel. Use these viewpoint controls.","tune")
            elif action in (*MOVES,"undo","reset"):
                self.ensure_mapping()
                target, move = self.target,[0.0]*4
                if action in MOVES:
                    axis,sign = MOVES[action]
                    mm,deg = STEPS[self.step]
                    move[axis] = sign*(math.radians(deg) if axis==3 else mm/1000)
                else:
                    target = self.history[-1] if action=="undo" else self.setup["seat"]
                new = self.tune(target,move)
                if action=="undo":
                    self.history.pop()
                else:
                    self.history = (self.history + [self.target])[-256:]
                self.target = new
                self.update("Tune viewpoint","Adjustment applied. Select Cockpit aligned when the physical and virtual controls match.")
            elif action=="aligned":
                self.ensure_mapping()
                self.update("Starting scans","Starting the headset camera…")
                readings = self.read_pair(self.setup)
                self.ensure_mapping()
                self.proposal = candidate(self.setup,self.target,readings)
                self.say("Review setup","Look forward. If the real and virtual controls still line up, save this calibration.","review")
            elif action=="save":
                self.ensure_mapping()
                save(self.path,self.proposal)
                self.profile = self.proposal
                self.setup = self.proposal = None
                self.update("Ready","Saved. Press Space in the VR pilot seat to restore, or select Restore from cards.")
                self.announce("flying")
            elif action=="cancel":
                # Return the live preview to the user's Spacebar view only within its original context.
                self.update("Discarding setup","Discarding the fresh setup…")
                try:
                    if self.history:
                        self.ensure_mapping()
                        self.tune(self.setup["seat"],[0.0]*4)
                    msg = "Setup discarded."
                except (ValueError, RuntimeError, OSError) as error:
                    msg = "Setup discarded. Could not return the live preview to its starting view. "+str(error)
                self.setup = self.proposal = None
                self.update("Ready",msg)
                self.announce("cancel")
            elif action=="restore":
                hw.stopped(self.cancel)
                if checking_space:
                    self.update("Spacebar received","Waiting for the pilot view and VR tracking to settle…")
                    self.pid = space_pid
                    now = hw.native(self.pid,"space",{"cancelEvent":self.cancel.name})
                else:
                    self.update("Preparing restore","Checking the aircraft, pilot view and Quest reader…")
                    self.pid = hw.pilot_pid()
                    now = hw.native(self.pid,"status")
                hw.stopped(self.cancel)
                checking_space = False
                if not self.reader_updated:
                    hw.ensure_restore_voice()
                    self.reader_updated = True
                readings = self.read_pair(now)
                plan,_ = restore_plan(self.profile,now,readings)
                with self.lock:
                    hw.stopped(self.cancel)
                    self.cancellable = False
                self.say("Aligning","Both cards read successfully. Face forward and hold still. Aligning now.","face")
                hw.stopped(self.cancel)
                result = hw.native(self.pid,"restore",dict(plan,cancelEvent=self.cancel.name))
                if result.get("applied") is not True:
                    raise ValueError("MSFS did not acknowledge the camera correction.")
                with self.lock:
                    hw.stopped(self.cancel)
                    self.update("Aligned","Your saved cockpit alignment is active.")
        except Exception as error:
            if self.restart or self.closing:
                return
            if self.cancel.is_set():
                error = InterruptedError("Cancelled.")
            message = str(error) or type(error).__name__
            if checking_space and not isinstance(error, InterruptedError):
                self.update("Spacebar received", message + " Press Space again when ready.")
                return
            if "device" in message.lower() and ("found" in message.lower() or "unauthorized" in message.lower()):
                message = "Connect the Quest USB cable and allow USB debugging, then retry."
            phase = (prior if action in ("aligned","save",*MOVES,"reset","undo") else "Ready")
            self.update(phase,message)
            cue = "failed"
            if isinstance(error, InterruptedError):
                cue = "cancel"
            elif action=="restore":
                if "disagree" in message: cue = "mismatch"
                elif "could not be measured" in message: cue = "unsteady"
                elif "hold still" in message: cue = "forward"
                elif "origin" in message or "room changed" in message.lower(): cue = "origin"
            self.announce(cue)
        finally:
            with self.lock:
                self.operation = None
                self.cancellable = False
                self.revision += 1
                if self.restart:
                    pid, self.restart = self.restart, None
                    self.start_worker("restore",pid)
                elif action=="restore" and self.cancel.is_set():
                    self.update("Ready","Restore stopped. Press Space or select Restore from cards to retry.")
