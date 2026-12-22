"""Run four independent card measurements with headset cues and no camera commands to MSFS."""
from datetime import datetime, timezone
from pathlib import Path
import json
import os
import subprocess
import sys
import time

from measure_pose import capture, gap, np, quat, root, transform

env=dict(os.environ,TEMP=str(root/'tmp'),TMP=str(root/'tmp'),ADB_MDNS_AUTO_CONNECT='0',ADB_MDNS='0')
adb=[str(root/'tools/adb/adb.exe'),'-P','5041','-d','shell']


def shell(*args):
    return subprocess.check_output(adb+list(args),env=env,text=True,timeout=6).strip()


def cue(count):
    for i in range(count):
        if i: time.sleep(1.35)
        shell('am','broadcast','-a','local.cockpitalign.qrtest.CUE','-p','local.cockpitalign.qrtest')


def live(pid):
    rows=subprocess.check_output([root/'output/FocusWatch.exe',str(pid),'0'],text=True,timeout=4).splitlines()
    if len(rows)!=2 or rows[1].split(',')[5]!='1': return False
    end=int(shell('date','+%s%3N'))
    lines=shell('run-as','local.cockpitalign.qrtest','tail','-n','12','files/last-run.txt').splitlines()
    return any(' POINTS ' in line and -20<=end-int(line.split()[1])<2200 for line in lines)


def summarize(a,c):
    ca,cc=np.array(a['card']),np.array(c['card'])
    m1,m2=a['meta'],c['meta']
    out=dict(center_stage_delta_mm_deg=gap(ca,cc),stages=[m1[:6],m2[:6]],
             before_p95_mm_deg=a['p95_mm_deg'],after_p95_mm_deg=c['p95_mm_deg'])
    if m1[:3]==m2[:3] and int(m2[3])==int(m1[3])+1 and m2[5]=='1':
        previous_from_new=transform(quat(list(map(float,m2[9:13]))),list(map(float,m2[6:9])))
        out['runtime_bridge_residual_mm_deg']=gap(ca,previous_from_new @ cc)
    return out


def main():
    pid=int(sys.argv[1]); width=float(sys.argv[2])
    output=root/'runs'/('accuracy-'+datetime.now(timezone.utc).strftime('%Y%m%dT%H%M%SZ'))
    output.mkdir()
    print('RUN',output,flush=True)
    results=[]
    for number,label in enumerate(['before','after']):
        deadline=time.monotonic()+(240 if number==0 else 85)
        attempts=0
        while time.monotonic()<deadline and attempts<5:
            if not live(pid):
                time.sleep(1);continue
            attempts+=1
            folder=output/(label+'-'+str(attempts))
            print('CAPTURE',folder.name,flush=True)
            try:
                capture(pid,width,folder)
            except (ValueError, StopIteration) as error:
                print('RETRY',error,flush=True)
                time.sleep(1)
                continue
            res=json.loads((folder/'result.json').read_text())
            if res['samples']<6 or res['duration_s']<1.3: continue
            if max(res['p95_mm_deg'][0]/12,res['p95_mm_deg'][1]/3)>1:
                print('UNSTABLE CARD ESTIMATE',res['p95_mm_deg'],flush=True);continue
            results.append(res);break
        if len(results)!=number+1:
            raise SystemExit('Insufficient usable observations for '+label+'; no further cue sent.')
        print('ACCEPTED',label,flush=True)
        if number:
            stats=summarize(*results)
            (output/'summary.json').write_text(json.dumps(stats,indent=2))
            print(json.dumps(stats),flush=True)
        else:
            cue(1);print('RECENTER CUE SENT',flush=True);time.sleep(7)


if __name__=='__main__': main()
