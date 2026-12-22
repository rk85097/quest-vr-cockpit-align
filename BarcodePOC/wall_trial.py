"""Spoken, parked MSFS trial. A provides the live restore, B independently checks it."""
import argparse
from datetime import datetime,timezone
import json
import math
from pathlib import Path
import subprocess
import time
import re

from accuracy_run import env, shell
from measure_pose import capture, gap, np, quat, root, transform


def yaw(angle):
    s,c=math.sin(angle),math.cos(angle)
    return np.array([[c,0,s],[0,1,0],[-s,0,c]])


def bridge(old,new):
    delta=old[:3,:3] @ new[:3,:3].T
    angle=math.atan2(delta[0,2]-delta[2,0],delta[0,0]+delta[2,2])
    r=yaw(angle)
    return transform(r,old[:3,3]-r @ new[:3,3])


def evaluate(a,b,c,d,seat):
    # Transforms carry post-reset STAGE into pre-reset STAGE. Only A contributes
    # to first. B is withheld until evaluating the residual and independent seat.
    first=bridge(a,c)
    witness=bridge(b,d)
    before=(b-a)[:3,3]; after=(d-c)[:3,3]
    if min(np.linalg.norm(before[[0,2]]),np.linalg.norm(after[[0,2]]))<.35:
        raise ValueError("Wall centers are too close horizontally for the two-center heading estimate")
    angle=math.atan2(before[0],before[2])-math.atan2(after[0],after[2])
    r=yaw(angle)
    both=transform(r,(a[:3,3]+b[:3,3]-r@(c[:3,3]+d[:3,3]))/2)
    target=np.linalg.inv(first)@seat
    witness_target=np.linalg.inv(witness)@seat
    joint_target=np.linalg.inv(both)@seat
    return target,dict(b_check_mm_deg=gap(b,first@d),seat_disagreement_mm_deg=gap(target,witness_target),
                       two_card_vs_a_seat_mm_deg=gap(target,joint_target),
                       center_spacing_change_mm=1000*float(np.linalg.norm(after)-np.linalg.norm(before)),
                       a_to_b_m=float(np.linalg.norm(before)),a_only_target=target.tolist(),
                       two_card_target=joint_target.tolist())


def speak(prompt):
    shell('am','broadcast','-a','local.cockpitalign.qrtest.CUE','-p',
          'local.cockpitalign.qrtest','--es','prompt',prompt)
    print('PROMPT',prompt,flush=True)


def context(pid):
    result=subprocess.run([root/'output/SeatTrial.exe','status',str(pid)],capture_output=True,text=True,timeout=9)
    if result.returncode: raise ValueError(result.stderr.strip() or 'Parked captain view unavailable')
    return json.loads(result.stdout)


def desktop_in_front():
    state=shell('dumpsys','activity','activities')
    focused=re.search(r'^\s*mFocusedApp=ActivityRecord\{[^\n]*?\bu\d+\s+([\w.]+)/',state,re.MULTILINE)
    return focused is not None and focused[1]=='VirtualDesktop.Android'


def wait_for_card(pid,card,timeout):
    until=time.monotonic()+timeout
    next_hint=time.monotonic()+7
    while time.monotonic()<until:
        tags=shell('run-as','local.cockpitalign.qrtest','tail','-n','15','files/last-run.txt').splitlines()
        stamp=int(shell('date','+%s%3N'))
        tag=' POINTS ' if card=='A' else ' POINTSB '
        if any(tag in line and 0<=stamp-int(line.split()[1])<1500 for line in tags):
            focus=subprocess.check_output([root/'output/FocusWatch.exe',str(pid),'0'],text=True).splitlines()
            if focus[-1].split(',')[5]=='1' and desktop_in_front(): return
        if time.monotonic()>=next_hint:
            speak('missing'+card.lower())
            next_hint=time.monotonic()+13
        time.sleep(.4)
    raise ValueError('No fresh usable corners for card '+card+' in focused MSFS VR')


def observe(pid,folder,phase,card,width):
    word='front' if card=='A' else 'left'
    speak(word)
    for attempt in range(1,5):
        wait_for_card(pid,card,50)
        path=folder/(phase+'-'+card+'-'+str(attempt))
        try:
            res=capture(pid,width,path,card,brief=True)
        except (ValueError,StopIteration) as error:
            print('CAPTURE RETRY',error,flush=True)
            time.sleep(.5)
            continue
        if res['samples']>=6 and res['duration_s']>=1.3 and res['p95_mm_deg'][0]<=10 and res['p95_mm_deg'][1]<=2:
            print('ACCEPTED',phase,card,flush=True)
            return res
        speak('retry'+word)
    raise ValueError('Could not obtain repeatable poses for '+card)


def epoch(result):
    return list(map(int,result['meta'][:5]))


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('pid',type=int); parser.add_argument('a_width_mm',type=float);parser.add_argument('b_width_mm',type=float)
    parser.add_argument('--saved',type=Path,help='Previous run with approved seat and accepted front wall A')
    args=parser.parse_args(); pid=args.pid
    if not all(100<=w<=200 for w in [args.a_width_mm,args.b_width_mm]):
        raise ValueError('Enter actual black-square widths for the A4 wall targets in mm')
    folder=root/'runs'/('walls-'+datetime.now(timezone.utc).strftime('%Y%m%dT%H%M%SZ'))
    folder.mkdir();print('RUN',folder,flush=True)
    trial=str(root/'output/SeatTrial.exe')
    speak('returnvr')
    try:
        deadline=time.monotonic()+100
        while True:
            try:
                if not desktop_in_front(): raise ValueError("Waiting for Virtual Desktop in front")
                context(pid); break
            except ValueError:
                if time.monotonic()>deadline: raise
                time.sleep(.6)
        if args.saved:
            setup=json.loads((args.saved/'seat.json').read_text())
            now=context(pid)
            if any(now[k]!=setup[k] for k in ('aircraft','camera','title')):
                raise ValueError('Return to the same aircraft and captain view as the approved seat')
            usable=[]
            for f in sorted(args.saved.glob('before-A-*/result.json')):
                old=json.loads(f.read_text())
                if (epoch(old)==setup['epoch'] and old['marker']=='A' and old['width_mm']==args.a_width_mm
                    and old['samples']>=6 and old['duration_s']>=1.3 and
                    old['p95_mm_deg'][0]<=10 and old['p95_mm_deg'][1]<=2):
                    usable.append(old)
            if not usable: raise ValueError('Saved seat has no matching accepted front-wall reading')
            original_a=usable[-1]
        else:
            with subprocess.Popen([trial,'seat',str(pid)],stdout=subprocess.PIPE,text=True,env=env) as listener:
                if listener.stdout.readline().strip()!='LISTENING': raise ValueError('Seat listener unavailable')
                speak('seat')
                data=listener.communicate(timeout=110)[0]
                if listener.returncode: raise ValueError('Could not observe the manual seat baseline')
            setup=json.loads(data)
        seat=transform(quat(setup['seat']['quaternion']),setup['seat']['position'])
        a=observe(pid,folder,'before','A',args.a_width_mm)
        if args.saved and epoch(a)!=setup['epoch']:
            seat=bridge(np.array(a['card']),np.array(original_a['card'])) @ seat
            angle=math.atan2(seat[0,2],seat[2,2])
            setup=dict(setup,epoch=epoch(a),seat=dict(position=seat[:3,3].tolist(),
                         quaternion=[0,math.sin(angle/2),0,math.cos(angle/2)]),
                         source='saved physical seat carried forward by fixed A',source_run=str(args.saved))
        (folder/'seat.json').write_text(json.dumps(setup,indent=2))
        b=observe(pid,folder,'before','B',args.b_width_mm)
        if epoch(a)!=epoch(b) or epoch(a)!=setup['epoch']: raise ValueError('Room changed during baseline')
        speak('reset')
        deadline=time.monotonic()+50
        while time.monotonic()<deadline:
            try:
                if context(pid)['epoch']!=epoch(b):break
            except ValueError: pass
            time.sleep(.4)
        else: raise ValueError('No tracking origin change observed after the recenter prompt')
        c=observe(pid,folder,'after','A',args.a_width_mm)
        d=observe(pid,folder,'after','B',args.b_width_mm)
        now=context(pid)
        if epoch(c)!=epoch(d) or epoch(d)!=now['epoch'] or any(now[k]!=setup[k] for k in ('aircraft','camera','title')):
            raise ValueError('View, flight or origin changed between measurements')
        target,stats=evaluate(*(np.array(x['card']) for x in (a,b,c,d)),seat)
        check=stats['b_check_mm_deg']; eye=stats['seat_disagreement_mm_deg']
        # A preview limit, separate from measured accuracy and never a claim of truth.
        approved=check[0]<=25 and check[1]<=2 and eye[0]<=25 and eye[1]<=2
        stats.update(a_width_mm=args.a_width_mm,b_width_mm=args.b_width_mm,preview_gate_passed=approved)
        (folder/'comparison.json').write_text(json.dumps(stats,indent=2))
        print('WITNESS',check,'SEAT',eye,flush=True)
        if not approved:raise ValueError('The independent wall check exceeded 25 mm or 2 degrees; camera stayed as it was')
        angle=math.atan2(target[0,2],target[2,2])
        plan=dict(now,target=[*map(float,target[:3,3]),angle])
        planfile=folder/'preview.json';planfile.write_text(json.dumps(plan,indent=2))
        # Return the pilot's gaze to the front before the native reset sample.
        speak('front');wait_for_card(pid,'A',50)
        completed=subprocess.run([trial,'restore',str(pid),str(planfile)],capture_output=True,text=True,timeout=20)
        (folder/'apply.txt').write_text(completed.stdout+completed.stderr)
        if completed.returncode:raise ValueError(completed.stderr.strip())
        print(completed.stdout,flush=True);speak('inspect')
        time.sleep(5)
    except Exception:
        speak('stop');time.sleep(3);raise
    finally:
        shell('am','force-stop','local.cockpitalign.qrtest')


if __name__=='__main__': main()
