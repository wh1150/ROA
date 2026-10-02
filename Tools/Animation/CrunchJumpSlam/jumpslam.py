import os
import unreal, math

exec(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "pose_utils.py"), encoding="utf-8").read(), globals())

LATERAL = V(1, 0, 0)  # character left (+X), forward +Y. Arm swing axis.


def smooth(x):
    x = max(0.0, min(1.0, x))
    return x * x * (3 - 2 * x)


def lean(sk, cs, deg):
    for b in ("spine_01", "spine_02", "spine_03"):
        sk.rotate_subtree(cs, b, qaxis(LATERAL, -deg / 3.0))


def face_pitch(cs, head_ref_rot, head="head"):
    """Pitch (deg, + = looking up) of the face direction; the face looks along +Y in the reference pose."""
    q = qmul(cs[head].rotation, unreal.Quat(-head_ref_rot.x, -head_ref_rot.y, -head_ref_rot.z, head_ref_rot.w))
    d = qrot(q, V(0, 1, 0))
    return math.degrees(math.atan2(d.z, math.hypot(d.x, d.y)))


def mix(a, b, w):
    return xf(a.translation + (b.translation - a.translation) * w,
              unreal.MathLibrary.quat_slerp(a.rotation, b.rotation, w), a.scale3d + (b.scale3d - a.scale3d) * w)


def wrap180(a):
    return (a + 180.0) % 360.0 - 180.0


def near(a, ref):
    """Equivalent angle of `a` closest to `ref` (shortest rotation from ref)."""
    return ref + wrap180(a - ref)


def travel_profile(u, ease=0.15):
    """Horizontal progress 0..1: short ease-in during push-off, then constant speed until touchdown."""
    u = max(0.0, min(1.0, u))
    k = 1.0 - ease / 2.0
    return u * u / (2.0 * ease * k) if u < ease else (u - ease / 2.0) / k


def pitch_to(vec, want):
    """X-axis rotation (deg) turning vec's YZ projection to the YZ direction `want`."""
    a = math.atan2(vec.z, vec.y)
    b = math.atan2(want.z, want.y)
    return math.degrees(b - a)


def build(asset="AS_Crunch_JumpSlam", height=300.0, forward=300.0,
          t_lift=14, t_apex=26, t_fall=28, t_land=39, f_over=27, f_impact=41,
          arms_drop_start=9, arms_drop_end=11, arms_up_start=17, arms_up_end=22, backswing_deg=20.0, elbow_down=0.4, arms_down_start=27, slam_hold=8, recover_len=24,
          back_deg=8.0, slam_bend=45.0, elbow_z=44.0, wrist_z_min=22.0, knuckle_z=5.0,
          stance_half_width=75.0, legs_blend_start=33, ground=3.6, fist_clearance=8.0, takeoff_release=4, windup_frames=11, slam_ease=2.0):
    seq = unreal.load_asset(DIR + asset)
    sk = Skel(seq)
    n = AL.get_num_frames(seq)
    tracks = set(str(t) for t in AL.get_animation_track_names(seq))
    opts = unreal.AnimPoseEvaluationOptions()
    ref = APE.get_reference_pose(seq.get_editor_property("skeleton"))
    head_ref = APE.get_ref_bone_pose(ref, "head", WORLD).rotation

    base = {b: [AL.get_bone_pose_for_time(seq, b, f / FPS, False) for f in range(n + 1)] for b in sk.bones if b in tracks}
    feet = ("foot_l", "foot_r", "ball_l", "ball_r")
    contact = []
    for f in range(n + 1):
        pose = APE.get_anim_pose_at_frame(seq, f, opts)
        contact.append(max(0.0, ground - min(APE.get_bone_pose(pose, b, WORLD).translation.z for b in feet)))
    # While crouching from the standing pose the feet are pinned by IK, so the root must not rise.
    for f in range(0, min(windup_frames, n) + 1):
        contact[f] = 0.0

    spine_bones = [b for b in sk.subtree("spine_01") if b in tracks and not any(
        b in sk.subtree(c) for c in ("upperarm_l", "upperarm_r"))]
    arm_bones = {s: [b for b in sk.subtree("upperarm" + s) if b in tracks] for s in ("_l", "_r")}

    # --- Key torso poses (spine/neck/head only; arms are posed separately) ---
    # "Facing forward" = the head pitch of the standing pose at the end of the clip.
    look = face_pitch(sk.cs_at(seq, n), head_ref)
    cs_o = sk.cs_at(seq, f_over)
    lean(sk, cs_o, -back_deg)
    sk.rotate_subtree(cs_o, "neck_01", qaxis(LATERAL, look - face_pitch(cs_o, head_ref)))
    K_over = sk.to_local(cs_o)

    cs_s = sk.cs_at(seq, f_impact)
    lean(sk, cs_s, slam_bend)
    v = cs_s["upperarm_l"].translation - cs_s["upperarm_r"].translation
    sk.rotate_subtree(cs_s, "spine_03", qbetween(v, V(v.length(), 0, 0)))
    sk.rotate_subtree(cs_s, "neck_01", qaxis(LATERAL, look - face_pitch(cs_s, head_ref)))
    K_slam = sk.to_local(cs_s)

    # Pelvis drop needed so the elbows can reach the floor with only X-axis arm rotation.
    # Arm shape kept from frame 0: left arm as-is, right arm = mirror of the left so both sides match.
    ref_arm = {b: base[b][0] for b in arm_bones["_l"]}
    cs0 = sk.cs_at(seq, 0)
    ref_cs = {b: APE.get_ref_bone_pose(ref, b, WORLD) for b in sk.bones}
    mq = lambda q: unreal.Quat(q.x, -q.y, -q.z, q.w)
    qi = lambda q: unreal.Quat(-q.x, -q.y, -q.z, q.w)
    mir = {}
    for bl in sk.subtree("clavicle_l"):
        br = bl[:-2] + "_r"
        if br not in ref_cs:
            continue
        corr = qmul(qi(mq(ref_cs[bl].rotation)), ref_cs[br].rotation)
        t = cs0[bl]
        mir[br] = xf(V(-t.translation.x, t.translation.y, t.translation.z), qmul(mq(t.rotation), corr), t.scale3d)
    for b in arm_bones["_r"]:
        if b in mir and sk.parent[b] in mir:
            ref_arm[b] = unreal.MathLibrary.make_relative_transform(mir[b], mir[sk.parent[b]])
        else:
            ref_arm[b] = base[b][0]
    def arm_lengths(s):
        cs0 = sk.cs_at(seq, 0)
        S, E = cs0["upperarm" + s].translation, cs0["lowerarm" + s].translation
        return (E - S).length()
    drop = 0.0
    for s in ("_l", "_r"):
        lu = arm_lengths(s)
        S = cs_s["upperarm" + s].translation
        E = cs_s["lowerarm" + s].translation
        dx = abs(E.x - S.x)
        lyz = math.sqrt(max(1.0, lu * lu - dx * dx))
        drop = max(drop, S.z - elbow_z - lyz * 0.97)
    drop = max(0.0, drop)

    drop_start = min(t_land, f_impact - 3)   # finish the drop by impact even when touchdown == impact

    def pelvis_drop(f):
        if f < drop_start:
            return 0.0
        if f <= f_impact:
            return drop * smooth((f - drop_start) / float(max(1, f_impact - drop_start)))
        rs = f_impact + slam_hold
        if f <= rs:
            return drop
        return drop * (1 - smooth((f - rs) / float(recover_len)))

    out = {b: list(base[b]) for b in base}
    rec_start = f_impact + slam_hold
    c = unreal.MathLibrary.compose_transforms

    # --- Torso blend + root motion ---
    for f in range(n + 1):
        for b in spine_bones:
            bl = base[b][f]
            if f <= arms_up_start:
                k = bl
            elif f <= arms_up_end:
                k = mix(bl, K_over[b], smooth((f - arms_up_start) / float(arms_up_end - arms_up_start)))
            elif f < arms_down_start:
                k = K_over[b]
            elif f < f_impact:
                k = mix(K_over[b], K_slam[b], ((f - arms_down_start) / float(f_impact - arms_down_start)) ** slam_ease)
            elif f < rec_start:
                k = K_slam[b]
            elif f < rec_start + recover_len:
                k = mix(K_slam[b], bl, smooth((f - rec_start) / float(recover_len)))
            else:
                k = bl
            out[b][f] = k
        y = forward * travel_profile((f - (t_lift - 2)) / float(t_land - (t_lift - 2)))
        z0 = contact[t_lift]
        if f <= t_lift or f >= t_land:
            z = contact[f]
        elif f <= t_apex:
            u = (f - t_lift) / float(t_apex - t_lift)
            z = z0 + (height - z0) * (1 - (1 - u) ** 2)
        elif f <= t_fall:
            z = height + 4 * math.sin(math.pi * (f - t_apex) / float(t_fall - t_apex))
        else:
            u = (f - t_fall) / float(t_land - t_fall)
            z = height * (1 - u * u)
        r = base["root"][f]
        out["root"][f] = xf(V(0, y, z), r.rotation, r.scale3d)
        p = base["pelvis"][f]
        out["pelvis"][f] = xf(p.translation - V(0, 0, pelvis_drop(f)), p.rotation, p.scale3d)

    def fk(f, bones):
        cs = {"root": out["root"][f]}
        for b in bones:
            if b in cs:
                continue
            chain = []
            x = b
            while x not in cs:
                chain.append(x)
                x = sk.parent[x]
            for y in reversed(chain):
                cs[y] = c(out[y][f] if y in out else base_local(y, f), cs[sk.parent[y]])
        return cs

    def base_local(b, f):
        return AL.get_bone_pose_for_time(seq, b, f / FPS, False)

    # --- Arms: frame-0 arm shape, rotated only about the lateral X axis ---
    def arm_cs(f, s, th_s, th_e):
        for b in arm_bones[s]:
            out[b][f] = ref_arm[b]
        cs = fk(f, ["lowerarm" + s, "hand" + s])
        S = cs["upperarm" + s]
        up = xf(S.translation, qmul(qaxis(LATERAL, th_s), S.rotation), S.scale3d)
        lo0 = c(out["lowerarm" + s][f], up)
        lo = xf(lo0.translation, qmul(qaxis(LATERAL, th_e), lo0.rotation), lo0.scale3d)
        return cs["clavicle" + s], up, lo

    def apply_arm(f, s, th_s, th_e):
        clav, up, lo = arm_cs(f, s, th_s, th_e)
        out["upperarm" + s][f] = unreal.MathLibrary.make_relative_transform(up, clav)
        out["lowerarm" + s][f] = unreal.MathLibrary.make_relative_transform(lo, up)
        return up, lo

    def fist_min_z(f, s, th_s, th_e):
        """Lowest point of the hand and fingers (world z) for the given arm angles at frame f."""
        _, up, lo = arm_cs(f, s, th_s, th_e)
        cs = {"lowerarm" + s: lo}
        zs = []
        for b in sk.subtree("hand" + s):
            local = out[b][f] if b in out else base_local(b, f)
            cs[b] = c(local, cs[sk.parent[b]])
            zs.append(cs[b].translation.z)
        return min(zs)

    def arm_angles(f, th_dn, th_up, th_ue):
        """Take-off arm angles: arms keep the standing shape while the torso bends, drop back quickly just
        before take-off, stay down through lift-off, then swing forward and up fast (ease-out)."""
        if f <= arms_drop_start:
            return 0.0, 0.0
        e_dn = th_ue * elbow_down   # elbow partly bent while down so the fists clear the floor in the crouch
        if f <= arms_drop_end:
            w = smooth((f - arms_drop_start) / float(arms_drop_end - arms_drop_start))
            return th_dn * w, e_dn * w
        if f <= arms_up_start:
            return th_dn, e_dn
        w = 1 - (1 - min(1.0, (f - arms_up_start) / float(arms_up_end - arms_up_start))) ** 2
        return th_dn + (th_up - th_dn) * w, e_dn + (th_ue - e_dn) * w

    keys = {}
    back, slam = {}, {}
    for s in ("_l", "_r"):
        # Up: upper arm points straight up at the apex.
        _, up, lo = arm_cs(f_over, s, 0.0, 0.0)
        th_up = pitch_to(lo.translation - up.translation, V(0, 0.05, 1))
        _, up, lo = arm_cs(f_over, s, th_up, 0.0)
        hand_up = c(out["hand" + s][f_over], lo).translation
        th_up_e = pitch_to(hand_up - lo.translation, lo.translation - up.translation)
        # Slam: elbow on the floor in front, then forearm level on the floor.
        best = None
        for d10 in range(-1800, 1800, 5):
            th = d10 / 10.0
            _, u2, l2 = arm_cs(f_impact, s, th, 0.0)
            if l2.translation.y < u2.translation.y:
                continue
            err = abs(l2.translation.z - elbow_z)
            if best is None or err < best[0]:
                best = (err, th)
        th_s_slam = best[1]
        _, u2, l2 = arm_cs(f_impact, s, th_s_slam, 0.0)
        hand_local = out["hand" + s][f_impact]
        knuck = [b + s for b in ("middle_01", "index_01", "ring_01")]
        best = None
        for d10 in range(-1800, 1800, 5):
            the = d10 / 10.0
            lo2 = xf(l2.translation, qmul(qaxis(LATERAL, the), l2.rotation), l2.scale3d)
            hand_cs = c(hand_local, lo2)
            if hand_cs.translation.y < l2.translation.y or hand_cs.translation.z < wrist_z_min:
                continue
            kz = min(c(out[k][f_impact], c(out[sk.parent[k]][f_impact], hand_cs) if sk.parent[k] != "hand" + s else hand_cs).translation.z
                     for k in knuck)
            err = abs(kz - knuckle_z)
            if best is None or err < best[0]:
                best = (err, the)
        # Shortest elbow rotations; upper arm: straight down -> forward swing (+180) -> straight up.
        th_ue = wrap180(th_up_e)
        # Down = upper arm swung back behind straight down (world) by backswing_deg. If the fist would touch the floor
        # anywhere from the drop through the forward swing up, swing further back (both arms use the same extra angle).
        _, upc, loc = arm_cs(arms_drop_end, s, 0.0, 0.0)
        th_back = wrap180(pitch_to(loc.translation - upc.translation, V(0, 0, -1))) - backswing_deg
        check = range(arms_drop_start + 1, arms_up_end + 1)
        extra = 120
        for k in range(0, 121):
            upf = th_back - k + ((th_up - (th_back - k)) % 360.0)
            if all(fist_min_z(f, s, *arm_angles(f, th_back - k, upf, th_ue)) >= fist_clearance for f in check):
                extra = k
                break
        back[s] = (th_back, extra, th_up, th_ue)
        slam[s] = (th_s_slam, best[1])

    extra = max(back[s][1] for s in back)
    for s in ("_l", "_r"):
        th_back, _, th_up, th_ue = back[s]
        th_dn = th_back - extra
        th_upf = th_dn + ((th_up - th_dn) % 360.0)   # forward swing from down to up
        th_ss = near(slam[s][0], th_upf)
        th_se = near(slam[s][1], th_ue)
        keys[s] = (th_dn, th_upf, th_ue, th_ss, th_se)

    for f in range(n + 1):
        for s in ("_l", "_r"):
            th_dn, th_up, th_ue, th_ss, th_se = keys[s]
            if f <= arms_up_end:
                a, e = arm_angles(f, th_dn, th_up, th_ue)
            elif f < arms_down_start:
                a, e = th_up, th_ue
            elif f < f_impact:
                t = ((f - arms_down_start) / float(f_impact - arms_down_start)) ** slam_ease
                a, e = th_up + (th_ss - th_up) * t, th_ue + (th_se - th_ue) * t
            elif f < rec_start:
                a, e = th_ss, th_se
            elif f < rec_start + recover_len:
                w = 1 - smooth((f - rec_start) / float(recover_len))
                a, e = near(0.0, th_ss) + (th_ss - near(0.0, th_ss)) * w, near(0.0, th_se) + (th_se - near(0.0, th_se)) * w
            else:
                a, e = 0.0, 0.0
            apply_arm(f, s, a, e)

    def solve_leg(f, s, sx, cs, target_world, target_rot, w, pole):
        """Two-bone IK blending the foot from its current pose toward target_world by weight w."""
        th, ca, fo = "thigh" + s, "calf" + s, "foot" + s
        tgt = cs[fo].translation + (target_world - cs[fo].translation) * w
        A, B, C = cs[th].translation, cs[ca].translation, cs[fo].translation
        l1, l2 = (B - A).length(), (C - B).length()
        dv = tgt - A
        d = max(1e-3, min(dv.length(), (l1 + l2) * 0.999))
        u = norm(dv)
        a_ = (l1 * l1 - l2 * l2 + d * d) / (2 * d)
        h = math.sqrt(max(0.0, l1 * l1 - a_ * a_))
        vv = norm(pole - u * dot(pole, u))
        Bn, Tn = A + u * a_ + vv * h, A + u * d
        q1 = qbetween(B - A, Bn - A)
        tA = xf(A, qmul(q1, cs[th].rotation), cs[th].scale3d)
        q2 = qbetween(qrot(q1, C - B), Tn - Bn)
        tB = xf(Bn, qmul(q2, qmul(q1, cs[ca].rotation)), cs[ca].scale3d)
        tC = xf(Tn, unreal.MathLibrary.quat_slerp(cs[fo].rotation, target_rot, w), cs[fo].scale3d)
        out[th][f] = unreal.MathLibrary.make_relative_transform(tA, cs["pelvis"])
        out[ca][f] = unreal.MathLibrary.make_relative_transform(tB, tA)
        out[fo][f] = unreal.MathLibrary.make_relative_transform(tC, tB)

    # --- Legs (take-off): feet stay where the standing pose put them until lift-off, then release ---
    cs0 = fk(0, ["foot_l", "foot_r"])
    stand = {s: (cs0["foot" + s].translation, cs0["foot" + s].rotation) for s in ("_l", "_r")}
    for f in range(1, t_lift + 1 + takeoff_release + 1):
        w = 1.0 if f <= t_lift + 1 else 1 - smooth((f - t_lift - 1) / float(takeoff_release))
        cs = fk(f, ["foot_l", "foot_r"])
        for s, sx in (("_l", 1), ("_r", -1)):
            solve_leg(f, s, sx, cs, stand[s][0], stand[s][1], w, V(sx * 0.3, 1.0, 0.0))

    # --- Legs (landing): feet side by side and wide from touchdown on (planted), knees out ---
    cs_land = fk(t_land, ["foot_l", "foot_r"])
    root_land = out["root"][t_land].translation
    fy = (cs_land["foot_l"].translation.y + cs_land["foot_r"].translation.y) / 2 - root_land.y
    # Foot height/rotation of the standing pose = foot flat on the floor.
    fz = (stand["_l"][0].z + stand["_r"][0].z) / 2
    plant = {"_l": V(stance_half_width, fy, fz), "_r": V(-stance_half_width, fy, fz)}
    plant_rot = {s: stand[s][1] for s in ("_l", "_r")}
    for f in range(legs_blend_start + 1, n + 1):
        w = 1.0 if f >= t_land else smooth((f - legs_blend_start) / float(t_land - legs_blend_start))
        cs = fk(f, ["foot_l", "foot_r"])
        root_t = out["root"][f].translation
        for s, sx in (("_l", 1), ("_r", -1)):
            solve_leg(f, s, sx, cs, root_t + plant[s], plant_rot[s], w, V(sx * 0.8, 1.0, 0.0))
    seq.modify()
    ctrl = seq.get_editor_property("controller")
    ctrl.open_bracket(unreal.Text("Jump slam v2"), False)
    for b, keys_ in out.items():
        ctrl.set_bone_track_keys(b, [k.translation for k in keys_], [k.rotation for k in keys_], [k.scale3d for k in keys_], False)
    ctrl.close_bracket(False)
    seq.set_editor_property("enable_root_motion", True)
    seq.set_editor_property("root_motion_root_lock", unreal.RootMotionRootLock.REF_POSE)
    EAL.save_asset(DIR + asset, only_if_is_dirty=False)
    return {"pelvis_drop_cm": round(drop, 1), "arm_keys_deg": {s: [round(x, 1) for x in keys[s]] for s in keys},
            "plant_l": [round(plant["_l"].x), round(plant["_l"].y), round(plant["_l"].z)], "frames": n}
