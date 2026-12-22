import json
import math
import os
from datetime import datetime, timezone
from pathlib import Path

from measure_pose import np, quat, transform
from wall_trial import evaluate

IDENTITY = ("aircraft", "title", "camera")
WIDTH = 155.0


def timestamp():
    return datetime.now(timezone.utc).isoformat(timespec="milliseconds")


def require_same(first, second):
    if any(first[k] != second[k] for k in (*IDENTITY, "epoch")):
        raise ValueError("Tracking, aircraft or pilot view changed during capture. Retry from the cockpit.")


def frame(value):
    a = np.asarray(value, dtype=float)
    if (a.shape != (4, 4) or not np.isfinite(a).all() or not np.allclose(a[3], [0, 0, 0, 1])
            or not np.allclose(a[:3, :3].T @ a[:3, :3], np.eye(3), atol=.001)
            or abs(np.linalg.det(a[:3, :3]) - 1) > .001):
        raise ValueError("Invalid wall or seat pose.")
    return a


def seat_matrix(pose):
    q = np.asarray(pose["quaternion"], dtype=float)
    t = np.asarray(pose["position"], dtype=float)
    if q.shape != (4,) or abs(np.linalg.norm(q)-1) > .001 or t.shape != (3,):
        raise ValueError("Invalid saved seat.")
    return frame(transform(quat(q), t))


def accepted(result):
    return (result["samples"] >= 6 and result["duration_s"] >= 1.3
            and result["p95_mm_deg"][0] <= 10 and result["p95_mm_deg"][1] <= 2)


def candidate(setup, tuned, observations):
    for card in ("A", "B"):
        obs = observations[card]
        if (not accepted(obs) or obs["marker"] != card or obs["width_mm"] != WIDTH
                or list(map(int, obs["meta"][:5])) != setup["epoch"]):
            raise ValueError("Card readings and the tuned cockpit must share one tracking origin.")
    doc = {"version": 1, "created": timestamp(), **{k: setup[k] for k in IDENTITY},
           "widthMm": {"A": WIDTH, "B": WIDTH}, "seat": tuned, "forward": setup["seat"],
           "cards": {k: observations[k]["card"] for k in ("A", "B")}, "verified": False}
    validate(doc)
    return doc


def validate(doc):
    if (doc["version"] != 1 or doc["widthMm"] != {"A": WIDTH, "B": WIDTH}
            or not doc["aircraft"] or not doc["title"] or not isinstance(doc["camera"], int)):
        raise ValueError("Unsupported barcode profile.")
    for name in ("seat", "forward"):
        seat_matrix(doc[name])
    a, b = (frame(doc["cards"][k]) for k in ("A", "B"))
    if np.linalg.norm((a - b)[[0, 2], 3]) < .35:
        raise ValueError("Space the card centers at least 35 cm apart horizontally and run setup again.")
    return doc


def restore_plan(profile, now, readings):
    for k in ("A", "B"):
        r = readings[k]
        if (r["marker"] != k or r["width_mm"] != profile["widthMm"][k] or not accepted(r)
                or list(map(int, r["meta"][:5])) != now["epoch"]):
            raise ValueError("The room changed or a card was unstable. Retry from your seat.")
    a, b = (frame(profile["cards"][k]) for k in ("A", "B"))
    c, d = (frame(readings[k]["card"]) for k in ("A", "B"))
    seat = seat_matrix(profile["seat"])
    _, stats = evaluate(a, b, c, d, seat)
    check, eye = stats["b_check_mm_deg"], stats["seat_disagreement_mm_deg"]
    if (abs(stats["center_spacing_change_mm"]) > 15 or check[0] > 25 or eye[0] > 25
            or check[1] > 2 or eye[1] > 2):
        raise ValueError(f"Cards disagree by {check[0]:.0f} mm / {check[1]:.1f} degrees. Check the mounts and retry.")
    target = frame(stats["two_card_target"])
    forward = target @ np.linalg.inv(seat) @ seat_matrix(profile["forward"])
    yaw = lambda x: math.atan2(x[0, 2], x[2, 2])
    angle = yaw(forward) / 2
    return dict(now, target=[*target[:3, 3].tolist(), yaw(target)],
                forward={"position": forward[:3, 3].tolist(),
                         "quaternion": [0, math.sin(angle), 0, math.cos(angle)]}), stats


def atomic(path, value):
    path = Path(path)
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.with_suffix(".writing").open("w", encoding="utf-8") as out:
        json.dump(value, out, indent=2, allow_nan=False)
        out.flush()
        os.fsync(out.fileno())
    os.replace(path.with_suffix(".writing"), path)


def save(path, value):
    validate(value)
    if path.exists():
        try:
            previous = validate(json.loads(path.read_text(encoding="utf-8")))
        except (ValueError, KeyError, TypeError):
            previous = None
        if previous:
            atomic(path.with_suffix(".bak"), previous)
    atomic(path, value)
