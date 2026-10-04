import unreal, math

AL = unreal.AnimationLibrary
EAL = unreal.EditorAssetLibrary
APE = unreal.AnimPoseExtensions
WORLD = unreal.AnimPoseSpaces.WORLD
DIR = "/Game/ParagonCrunch/Characters/Heroes/Crunch/ComboAnim/"
FPS = 30


def V(x, y, z):
    return unreal.Vector(x, y, z)


def dot(a, b):
    return a.x * b.x + a.y * b.y + a.z * b.z


def cross(a, b):
    return V(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x)


def norm(a):
    l = math.sqrt(dot(a, a))
    return a * (1.0 / l) if l > 1e-6 else a


def qmul(a, b):
    return unreal.Quat(
        a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y,
        a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
        a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w,
        a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z)


def qrot(q, v):
    p = qmul(qmul(q, unreal.Quat(v.x, v.y, v.z, 0.0)), unreal.Quat(-q.x, -q.y, -q.z, q.w))
    return V(p.x, p.y, p.z)


def qaxis(axis, deg):
    a = norm(axis)
    h = math.radians(deg) / 2
    s = math.sin(h)
    return unreal.Quat(a.x * s, a.y * s, a.z * s, math.cos(h))


def qbetween(a, b):
    a, b = norm(a), norm(b)
    c = max(-1.0, min(1.0, dot(a, b)))
    axis = cross(a, b)
    if math.sqrt(dot(axis, axis)) < 1e-8:
        return unreal.Quat(0, 0, 0, 1)
    return qaxis(axis, math.degrees(math.acos(c)))


def xf(t, r, s):
    o = unreal.Transform()
    o.translation = t
    o.rotation = r
    o.scale3d = s
    return o


class Skel:
    def __init__(self, seq):
        self.seq = seq
        ref = APE.get_reference_pose(seq.get_editor_property("skeleton"))
        self.bones = [str(b) for b in APE.get_bone_names(ref)]
        self.parent = {}
        for b in self.bones:
            path = [str(x) for x in AL.find_bone_path_to_root(seq, b)]
            self.parent[b] = path[1] if len(path) > 1 else None
        self.children = {b: [] for b in self.bones}
        for b, p in self.parent.items():
            if p:
                self.children[p].append(b)

    def subtree(self, b):
        out, stack = [], [b]
        while stack:
            x = stack.pop()
            out.append(x)
            stack.extend(self.children[x])
        return out

    def cs_at(self, seq, frame):
        pose = APE.get_anim_pose_at_frame(seq, frame, unreal.AnimPoseEvaluationOptions())
        return {b: APE.get_bone_pose(pose, b, WORLD) for b in self.bones}

    def to_local(self, cs):
        return {b: (cs[b] if self.parent[b] is None else
                    unreal.MathLibrary.make_relative_transform(cs[b], cs[self.parent[b]])) for b in self.bones}

    def rotate_subtree(self, cs, bone, q):
        """Rotate bone and all descendants about the bone's position by component-space quat q."""
        pivot = cs[bone].translation
        for b in self.subtree(bone):
            t = cs[b]
            cs[b] = xf(pivot + qrot(q, t.translation - pivot), qmul(q, t.rotation), t.scale3d)

    def two_bone(self, cs, upper, lower, end, target, pole_dir, slack=0.999):
        """Aim upper->lower->end so `end` reaches target; knee/elbow bends toward pole_dir. Returns reach error."""
        A, B, C = cs[upper].translation, cs[lower].translation, cs[end].translation
        l1, l2 = (B - A).length(), (C - B).length()
        d_vec = target - A
        d = max(1e-3, min(d_vec.length(), (l1 + l2) * slack))
        u = norm(d_vec)
        a = (l1 * l1 - l2 * l2 + d * d) / (2 * d)
        h = math.sqrt(max(0.0, l1 * l1 - a * a))
        pole = pole_dir - u * dot(pole_dir, u)
        v = norm(pole)
        Bn = A + u * a + v * h
        Tn = A + u * d
        q1 = qbetween(B - A, Bn - A)
        self.rotate_subtree(cs, upper, q1)
        B2, C2 = cs[lower].translation, cs[end].translation
        q2 = qbetween(C2 - B2, Tn - B2)
        self.rotate_subtree(cs, lower, q2)
        return (target - cs[end].translation).length()
