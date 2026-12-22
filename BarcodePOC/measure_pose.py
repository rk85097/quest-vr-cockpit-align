"""Measure stationary card A using the Quest optics and the MSFS stage trace."""
import ast
import csv
import json
import math
import os
from pathlib import Path
import re
import subprocess
import sys
import time

root = Path(__file__).resolve().parent
sys.path.insert(0, str(root / "tools/vision"))
import cv2
import numpy as np


def transform(rotation, position):
    result = np.eye(4)
    result[:3, :3] = rotation
    result[:3, 3] = np.ravel(position)
    return result


def quat(values):
    x, y, z, w = np.asarray(values) / np.linalg.norm(values)
    return np.array([[1-2*(y*y+z*z), 2*(x*y-w*z), 2*(x*z+w*y)],
                     [2*(x*y+w*z), 1-2*(x*x+z*z), 2*(y*z-w*x)],
                     [2*(x*z-w*y), 2*(y*z+w*x), 1-2*(x*x+y*y)]])


def gap(a, b):
    delta = a[:3,:3].T @ b[:3,:3]
    return (float(np.linalg.norm(a[:3,3]-b[:3,3])*1000),
            math.degrees(math.acos(float(np.clip((np.trace(delta)-1)/2,-1,1)))))


def average(poses):
    u, _, vt = np.linalg.svd(np.mean([p[:3,:3] for p in poses], axis=0))
    rotation = u @ np.diag([1,1,np.linalg.det(u @ vt)]) @ vt
    return transform(rotation, np.median([p[:3,3] for p in poses], axis=0))


def solve(points, width_mm, k):
    if len(points)<15:
        return None
    ids, u, v = np.array(points).T
    ij = np.column_stack((ids % 25, ids // 25))
    uv = np.column_stack((u,v)) / 100.
    xyz = np.column_stack(((ij-12.5)*(width_mm/25000.), np.zeros(len(ids))))
    # Reject bad texture matches in the planar model before evaluating both pose branches.
    _, mask = cv2.findHomography(ij.astype(float), uv, cv2.RANSAC, 1.)
    if mask is None: return None
    use = mask.ravel().astype(bool)
    if use.sum()<15 or use.mean()<.8: return None
    xyz, uv = xyz[use], uv[use]
    if min(np.ptp(ij[use],axis=0))<15: return None
    _, rotations, translations, _ = cv2.solvePnPGeneric(xyz,uv,k,None,flags=cv2.SOLVEPNP_IPPE)
    candidates = []
    for rv, tv in zip(rotations, translations):
        if tv[2,0] <= 0: continue
        rv, tv = cv2.solvePnPRefineLM(xyz, uv, k, None, rv.copy(), tv.copy())
        r = cv2.Rodrigues(rv)[0]
        if np.min((xyz @ r.T + tv.ravel())[:,2])<=0 or r[2,2]<=0: continue
        proj = cv2.projectPoints(xyz,rv,tv,k,None)[0].reshape(-1,2)
        rms = float(np.sqrt(np.mean(np.sum((uv-proj)**2,axis=1))))
        candidates.append((rms, transform(r,tv)))
    candidates.sort(key=lambda pair: pair[0])
    if not candidates or candidates[0][0]>.65: return None
    err, best = candidates[0]
    if len(candidates)>1 and candidates[1][0]-err<.09 and gap(best,candidates[1][1])[1]>2: return None
    return best, err


def calibration(line):
    parts=re.search(r"size=(\d+)x(\d+) K=(\[.*?\]) Q=(\[.*?\]) T=(\[.*?\]) distortion=(\[.*?\]|null) poseRef=(\d+)",line)
    if not parts or parts[7]!='1': raise ValueError("Unsupported camera pose reference")
    fx,fy,cx,cy,skew=ast.literal_eval(parts[3])
    if abs(skew)>.001 or (parts[6]!='null' and any(ast.literal_eval(parts[6]))):
        raise ValueError("Nonzero skew/distortion needs a calibrated distortion model")
    return (np.array([[fx,0,cx],[0,fy,cy],[0,0,1.]]),
            transform(quat(ast.literal_eval(parts[4])).T,ast.literal_eval(parts[5])))


def parse_capture(directory, width_mm, marker="A"):
    clock=json.loads((directory/'clock.json').read_text())
    return reduce_capture((directory/'quest.txt').read_text(encoding='utf-8'),
                          (directory/'stage.csv').read_text(),clock,width_mm,marker,directory)


def reduce_capture(quest, stage, clock, width_mm, marker, directory=None):
    lines=quest.splitlines()
    trace=list(csv.reader(stage.splitlines()))
    meta=[r for r in trace if r and r[0]=='META']
    head=[(float(r[1]),transform(quat(list(map(float,r[8:12]))),list(map(float,r[5:8]))))
          for r in trace if r and r[0]=='HEAD' and (int(r[3])&15)==15]
    if not meta or len(head)<4 or any(r and r[0]=='ORIGIN' for r in trace):
        raise ValueError("Insufficient stationary tracking or reference changed during capture")
    times=np.array([t for t,_ in head])
    cal_line=next(line for line in lines if ' CAL ' in line)
    k,head_from_camera=calibration(cal_line)
    run=cal_line.split()[0]
    poses=[]
    optical_count=0
    rejects={}
    for line in lines:
        words=line.split()
        if len(words)<6 or words[0]!=run or words[3]!=('POINTS' if marker=="A" else 'POINTSB'): continue
        wall, elapsed, sensor_ns=map(int,(words[1],words[2],words[4]))
        delay=elapsed-sensor_ns/1e6
        if not -2<=delay<=200: continue
        f=float(np.clip((wall+clock['start']['offset']-clock['start']['host'])/
                        max(1,clock['end']['host']-clock['start']['host']),0,1))
        when=wall-delay+(1-f)*clock['start']['offset']+f*clock['end']['offset']
        if not times[0]<=when<=times[-1]: continue
        obs=solve([list(map(int,x.split(','))) for x in words[5:]],width_mm,k)
        if obs is None:
            rejects['optics']=rejects.get('optics',0)+1
            continue
        cam,err=obs
        optical_count+=1
        # Sensor timestamp source is UNKNOWN. Retain only holds where headset poses
        # across the entire uncertainty/prediction interval agree.
        pad=150+max(clock['start']['rtt'],clock['end']['rtt'])/2
        lo=np.searchsorted(times,when-pad)-1
        hi=np.searchsorted(times,when+pad)
        if lo<0 or hi>=len(times) or max(np.diff(times[lo:hi+1]),default=0)>90: continue
        window=[p for _,p in head[lo:hi+1]]
        mid=average(window)
        motion=np.max([gap(p,mid) for p in window],axis=0)
        if motion[0]>2.0 or motion[1]>.20:
            rejects['moving']=rejects.get('moving',0)+1
            continue
        poses.append((when,mid @ head_from_camera @ cam,mid,err,motion))
    output={'meta':meta[0][1:], 'run':run, 'raw_head_count':len(head),'optical_count':optical_count,
            'rejections':rejects,'samples':len(poses),'width_mm':width_mm,'marker':marker}
    if poses:
        card=average([p[1] for p in poses])
        errors=np.array([gap(p[1],card) for p in poses])
        output.update(card=card.tolist(),head=average([p[2] for p in poses]).tolist(),
                      duration_s=(poses[-1][0]-poses[0][0])/1000,
                      p95_mm_deg=np.percentile(errors,95,axis=0).tolist(),
                      median_reprojection_px=float(np.median([p[3] for p in poses])))
    if directory is not None:
        (directory/'samples.json').write_text(json.dumps(
            [{'pc_ms':p[0],'stage_from_card':p[1].tolist(),'stage_from_head':p[2].tolist(),'rms_px':p[3]}
             for p in poses],indent=2))
        (directory/'result.json').write_text(json.dumps(output,indent=2))
    return output


def capture(pid, width, dirname=None, marker="A", brief=False, cancel=None):
    directory=Path(dirname) if dirname is not None else None
    if directory is not None:
        directory.mkdir(parents=True,exist_ok=False)
    env=dict(os.environ,TEMP=str(root/'tmp'),TMP=str(root/'tmp'),ADB_MDNS_AUTO_CONNECT='0',ADB_MDNS='0')
    adb=[str(root/'tools/adb/adb.exe'),'-P','5041','-d','shell']
    def shell(*args):
        if cancel and cancel.is_set():
            raise InterruptedError("Capture stopped.")
        return subprocess.check_output(adb+list(args),env=env,text=True,timeout=5,
                                       creationflags=subprocess.CREATE_NO_WINDOW).strip()
    def sync():
        vals=[]
        for _ in range(6):
            before=time.time_ns()/1e6
            device=int(shell('date','+%s%3N'))
            after=time.time_ns()/1e6
            vals.append(dict(offset=(after+before)/2-device,rtt=after-before,host=after))
        return min(vals,key=lambda o:o['rtt'])
    start=sync()
    args=[root/'output/StageCapture.exe',str(pid)] + (['--wall'] if brief else [])
    if cancel:
        env["COCKPIT_QR_STOP"] = cancel.name
    stage=subprocess.run(args,stdout=subprocess.PIPE,text=True,env=env,timeout=35,creationflags=subprocess.CREATE_NO_WINDOW)
    end=sync()
    clock=dict(start=start,end=end)
    quest=shell('run-as','local.cockpitalign.qrtest','cat','files/last-run.txt')
    if directory is not None:
        (directory/'stage.csv').write_text(stage.stdout)
        (directory/'clock.json').write_text(json.dumps(clock,indent=2))
        (directory/'quest.txt').write_text(quest,encoding='utf-8')
    if stage.returncode: raise ValueError('VR diagnostic recorder returned '+str(stage.returncode))
    return reduce_capture(quest,stage.stdout,clock,width,marker,directory)


if __name__=='__main__':
    capture(int(sys.argv[1]),float(sys.argv[2]),sys.argv[3])
