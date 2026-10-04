import unreal, math, json

AL = unreal.AnimationLibrary
EAL = unreal.EditorAssetLibrary
DIR = "/Game/ParagonCrunch/Characters/Heroes/Crunch/ComboAnim/"
FPS = 30


def load(n):
    return unreal.load_asset(DIR + n)


def smooth(x):
    return x * x * (3 - 2 * x)


def sample_pose(seq, bones, t):
    t = max(0.0, min(t, seq.get_play_length()))
    return [AL.get_bone_pose_for_time(seq, b, t, False) for b in bones]



def src_time(seg, f):
    # Output frame -> source time. Optional hold stretches [start, hold_at] by `extra` seconds,
    # easing out so the pose lingers just before the strike (attack telegraph).
    u = (f - seg["o0"]) / FPS
    h = seg["hold"]
    if not h:
        return seg["start"] + u * seg["rate"]
    w = h["at"] - seg["start"]
    w2 = w + h["extra"]
    if u <= w2:
        return seg["start"] + w * math.sin(u / w2 * math.pi / 2)
    return h["at"] + (u - w2)


def bake(out_name, parts, allow_resize=False):
    """parts: list of dict(anim, start, end, blend_frames, hold) - blend_frames = crossfade with previous part,
    hold = optional {"at": source time, "extra": seconds} windup stretch, rate = playback speed (no hold)."""
    seqs = [load(p["anim"]) for p in parts]
    bones = [str(b) for b in AL.get_animation_track_names(seqs[0])]

    # Build timeline: each part occupies [offset, offset + len) in output frames.
    segs, offset = [], 0
    for i, p in enumerate(parts):
        n = int(round(((p["end"] - p["start"]) / p.get("rate", 1.0) + (p["hold"]["extra"] if p.get("hold") else 0)) * FPS))
        bf = p.get("blend_frames", 0) if i > 0 else 0
        offset = offset - bf if i > 0 else 0
        segs.append({"seq": seqs[i], "start": p["start"], "o0": offset, "o1": offset + n, "bf": bf, "anim": p["anim"], "hold": p.get("hold"), "rate": p.get("rate", 1.0)})
        offset += n
    total = segs[-1]["o1"]  # number of frames; keys = total + 1

    pos = {b: [] for b in bones}
    rot = {b: [] for b in bones}
    scl = {b: [] for b in bones}

    for f in range(total + 1):
        active = [s for s in segs if s["o0"] <= f <= s["o1"]]
        if len(active) == 1 or f == 0:
            s = active[0]
            w = None
        else:
            a, b = active[0], active[1]
            w = smooth((f - b["o0"]) / float(b["bf"])) if b["bf"] > 0 else 1.0
        if w is None:
            p = sample_pose(s["seq"], bones, src_time(s, f))
            for i, bn in enumerate(bones):
                pos[bn].append(p[i].translation); rot[bn].append(p[i].rotation); scl[bn].append(p[i].scale3d)
        else:
            pa = sample_pose(a["seq"], bones, src_time(a, f))
            pb = sample_pose(b["seq"], bones, src_time(b, f))
            for i, bn in enumerate(bones):
                ta, tb = pa[i], pb[i]
                pos[bn].append(ta.translation + (tb.translation - ta.translation) * w)
                rot[bn].append(unreal.MathLibrary.quat_slerp(ta.rotation, tb.rotation, w))
                scl[bn].append(ta.scale3d + (tb.scale3d - ta.scale3d) * w)

    path = DIR + out_name
    if EAL.does_asset_exist(path):
        # Rewrite in place so Montages referencing this sequence stay valid.
        out = unreal.load_asset(path)
        if AL.get_num_frames(out) != total and not allow_resize:
            raise RuntimeError("frame count changed (%d -> %d); recreate dependent montages" % (AL.get_num_frames(out), total))
        out.modify()
    else:
        out = EAL.duplicate_asset(DIR + parts[0]["anim"], path)
    ctrl = out.get_editor_property("controller")
    ctrl.open_bracket(unreal.Text("Bake combo"), False)
    ctrl.set_number_of_frames(unreal.FrameNumber(total), False)
    for bn in bones:
        ctrl.set_bone_track_keys(bn, pos[bn], rot[bn], scl[bn], False)
    ctrl.close_bracket(False)
    EAL.save_asset(path, only_if_is_dirty=False)
    return {"asset": path, "frames": total, "length": round(total / FPS, 3),
            "segments": [{"anim": s["anim"], "start_s": round(s["o0"] / FPS, 3), "end_s": round(s["o1"] / FPS, 3),
                          "src_start": s["start"], "blend_frames": s["bf"]} for s in segs]}
