"""Report the actual optical samples and the gravity-aligned fit from a recorded restore."""
import csv
import json
import math
import sys
from pathlib import Path


def sub(a, b):
    return tuple(x - y for x, y in zip(a, b))


def add(a, b):
    return tuple(x + y for x, y in zip(a, b))


def center(points):
    return tuple(sum(axis) / len(points) for axis in zip(*points))


def rotate(angle, point):
    x, y, z = point
    c, s = math.cos(angle), math.sin(angle)
    return c*x+s*z, y, -s*x+c*z


def heading(q):
    x, y, z, w = q
    return math.atan2(2*(x*z+w*y), 1-2*(x*x+y*y))


def fit(saved, current):
    a, b = center(saved), center(current)
    us = [sub(p, a) for p in saved]
    vs = [sub(p, b) for p in current]
    c = sum(u[0]*v[0]+u[2]*v[2] for u,v in zip(us,vs))
    s = sum(u[2]*v[0]-u[0]*v[2] for u,v in zip(us,vs))
    angle = math.atan2(s, c)
    shift = sub(b, rotate(angle, a))
    errors = [sub(v, add(rotate(angle, u), shift)) for u,v in zip(saved,current)]
    return angle, shift, errors


def edges(points):
    return [math.dist(points[i], points[j]) for i,j in ((0,1),(1,2),(2,0))]


def millimeters(values):
    return [round(x*1000, 3) for x in values]


def examine(path, saved):
    with path.open(encoding="utf-8-sig", newline="") as stream:
        rows = list(csv.DictReader(stream))
    samples = [r for r in rows if r["result"] == "5"
               and tuple(float(r[k]) for k in ("qx","qy","qz","qw")) == (0.,0.,0.,1.)]
    # A successful fingertip result holds its timestamp and mean until the next request.
    unique = {r["sampleXRTime"]:r for r in samples if int(r["sampleXRTime"]) > 0}
    report = {"file":path.name, "touchCount":len(unique)}
    if len(unique) != 3:
        return report
    samples = list(unique.values())
    current = [tuple(float(r[k]) for k in ("x","y","z")) for r in samples]
    ref = saved["positions"]
    angle, shift, errors = fit(ref, current)
    target = add(rotate(angle, saved["target"]["position"]), shift)
    yaw = angle + heading(saved["target"]["quaternion"])
    report.update(points=current, spreadsMm=millimeters(float(r["sampleSpreadM"]) for r in samples),
                  frameKeys=list(dict.fromkeys(tuple(r[k] for k in ("instance","session","entry","stageChange","localChange")) for r in rows)),
                  buttonFitErrorsMm=millimeters(math.hypot(*e) for e in errors),
                  buttonFitVectorsMm=[millimeters(e) for e in errors],
                  edgeLengthDeltaMm=millimeters(sub(edges(current),edges(ref))),
                  yawChangeDeg=math.degrees(angle), seatMetres=target, seatYawDeg=math.degrees(yaw))
    baselines = [r for r in rows if r["result"] == "3"]
    if baselines:
        baseline = baselines[-1]
        report.update(nativeSignature=baseline["signature"],
                      nativeMetres=[float(baseline[k]) for k in ("x","y","z")],
                      nativeYawDeg=math.degrees(heading(tuple(float(baseline[k]) for k in ("qx","qy","qz","qw")))),
                      applyAckAfterBaseline=any(r["result"]=="4" and int(r["tick"])>int(baseline["tick"]) for r in rows))
    return report


if __name__ == "__main__":
    saved = json.loads(Path(__file__).with_name("verified-profile.json").read_text())["threeButtons"]
    print(json.dumps([examine(Path(p), saved) for p in sys.argv[1:]], indent=2))
