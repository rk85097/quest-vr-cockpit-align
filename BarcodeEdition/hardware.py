import csv
import ctypes as c
from ctypes import wintypes as w
import json
import os
import re
import queue
import subprocess
import threading
import time
import uuid
import weakref
from contextlib import contextmanager

from accuracy_run import env
from alignment import WIDTH, accepted
from measure_pose import capture, root

PACKAGE = "local.cockpitalign.qrtest"


class ScanCancel(threading.Event):
    """The Python worker and its native helpers share one stop signal per scan."""
    kernel = c.WinDLL("kernel32", use_last_error=True)
    kernel.CreateEventW.argtypes = [c.c_void_p,w.BOOL,w.BOOL,w.LPCWSTR]
    kernel.CreateEventW.restype = w.HANDLE
    kernel.SetEvent.argtypes = [w.HANDLE]
    kernel.CloseHandle.argtypes = [w.HANDLE]

    def __init__(self):
        super().__init__()
        self.name = "Local\\CockpitQR.Stop." + uuid.uuid4().hex
        self.handle = self.kernel.CreateEventW(None, True, False, self.name)
        if not self.handle:
            raise c.WinError(c.get_last_error())
        weakref.finalize(self, self.kernel.CloseHandle, self.handle)

    def set(self):
        self.kernel.SetEvent(self.handle)
        super().set()


def focused_entry(pid):
    rows = run([root/"output/FocusWatch.exe", str(pid), "0"], 4).splitlines()
    if len(rows) == 2:
        values = rows[1].split(",")
        if len(values) == 9 and values[5] == "1":
            return tuple(map(int,values[6:9]))
    return None


def run(args, timeout, input_text=None):
    completed = subprocess.run(args, text=True, capture_output=True, errors="replace", env=env,
                               input=input_text, timeout=timeout, creationflags=subprocess.CREATE_NO_WINDOW)
    if completed.returncode:
        raise RuntimeError((completed.stderr.strip() or completed.stdout.strip() or "Command failed.")[-400:])
    return completed.stdout.strip()


def shell(*args, timeout=8):
    return run([root/"tools/adb/adb.exe", "-P", "5041", "-d", "shell", *args], timeout)


def voice(word):
    shell("am", "broadcast", "--async", "-f", "0x20", "-n", PACKAGE+"/.VoiceCue",
          "--es", "prompt", "qr"+word)


def pilot_pid():
    rows = csv.reader(run(["tasklist.exe", "/FO", "CSV", "/NH", "/FI",
                           "IMAGENAME eq FlightSimulator2024.exe"], 6).splitlines())
    matches = [r for r in rows if len(r)>1 and r[0].lower()=="flightsimulator2024.exe"]
    if len(matches) != 1:
        raise ValueError("Start MSFS 2024 and enter VR in the cockpit pilot view.")
    return int(matches[0][1])


def native(pid, action, plan=None):
    args = [root/"output/SeatTrial.exe", action, str(pid)]
    if plan is not None:
        args.append("-")
    return json.loads(run(args, 42 if action=="restore" else 12,
                          json.dumps(plan,allow_nan=False) if plan is not None else None))


def stopped(cancel):
    if cancel.is_set():
        raise InterruptedError("Cancelled.")


def manual(pid, cancel, prompt, progress, approvals):
    args = [root/"output/SeatTrial.exe", "manual", str(pid)]
    with subprocess.Popen(args, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, env=env,
                          creationflags=subprocess.CREATE_NO_WINDOW) as proc:
        lines = queue.Queue()
        def read_output():
            try:
                for line in proc.stdout:
                    lines.put(line)
            finally:
                lines.put(None)
        reader_thread = threading.Thread(target=read_output, daemon=True)
        reader_thread.start()
        try:
            first = lines.get(timeout=12)
            if not first or first.strip() != "LISTENING":
                raise ValueError(proc.stderr.read().strip() or "Enter the pilot view.")
            stopped(cancel)
            prompt()
            requested = None
            while True:
                stopped(cancel)
                try:
                    serial = approvals.get_nowait()
                except queue.Empty:
                    pass
                else:
                    proc.stdin.write(f"{serial}\n")
                    proc.stdin.flush()
                    requested = serial
                try:
                    line = lines.get(timeout=.08)
                except queue.Empty:
                    continue
                if line is None:
                    raise ValueError(proc.stderr.read().strip() or "Manual reset observer stopped.")
                event = json.loads(line)
                if "state" in event:
                    progress(event["state"],event["serial"])
                elif (requested is not None and event.get("approvedReset")==requested
                      and "seat" in event and "basis" in event and proc.wait(timeout=3)==0):
                    return event
        finally:
            if proc.poll() is None:
                proc.kill()
            proc.wait()
            reader_thread.join()


def vd_component():
    state = shell("dumpsys", "activity", "activities")
    m = re.search(r"^\s*mFocusedApp=ActivityRecord\{[^\n]*?\bu\d+\s+(VirtualDesktop\.Android/[\w.$]+)", state, re.M)
    if not m:
        raise ValueError("Bring Virtual Desktop and the MSFS cockpit into view on the Quest, then retry.")
    return m[1]


def ensure_restore_voice():
    # The signed in-place update preserves the existing Quest camera permission.
    details = shell("dumpsys","package",PACKAGE)
    version = re.search(r"\bversionCode=(\d+)",details)
    if not version:
        raise ValueError("The Quest QR reader is missing. Install Cockpit-QR-Test.apk on the headset.")
    if int(version[1]) < 9:
        result = run([root/"tools/adb/adb.exe","-P","5041","-d","install","-r",
                      root/"output/Cockpit-QR-Test.apk"],45)
        if "Success" not in result:
            raise ValueError("Quest reader update failed. Reconnect the Quest USB cable and retry.")


@contextmanager
def reader(pid, cancel):
    stopped(cancel)
    component = vd_component()
    start = int(shell("date", "+%s%3N"))
    # The same dedicated package owns both the standalone test and scan service.
    shell("am", "force-stop", PACKAGE)
    try:
        try:
            shell("am", "start", "-W", "--ez", "begin", "true", "--ez", "temporary", "true",
                  "-n", PACKAGE+"/.ReaderActivity")
            for _ in range(22):
                stopped(cancel)
                try:
                    log = shell("run-as", PACKAGE, "head", "-n", "15", "files/last-run.txt")
                    if any(" STREAM" in line and int(line.split()[1]) >= start for line in log.splitlines()):
                        break
                except RuntimeError:
                    pass
                cancel.wait(.18)
            else:
                raise ValueError("Quest camera did not start. Check camera permission for Cockpit QR Test.")
        finally:
            shell("am", "start", "-W", "--activity-reorder-to-front", "-n", component)
        for _ in range(18):
            stopped(cancel)
            if focused_entry(pid):
                vd_component()
                break
            cancel.wait(.35)
        else:
            raise ValueError("Return to MSFS VR in Virtual Desktop and retry.")
        yield
    finally:
        shell("am", "force-stop", PACKAGE)
        shell("run-as", PACKAGE, "rm", "-f", "files/last-run.txt")


def observe(pid, card, cancel, prompt):
    stopped(cancel)
    prompt("Look at card "+card+" from your seat. Hold still.", card.lower())
    deadline = time.monotonic()+65
    reminder = time.monotonic()+10
    tag = " POINTS " if card=="A" else " POINTSB "
    while time.monotonic() < deadline:
        stopped(cancel)
        lines = shell("run-as", PACKAGE, "tail", "-n", "18", "files/last-run.txt")
        now = int(shell("date", "+%s%3N"))
        if any(tag in line and 0 <= now-int(line.split()[1]) < 1400 for line in lines.splitlines()):
            try:
                result = capture(pid, WIDTH, marker=card, brief=True, cancel=cancel)
                stopped(cancel)
                if accepted(result):
                    return result
            except (ValueError, StopIteration):
                pass
        if time.monotonic() >= reminder:
            prompt("Keep all of card "+card+" visible and hold still.", "missing"+card.lower())
            reminder = time.monotonic()+13
        cancel.wait(.35)
    raise ValueError("Card "+card+" could not be measured steadily from the seat. Check its angle and retry.")
