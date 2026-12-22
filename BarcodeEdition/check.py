"""Regression checks. Synthetic data only; no headset commands."""
import copy
import json
import math
from pathlib import Path
import subprocess
import sys
import tempfile
import time
import unittest
from unittest.mock import ANY, call, patch
from contextlib import nullcontext

here=Path(__file__).resolve().parent
sys.path.insert(0,str(here.parent/"BarcodePOC"))
from alignment import WIDTH, accepted, candidate, restore_plan, save, seat_matrix
from measure_pose import gap, np, reduce_capture, transform
from wall_trial import yaw
from qr_workflow import Workflow


def pose(x,y,z,angle):
    return dict(position=[x,y,z],quaternion=[0,math.sin(angle/2),0,math.cos(angle/2)])


def wall_poses():
    before = {k: transform(yaw(a), xyz) for k, a, xyz in (
        ("A", .15, [-.4, 1.4, -.95]), ("B", -1.2, [.5, 1.3, -.7]))}
    move = transform(yaw(.83), [.4, -.02, -.2])
    return {"before": {k: m.tolist() for k, m in before.items()},
            "after": {k: (move @ m).tolist() for k, m in before.items()}}


class FreshCalibration(unittest.TestCase):
    def setUp(self):
        self.ctx=dict(aircraft="PMDG",title="737-800",camera=1,epoch=[1,2,3,4,5])
        self.setup=dict(self.ctx,seat=pose(.1,1.3,.2,.12),basis=pose(.1,1.3,.2,.12))
        self.tuned=pose(.023,1.26,.31,.02)
        self.walls={name:dict(marker=name,meta=self.ctx["epoch"],width_mm=WIDTH,samples=12,
                              duration_s=2,p95_mm_deg=[3,.3],card=transform(np.eye(3),[x,1.34,-.8]).tolist())
                    for name,x in (("A",-.38),("B",.43))}
        self.profile=candidate(self.setup,self.tuned,self.walls)

    def test_restore_both_moved_with_approved_tuning(self):
        for angle in (0,.7,-1.5,math.pi):
            moved=transform(yaw(angle),[1,.2,-.7])
            new=copy.deepcopy(self.walls)
            ctx=dict(self.ctx,epoch=[40,2,2,1,2])
            for r in new.values():
                r["card"]=(moved @ r["card"]).tolist()
                r["meta"]=ctx["epoch"]
            plan,stats=restore_plan(self.profile,ctx,new)
            result=transform(yaw(plan["target"][3]),plan["target"][:3])
            self.assertLess(gap(result,moved @ seat_matrix(self.tuned))[0],1e-6)
            self.assertLess(gap(result,moved @ seat_matrix(self.tuned))[1],.00001)
            self.assertLess(gap(seat_matrix(plan["forward"]),moved @ seat_matrix(self.setup["seat"]))[1],.00001)
            self.assertLess(abs(stats["center_spacing_change_mm"]),1e-6)

    def test_refuse_stale_origin_bad_layout_or_motion(self):
        for mutation in ["origin","close","swapped","displaced","unstable"]:
            walls,ctx=copy.deepcopy(self.walls),dict(self.ctx)
            if mutation=="origin": walls["A"]["meta"]=[9]*5
            elif mutation=="close": walls["B"]["card"]=walls["A"]["card"]
            elif mutation=="swapped": walls["B"]["marker"]="A"
            elif mutation=="displaced": walls["B"]["card"][0][3]+=.045
            elif mutation=="unstable": walls["A"]["samples"]=1
            with self.subTest(mutation=mutation), self.assertRaises(ValueError):
                restore_plan(self.profile,ctx,walls)

    def test_two_wall_fit_from_synthetic_card_poses(self):
        poses=wall_poses()
        for prefix in ("before","after"):
            pair={k:dict(self.walls[k],card=poses[prefix][k]) for k in ("A","B")}
            ctx=dict(self.setup,epoch=list(map(int,pair["A"]["meta"][:5])))
            if prefix=="before": doc=candidate(ctx,self.tuned,pair)
            else:
                _,stats=restore_plan(doc,ctx,pair)
                self.assertLess(stats["b_check_mm_deg"][0],3)

    def test_wizard_save_then_restore_without_confirmation(self):
        with tempfile.TemporaryDirectory(dir=here/"build") as tmp, \
             patch("hardware.voice") as voice, patch("hardware.pilot_pid",return_value=42), \
             patch("hardware.ensure_restore_voice"), \
             patch("hardware.vd_component"), patch("hardware.reader",return_value=nullcontext()), \
             patch("hardware.manual",return_value=self.setup), \
             patch("hardware.shell",side_effect=lambda *args: "1000" if args[0]=="date" else
                   "r 1000 0 POINTS 1\nr 1000 0 POINTSB 2"), \
             patch("hardware.capture",side_effect=lambda pid,width,marker,brief,cancel:self.walls[marker]) as capture:
            data=Path(tmp)
            expected=[call(42,WIDTH,marker=k,brief=True,cancel=ANY) for k in "AB"]
            app=Workflow(data)
            camera={"mapping":pose(0,0,0,0)}
            def native(pid,action,plan=None):
                if action=="status": return self.ctx
                if action=="mapping": return dict(self.ctx,**camera)
                if action=="tune":
                    dest=copy.deepcopy(plan["target"])
                    dest["position"][0]-=plan["move"][0]
                    m=seat_matrix(plan["basis"]) @ np.linalg.inv(seat_matrix(dest))
                    camera["mapping"]=pose(*m[:3,3],math.atan2(m[0,2],m[2,2]))
                    return {"target":dest,"mapping":camera["mapping"]}
                if action=="restore": return {"applied":True}
                raise AssertionError(action)
            def click(action):
                ticket=app.state()["ticket"]
                req=dict(v=1,action=action,id=ticket+action,ticket=ticket)
                app.request(req)
                if app.worker: app.worker.join(3)
                self.assertFalse(app.busy)
                before=app.state()
                app.request(req)
                self.assertEqual(app.state(),before)
            with patch("hardware.native",side_effect=native):
                click("start")
                click("right")
                self.assertNotEqual(self.setup["seat"],app.target)
                click("aligned")
                self.assertEqual(capture.call_args_list,expected)
                self.assertFalse(app.path.exists())
                click("save")
                self.assertEqual(app.profile["seat"],app.target)
                self.assertFalse(app.profile["verified"])
                app=Workflow(data)
                original=app.path.read_bytes()
                voice.reset_mock()
                click("restore")
                self.assertEqual(app.phase,"Aligned")
                self.assertEqual(app.actions(),["restore","start"])
                self.assertEqual(voice.call_args_list,[call("a"),call("b"),call("face")])
                self.assertEqual(capture.call_args_list,expected*2)
                self.assertEqual(app.path.read_bytes(),original)
                app=Workflow(data)
                click("restore")
                self.assertEqual(capture.call_args_list,expected*3)
                with patch("hardware.native", side_effect=lambda pid,action,plan=None:
                           {"applied":False} if action=="restore" else self.ctx):
                    click("restore")
                    self.assertEqual(app.phase,"Ready")
                    self.assertIn("did not acknowledge",app.message)
                self.assertEqual(app.path.read_bytes(),original)
                camera["mapping"]=pose(0,0,0,0)
                click("start")
                self.assertEqual(app.phase,"Tune viewpoint")
                click("cancel")
                self.assertEqual(original,app.path.read_bytes())

    def test_spacebar_restarts_and_keeps_only_the_latest_request(self):
        import threading
        from bus import PanelBus
        from hardware import stopped
        with tempfile.TemporaryDirectory(dir=here/"build") as tmp:
            app = Workflow(Path(tmp))
            bus = PanelBus(app)
            def press():
                bus.space_pressed(42)
            def finish():
                deadline = time.monotonic()+4
                while app.busy and time.monotonic()<deadline:
                    app.worker.join(.1)
                self.assertFalse(app.busy,app.state())
            reached_b, release_reader = threading.Event(), threading.Event()
            cards = []
            def observe(pid,card,cancel,prompt):
                cards.append(card)
                if cards == ["A","B"]:
                    reached_b.set()
                    release_reader.wait(3)
                stopped(cancel)
                return self.walls[card]
            applied = []
            def native(pid,action,plan=None):
                if action=="restore":
                    applied.append(plan["cancelEvent"])
                    return {"applied":True}
                return self.ctx
            with patch("hardware.native",side_effect=native), patch("hardware.pilot_pid",return_value=42), \
                 patch("hardware.focused_entry",return_value=None) as old_focus_probe, \
                 patch("hardware.ensure_restore_voice"), patch("hardware.voice") as voice, \
                 patch("hardware.reader",side_effect=lambda *args:nullcontext()), patch("hardware.observe",side_effect=observe):
                press()
                self.assertIsNone(app.worker)
                save(app.path,self.profile)
                app.profile = self.profile
                original = app.path.read_bytes()
                app.phase = "Tune viewpoint"
                press()
                self.assertIsNone(app.worker)
                app.phase = "Ready"
                with patch("hardware.native",side_effect=ValueError("Select the cockpit pilot view")):
                    press()
                    finish()
                voice.assert_not_called()
                self.assertIn("cockpit pilot view",app.message)
                self.assertEqual(app.phase,"Spacebar received")
                self.assertEqual(cards,[])
                press()
                self.assertTrue(reached_b.wait(3))
                first = app.cancel
                self.assertFalse(first.is_set())
                press()
                press()
                self.assertTrue(first.is_set())
                release_reader.set()
                finish()
                self.assertEqual(app.phase,"Aligned")
                self.assertEqual(cards,list("ABAB"))
                self.assertEqual(len(applied),1)
                self.assertNotIn(first.name,applied)
                voice.assert_called_once_with("face")
                press()
                finish()
                self.assertEqual(app.phase,"Aligned")
                self.assertEqual(cards,list("ABABAB"))
                self.assertEqual(len(set(applied)),2)
                old_focus_probe.assert_not_called()
                self.assertEqual(app.path.read_bytes(),original)

    def test_keyboard_registration_independent_of_simconnect(self):
        from unittest.mock import Mock
        from bus import PanelBus
        workflow = Mock()
        bus = PanelBus(workflow)
        self.assertFalse(bus.connected)
        self.assertTrue(bus.open_keyboard())
        try:
            for _ in range(5):
                bus.callback(42)
            self.assertEqual(workflow.on_space.call_count,5)
            self.assertIn("received 5",bus.status)
        finally:
            bus.close_keyboard()

    def test_restart_during_final_camera_command(self):
        import threading
        entered, finished = threading.Event(),threading.Event()
        with tempfile.TemporaryDirectory(dir=here/"build") as tmp:
            app = Workflow(Path(tmp))
            app.profile = self.profile
            def native(pid,action,plan=None):
                if action in ("status","space"):
                    return self.ctx
                if not entered.is_set():
                    entered.set()
                    finished.wait(3)
                return {"applied":True}
            with patch("hardware.pilot_pid",return_value=42), \
                 patch("hardware.native",side_effect=native), patch("hardware.ensure_restore_voice"), \
                 patch("hardware.voice"), patch.object(app,"read_pair",return_value=self.walls) as scan:
                app.request(dict(v=1,action="restore",id="button",ticket=app.state()["ticket"]))
                self.assertTrue(entered.wait(3))
                old = app.worker
                app.on_space(42)
                self.assertTrue(app.cancel.is_set())
                self.assertEqual(scan.call_count,1)
                self.assertIs(app.worker,old)
                finished.set()
                old.join(3)
                app.worker.join(3)
                self.assertFalse(app.busy)
                self.assertEqual(app.phase,"Aligned")
                self.assertEqual(scan.call_count,2)

    def test_cancel_reaches_native_capture(self):
        import os
        from hardware import ScanCancel, root
        stop = ScanCancel()
        args = [root/"output/StageCapture.exe","0","--wall"]
        env = dict(os.environ,COCKPIT_QR_STOP=stop.name)
        # With an open, unsignalled event the helper reaches its missing-simulator check.
        self.assertEqual(subprocess.run(args,env=env,capture_output=True).returncode,3)
        stop.set()
        self.assertEqual(subprocess.run(args,env=env,capture_output=True).returncode,8)

    def test_full_window_optical_readings_restore_seat(self):
        # Use synthetic wall transforms and generated camera observations: exercise the
        # real planar solver, clock/pose matching, stability filters and final seat fit.
        measured=wall_poses()
        first={k:dict(self.walls[k],card=measured["before"][k]) for k in "AB"}
        profile=candidate(self.setup,self.tuned,first)
        clock={k:dict(offset=0,rtt=8,host=h) for k,h in (("start",0),("end",5600))}
        results={}
        for key in "AB":
            wall=np.array(measured["after"][key])
            eye=wall@np.linalg.inv(transform(np.eye(3),[.03,-.01,.75]))
            import cv2
            rv=cv2.Rodrigues(eye[:3,:3])[0].ravel()
            angle=np.linalg.norm(rv)
            q=[*(rv*np.sin(angle/2)/angle),np.cos(angle/2)]
            meta="META,1,2,3,4,5"
            heads=[",".join(map(str,["HEAD",t,t,15,0,*eye[:3,3],*q])) for t in range(0,5601,20)]
            camera=["run 0 0 CAL size=1280x960 K=[800,800,640,480,0] Q=[0,0,0,1] T=[0,0,0] distortion=null poseRef=1"]
            rng=np.random.default_rng(123 if key=="A" else 456)
            for t in range(10,5601,250):
                features=[]
                for y in range(1,25,4):
                    for x in range(1,25,4):
                        u=640+800*((x-12.5)*.0062+.03)/.75+rng.normal(0,.035)
                        v=480+800*((y-12.5)*.0062-.01)/.75+rng.normal(0,.035)
                        features.append(f"{25*y+x},{round(100*u)},{round(100*v)}")
                tag="POINTS" if key=="A" else "POINTSB"
                camera.append(f"run {t} {t} {tag} {t*1000000} "+" ".join(features))
            result=reduce_capture("\n".join(camera),"\n".join([meta,*heads]),clock,WIDTH,key)
            self.assertTrue(accepted(result))
            self.assertGreaterEqual(result["duration_s"],5.0)
            results[key]=result
        plan,_=restore_plan(profile,self.ctx,results)
        known={k:dict(results[k],card=measured["after"][k]) for k in "AB"}
        reference,_=restore_plan(profile,self.ctx,known)
        self.assertLess(np.linalg.norm(np.subtract(plan["target"][:3],reference["target"][:3])),.002)
        self.assertLess(abs(math.degrees(plan["target"][3]-reference["target"][3])),.15)

    def test_current_quest_reader_skips_install_and_old_reader_updates_in_place(self):
        from hardware import ensure_restore_voice
        for version in (8,9,10):
            with self.subTest(version=version), patch("hardware.shell",return_value=f"  versionCode={version} minSdk=29"), \
                 patch("hardware.run",return_value="Success") as install:
                ensure_restore_voice()
                if version<9:
                    args=install.call_args.args[0]
                    self.assertEqual(args[-3:-1],["install","-r"])
                else:
                    install.assert_not_called()

    def test_manual_step_accepts_only_the_latest_confirmed_reset(self):
        # Drive the actual pipe reader and panel handlers. The child stands in for MSFS.
        child = """
import json, pathlib, sys, time
directory=pathlib.Path(sys.argv[1])
def wait(name):
    while not (directory/name).exists(): time.sleep(.01)
def emit(state, n):
    print(json.dumps(dict(state=state,serial=n)),flush=True)
print('LISTENING',flush=True)
wait('press1')
emit('pending',1)
emit('ready',1)
wait('press2')
emit('pending',2)
wait('reset2')
emit('ready',2)
approved=int(input())
print(json.dumps(dict(json.loads(sys.argv[2]),approvedReset=approved)),flush=True)
"""
        real_popen=subprocess.Popen
        with tempfile.TemporaryDirectory(dir=here/"build") as tmp:
            data=Path(tmp)
            last=dict(self.setup,seat=self.tuned,basis=self.tuned)
            def spawn(args,**kw):
                self.assertEqual(args[1],"manual")
                return real_popen([sys.executable,"-B","-c",child,tmp,json.dumps(last)],**kw)
            def native(pid,action):
                self.assertIn(action,("status","mapping"))
                return dict(self.ctx,mapping=pose(0,0,0,0))
            app=Workflow(data)
            def send(action,ticket=None):
                t=ticket or app.state()["ticket"]
                return app.request(dict(v=1,action=action,id=t+action,ticket=t))
            def until(predicate):
                deadline=time.monotonic()+3
                while not predicate() and time.monotonic()<deadline: time.sleep(.01)
                self.assertTrue(predicate(),app.state())
            with patch("hardware.voice"),patch("hardware.pilot_pid",return_value=42),patch("hardware.vd_component"), \
                 patch("hardware.native",side_effect=native),patch("hardware.subprocess.Popen",side_effect=spawn):
                try:
                    send("start")
                    until(lambda:app.phase=="Manual Spacebar")
                    send("confirmSpace")
                    self.assertNotIn("confirmSpace",app.actions())
                    (data/"press1").touch()
                    until(lambda:app.manual_serial==1)
                    first=app.state()["ticket"]
                    self.assertIsNone(app.setup)
                    self.assertIn("confirmSpace",app.actions())
                    (data/"press2").touch()
                    until(lambda:app.manual_serial is None)
                    self.assertNotIn("confirmSpace",app.actions())
                    (data/"reset2").touch()
                    until(lambda:app.manual_serial==2)
                    send("confirmSpace",first)
                    self.assertEqual(app.phase,"Manual Spacebar")
                    self.assertIsNone(app.setup)
                    send("confirmSpace")
                    until(lambda:not app.busy)
                    self.assertEqual(app.phase,"Tune viewpoint")
                    self.assertEqual(app.target,self.tuned)
                    self.assertEqual(app.setup["approvedReset"],2)
                    self.assertFalse(app.path.exists())
                finally:
                    app.cancel.set()
                    app.worker.join(3)

    def test_replacement_keeps_prior_saved_copy(self):
        with tempfile.TemporaryDirectory(dir=here/"build") as tmp:
            path=Path(tmp)/"barcode-profile.json"
            save(path,self.profile)
            updated=dict(self.profile,seat=pose(.2,1,.5,.4))
            save(path,updated)
            self.assertEqual(json.loads(path.with_suffix(".bak").read_text()),self.profile)
            self.assertEqual(Workflow(path.parent).profile,updated)

if __name__=="__main__":
    unittest.main(verbosity=2)
