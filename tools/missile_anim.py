"""DW3 EffectModel 107 (SkullGreymon's Dark Shot missile, 2048.bin) animation.

Reads the model's bone list (entry 10) and the bones' key files, and poses them
the way dw3_decomp's FIGHTSTG_poseBone does: per bone three key lists
(position, rotation, scale) of (x, y, z, frame), interpolated linearly; a
frame past the last key interpolates towards the 30000 terminator. The motion
(entry 1) plays frames 1..90.
"""
import math
import struct

MODEL_ENTRY = 10
MOTION_ENTRY = 1
FIRST_FRAME = 1
LAST_FRAME = 90
END_PAD = 30000

MESH_NAMES = {5: "plume", 6: "ring", 7: "body", 8: "flash"}


def _entry(buf, arch, i):
    return arch + struct.unpack_from("<I", buf, arch + 4 * i)[0]


def read_keys(buf, keyfile):
    arch = _entry(buf, 0, keyfile)
    tracks = []
    for j in range(3):
        a = _entry(buf, arch, j)
        keys = []
        while True:
            k = struct.unpack_from("<4h", buf, a)
            a += 8
            keys.append(k)
            if k[3] == END_PAD:
                break
        tracks.append(keys)
    return tracks


def read_bones(buf):
    """[(parent, mesh_entry, keyfile)] for bones 1..n (bone 0 is the root)."""
    o = _entry(buf, 0, MODEL_ENTRY)
    tex, count_m1 = struct.unpack_from("<ii", buf, o)
    bones = []
    for i in range(count_m1):
        bones.append(struct.unpack_from("<3i", buf, o + 8 + 12 * i))
    return bones


def read_motion(buf):
    o = _entry(buf, _entry(buf, 0, MOTION_ENTRY), 0)
    steps = []
    while True:
        s = struct.unpack_from("<4h", buf, o)
        o += 8
        if s[0] == 0x7FFF or s[1] == 0:
            break
        steps.append(s)
    frames = []
    for index, count, frame, end in steps:
        frames.extend(frame + i for i in range(count))
    return frames


def pose_track(keys, frame):
    """FIGHTSTG_poseBone for one key list (GTE gpf12: 12-bit fixed lerp)."""
    for i, k in enumerate(keys):
        if k[3] == frame:
            return k[:3]
        if k[3] >= frame:
            break
    cur, prev = keys[i], keys[i - 1]
    t = ((frame - prev[3]) << 12) // (cur[3] - prev[3])
    return tuple(prev[c] + (((cur[c] - prev[c]) * t) >> 12) for c in range(3))


def rot_zyx(r):
    """RotMatrixZYX_gte: Rz * Ry * Rx, 4096 = full turn."""
    ax, ay, az = (v * 2 * math.pi / 4096 for v in r)
    cx, sx, cy, sy, cz, sz = math.cos(ax), math.sin(ax), math.cos(ay), math.sin(ay), math.cos(az), math.sin(az)
    rx = [[1, 0, 0], [0, cx, -sx], [0, sx, cx]]
    ry = [[cy, 0, sy], [0, 1, 0], [-sy, 0, cy]]
    rz = [[cz, -sz, 0], [sz, cz, 0], [0, 0, 1]]
    mul = lambda a, b: [[sum(a[i][k] * b[k][j] for k in range(3)) for j in range(3)] for i in range(3)]
    return mul(mul(rz, ry), rx)


def bone_worlds(buf, frame, bones=None, keys=None):
    """World 3x4 matrices (float, DW3 units) of bones 1..n at FRAME."""
    bones = bones or read_bones(buf)
    keys = keys or {kf: read_keys(buf, kf) for _, _, kf in bones}
    worlds = [([[1, 0, 0], [0, 1, 0], [0, 0, 1]], [0.0, 0.0, 0.0])]
    out = []
    for parent, mesh, kf in bones:
        pos, rot, scl = (pose_track(t, frame) for t in keys[kf])
        m = rot_zyx(rot)
        m = [[m[i][j] * scl[j] / 4096 for j in range(3)] for i in range(3)]
        pm, pt = worlds[parent]
        wm = [[sum(pm[i][k] * m[k][j] for k in range(3)) for j in range(3)] for i in range(3)]
        wt = [sum(pm[i][k] * pos[k] for k in range(3)) + pt[i] for i in range(3)]
        worlds.append((wm, wt))
        out.append(dict(mesh=mesh, parent=parent, pos=pos, rot=rot, scale=scl, m=wm, t=wt))
    return out


if __name__ == "__main__":
    import os
    here = os.path.dirname(os.path.abspath(__file__))
    buf = open(os.path.join(here, "..", "..", "dw2003-native", "data", "files", "2048.bin"), "rb").read()
    print("bones", read_bones(buf))
    fr = read_motion(buf)
    print("motion frames", fr[0], "..", fr[-1], len(fr))
    for f in (1, 7, 14, 20, 27, 40, 61, 75, 90):
        print(f, [(MESH_NAMES[b["mesh"]], b["pos"], b["rot"], b["scale"]) for b in bone_worlds(buf, f)])
