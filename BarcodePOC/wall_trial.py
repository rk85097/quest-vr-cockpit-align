"""Two-card geometry used by the companion."""
import math
from measure_pose import gap, np, transform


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
