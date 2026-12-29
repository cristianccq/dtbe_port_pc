"""Preview of SkullGreymon's Dark Shot missile (DW3 EffectModel 107).

Draws the TMD in src/skullgreymon_missile_data.h with the textures of
mods/skullgreymon/effect/mon_efc24.tim (4-bit + CLUT, as the PS1 would, with
semi-transparency) posed by src/skullgreymon_missile_anim.h, next to
SkullGreymon (raw/026SKUL.obj) as a size and direction reference.

Output in OUT (default preview):
  missile_strip.png   one panel every STEP frames
  missile_path.png    the whole flight overlaid
  missile.gif         the 90 frames animated
Usage: python3 preview_missile.py [OUT] [side|34]
"""
import math
import os
import re
import struct
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, HERE)
from timpng import png_read, png_write  # noqa: E402

MISSILE_SCALE = 0.135
W, H, SS = 480, 300, 2
# Where the effect starts, in the .obj's units (DW3, y up): the dorsal missile
LAUNCH_OBJ = (0.0, 1900.0, -700.0)


def load_header_bytes(path, name):
    s = open(path).read()
    s = s[s.index(name):]
    return bytes(int(x, 16) for x in re.findall(r"0x([0-9A-Fa-f]{2})", s[: s.index("};")]))


def load_anim(path):
    s = open(path).read()
    nb = int(re.search(r"SKULLGREYMON_MISSILE_BONES (\d+)", s).group(1))
    parents = [int(x) for x in re.search(r"PARENTS\[[^]]*\] = \{([^}]*)\}", s).group(1).split(",")]
    body = s[s.index("SKULLGREYMON_MISSILE_ANIM["):]
    nums = [int(x) for x in re.findall(r"-?\d+", body[body.index("= {"):body.index("};")]) if True]
    frames = []
    per_frame = nb * 9 + 1  # + the frame number in the comment
    for i in range(0, len(nums), per_frame):
        chunk = nums[i:i + nb * 9]
        frames.append([(chunk[b * 9:b * 9 + 3], chunk[b * 9 + 3:b * 9 + 6], chunk[b * 9 + 6:b * 9 + 9]) for b in range(nb)])
    return parents, frames


def load_vram(path):
    vram = np.zeros((512, 1024), np.uint16)
    d = open(path, "rb").read()
    p = 0
    while p + 8 <= len(d):
        mg, fl = struct.unpack_from("<II", d, p)
        if mg != 0x10:
            break
        q = p + 8
        blocks = 2 if fl & 8 else 1
        for _ in range(blocks):
            n, x, y, w, h = struct.unpack_from("<IHHHH", d, q)
            px = np.frombuffer(d, np.uint16, w * h, q + 12).reshape(h, w)
            vram[y:y + h, x:x + w] = px
            q += n
        p = q
    return vram


def parse_tmd(b):
    n = struct.unpack_from("<I", b, 8)[0]
    objs = []
    for i in range(n):
        vt, vn, nt, nn, pt, pn, _ = struct.unpack_from("<7I", b, 12 + 28 * i)
        V = np.array([struct.unpack_from("<3h", b, 12 + vt + 8 * k) for k in range(vn)], float)
        N = np.array([struct.unpack_from("<3h", b, 12 + nt + 8 * k) for k in range(nn)], float) / 4096
        prims = []
        p = 12 + pt
        for _ in range(pn):
            olen, ilen, flag, mode = struct.unpack_from("<4B", b, p)
            body = b[p + 4:p + 4 + ilen * 4]
            p += 4 + ilen * 4
            quad = mode & 0x08
            nv = 4 if quad else 3
            semi = bool(mode & 0x02)
            uv = [(body[k * 4], body[k * 4 + 1]) for k in range(nv)]
            cba = struct.unpack_from("<H", body, 2)[0]
            tsb = struct.unpack_from("<H", body, 6)[0]
            o = nv * 4
            lit = not (mode & 0x01)
            gour = (mode & 0x10) != 0
            rgb = (128, 128, 128)
            if lit:
                if gour:
                    pairs = struct.unpack_from("<%dH" % (nv * 2), body, o)
                    nidx = pairs[0::2]
                    vidx = pairs[1::2]
                else:
                    vals = struct.unpack_from("<%dH" % (nv + 1), body, o)
                    nidx = [vals[0]] * nv
                    vidx = vals[1:]
            else:
                rgb = tuple(body[o:o + 3])
                vidx = struct.unpack_from("<%dH" % nv, body, o + 4)
                nidx = None
            prims.append(dict(v=list(vidx), n=nidx, uv=uv, cba=cba, tsb=tsb, semi=semi, rgb=rgb))
        objs.append((V, N, prims))
    return objs


def rot_zyx(r):
    ax, ay, az = (v * 2 * math.pi / 4096 for v in r)
    cx, sx, cy, sy, cz, sz = math.cos(ax), math.sin(ax), math.cos(ay), math.sin(ay), math.cos(az), math.sin(az)
    rx = np.array([[1, 0, 0], [0, cx, -sx], [0, sx, cx]])
    ry = np.array([[cy, 0, sy], [0, 1, 0], [-sy, 0, cy]])
    rz = np.array([[cz, -sz, 0], [sz, cz, 0], [0, 0, 1]])
    return rz @ ry @ rx


def bone_worlds(parents, keys):
    out = []
    for b, (pos, rot, scl) in enumerate(keys):
        m = rot_zyx(rot) * (np.array(scl) / 4096.0)[None, :]
        t = np.array(pos, float)
        if parents[b] >= 0:
            pm, ptr = out[parents[b]]
            m, t = pm @ m, pm @ t + ptr
        out.append((m, t))
    return out


class Canvas:
    def __init__(self, view):
        self.img = np.zeros((H * SS, W * SS, 3))
        self.img[:] = (24, 22, 34)
        self.zb = np.full((H * SS, W * SS), 1e18)
        self.view = view

    def project(self, P):
        """P: DW3 units (y down). Returns screen x, y, depth."""
        R, scale, cx, cy = self.view
        Q = P @ R.T
        return Q[:, 0] * scale * SS + cx * SS, Q[:, 1] * scale * SS + cy * SS, Q[:, 2]

    def tri(self, X, Y, Z, shade, cull=None, blend=None):
        """shade(l0, l1, l2) -> (rgb[N,3], mask[N]); blend: abr or None."""
        x0, y0, x1, y1, x2, y2 = X[0], Y[0], X[1], Y[1], X[2], Y[2]
        d = (y1 - y2) * (x0 - x2) + (x2 - x1) * (y0 - y2)
        if abs(d) < 1e-9 or (cull is not None and d * cull < 0):
            return
        minx = max(int(min(x0, x1, x2)), 0); maxx = min(int(max(x0, x1, x2)) + 1, W * SS)
        miny = max(int(min(y0, y1, y2)), 0); maxy = min(int(max(y0, y1, y2)) + 1, H * SS)
        if minx >= maxx or miny >= maxy:
            return
        gx, gy = np.meshgrid(np.arange(minx, maxx) + .5, np.arange(miny, maxy) + .5)
        l0 = ((y1 - y2) * (gx - x2) + (x2 - x1) * (gy - y2)) / d
        l1 = ((y2 - y0) * (gx - x2) + (x0 - x2) * (gy - y2)) / d
        l2 = 1 - l0 - l1
        m = (l0 >= -1e-6) & (l1 >= -1e-6) & (l2 >= -1e-6)
        if not m.any():
            return
        z = l0 * Z[0] + l1 * Z[1] + l2 * Z[2]
        zz = self.zb[miny:maxy, minx:maxx]
        m &= z < zz
        if not m.any():
            return
        col, ok, stp = shade(l0[m], l1[m], l2[m])
        sub = self.img[miny:maxy, minx:maxx]
        ys, xs = np.nonzero(m)
        ys, xs = ys[ok], xs[ok]
        col, stp = col[ok], stp[ok]
        bg = sub[ys, xs]
        if blend is not None:
            f = col
            mixed = {0: 0.5 * bg + 0.5 * f, 1: bg + f, 2: bg - f, 3: bg + 0.25 * f}[blend]
            col = np.where(stp[:, None], mixed, f)
        else:
            zz[ys, xs] = z[m][ok]
        sub[ys, xs] = np.clip(col, 0, 255)

    def output(self):
        return self.img.reshape(H, SS, W, SS, 3).mean((1, 3)).astype(np.uint8)


def draw_tmd_object(cv, vram, obj, m, t, light_dir):
    V, N, prims = obj
    if not np.abs(m).sum() > 1e-6:
        return
    P = V @ m.T + t
    X, Y, Z = cv.project(P)
    for pr in prims:
        tp = pr["tsb"]
        tx, ty = (tp & 0xF) * 64, ((tp >> 4) & 1) * 256
        abr = (tp >> 5) & 3
        cx, cy = (pr["cba"] & 0x3F) * 16, pr["cba"] >> 6
        clut = vram[cy, cx:cx + 16]
        if pr["n"] is not None and len(N):
            nw = N[pr["n"]] @ m.T
            nw /= np.maximum(np.linalg.norm(nw, axis=1, keepdims=True), 1e-9)
            inten = 0.45 + 0.75 * np.clip(-(nw @ light_dir), 0, 1)
        else:
            inten = None
        rgb = np.array(pr["rgb"], float) / 128.0
        idx = pr["v"]
        tris = [(0, 1, 2)] if len(idx) == 3 else [(0, 1, 2), (1, 3, 2)]
        for a, b_, c in tris:
            sel = [a, b_, c]
            uv = np.array([pr["uv"][k] for k in sel], float)
            it = None if inten is None else inten[sel]

            def shade(l0, l1, l2, uv=uv, it=it):
                u = (l0 * uv[0, 0] + l1 * uv[1, 0] + l2 * uv[2, 0]).astype(int) & 0xFF
                v = (l0 * uv[0, 1] + l1 * uv[1, 1] + l2 * uv[2, 1]).astype(int) & 0xFF
                word = vram[(ty + v) & 511, (tx + (u >> 2)) & 1023]
                ci = (word >> ((u & 3) * 4)) & 0xF
                c = clut[ci]
                ok = c != 0
                col = np.stack([(c & 31), (c >> 5) & 31, (c >> 10) & 31], 1).astype(float) * 8.25
                if it is not None:
                    col *= (l0 * it[0] + l1 * it[1] + l2 * it[2])[:, None]
                else:
                    col *= rgb[None, :]
                return col, ok, (c >> 15) == 1

            vi = [idx[k] for k in sel]
            cv.tri(X[vi], Y[vi], Z[vi], shade, cull=1, blend=abr if pr["semi"] else None)


class Skull:
    def __init__(self):
        raw = os.path.join(ROOT, "mods", "skullgreymon", "raw")
        self.tex, _ = png_read(os.path.join(raw, "texture.png"))
        V, VT, F = [], [], []
        for l in open(os.path.join(raw, "026SKUL.obj")):
            p = l.split()
            if not p:
                continue
            if p[0] == "v":
                V.append([float(x) for x in p[1:4]])
            elif p[0] == "vt":
                VT.append([float(x) for x in p[1:3]])
            elif p[0] == "f":
                ix = [tuple(int(i) if i else 0 for i in s.split("/")[:2]) for s in p[1:]]
                for k in range(1, len(ix) - 1):
                    F.append((ix[0], ix[k], ix[k + 1]))
        V = np.array(V)
        # .obj (y up, faces +z) -> DW3 (y down): 180 degrees about x
        self.V = V * np.array([1, -1, -1])
        self.VT = np.array(VT)
        self.F = F

    def draw(self, cv):
        X, Y, Z = cv.project(self.V)
        TH, TW = self.tex.shape[:2]
        for (a, ta), (b, tb), (c, tc) in self.F:
            i = [a - 1, b - 1, c - 1]
            n = np.cross(self.V[i[1]] - self.V[i[0]], self.V[i[2]] - self.V[i[0]])
            nn = np.linalg.norm(n)
            if nn == 0:
                continue
            light = 0.45 + 0.55 * abs((cv.view[0] @ (n / nn))[2])
            t = np.array([self.VT[ta - 1], self.VT[tb - 1], self.VT[tc - 1]])

            def shade(l0, l1, l2, t=t, light=light):
                u = l0 * t[0, 0] + l1 * t[1, 0] + l2 * t[2, 0]
                v = l0 * t[0, 1] + l1 * t[1, 1] + l2 * t[2, 1]
                tx = np.clip((u * TW).astype(int), 0, TW - 1)
                ty = np.clip(((1 - v) * TH).astype(int), 0, TH - 1)
                col = self.tex[ty, tx][:, :3].astype(float) * light
                return col, np.ones(len(u), bool), np.zeros(len(u), bool)

            cv.tri(X[i], Y[i], Z[i], shade)


def view_matrix(kind):
    # screen x = -z (SkullGreymon faces -z, towards the target on the right),
    # screen y = y (down), depth = x (camera on +x looking -x)
    side = np.array([[0, 0, -1], [0, 1, 0], [-1, 0, 0]], float)
    if kind == "side":
        R = side
    else:
        yaw = math.radians(35)
        c, s = math.cos(yaw), math.sin(yaw)
        R = side @ np.array([[c, 0, s], [0, 1, 0], [-s, 0, c]])
        pitch = math.radians(-12)
        c, s = math.cos(pitch), math.sin(pitch)
        R = np.array([[1, 0, 0], [0, c, -s], [0, s, c]]) @ R
    return (R, 0.021, W * 0.2, H * 0.9)


def gif_write(path, frames, delay=3):
    """Minimal GIF89a, 3-3-2 palette, uncompressed LZW (clear every 254 codes)."""
    h, w, _ = frames[0].shape
    pal = bytearray()
    for i in range(256):
        pal += bytes(((i >> 5) * 255 // 7, ((i >> 2) & 7) * 255 // 7, (i & 3) * 255 // 3))
    out = bytearray(b"GIF89a" + struct.pack("<HHBBB", w, h, 0xF7, 0, 0) + pal)
    out += b"\x21\xFF\x0BNETSCAPE2.0\x03\x01\x00\x00\x00"
    for f in frames:
        q = ((f[..., 0].astype(int) >> 5) << 5) | ((f[..., 1].astype(int) >> 5) << 2) | (f[..., 2].astype(int) >> 6)
        out += b"\x21\xF9\x04\x04" + struct.pack("<H", delay) + b"\x00\x00"
        out += b"\x2C" + struct.pack("<HHHHB", 0, 0, w, h, 0) + b"\x08"
        bits = bitn = 0
        data = bytearray()

        def put(code):
            nonlocal bits, bitn
            bits |= code << bitn
            bitn += 9
            while bitn >= 8:
                data.append(bits & 0xFF)
                bits >>= 8
                bitn -= 8

        px = q.ravel().tolist()
        for i in range(0, len(px), 254):
            put(256)
            for c in px[i:i + 254]:
                put(c)
        put(257)
        if bitn:
            data.append(bits & 0xFF)
        for i in range(0, len(data), 255):
            blk = data[i:i + 255]
            out += bytes([len(blk)]) + blk
        out += b"\x00"
    out += b"\x3B"
    open(path, "wb").write(out)


def main():
    out_dir = sys.argv[1] if len(sys.argv) > 1 else "preview"
    kind = sys.argv[2] if len(sys.argv) > 2 else "34"
    os.makedirs(out_dir, exist_ok=True)
    tmd = parse_tmd(load_header_bytes(os.path.join(ROOT, "src", "skullgreymon_missile_data.h"), "SKULLGREYMON_MISSILE_TMD_RAW"))
    parents, frames = load_anim(os.path.join(ROOT, "src", "skullgreymon_missile_anim.h"))
    vram = load_vram(os.path.join(ROOT, "mods", "skullgreymon", "effect", "mon_efc24.tim"))
    view = view_matrix(kind)
    skull = Skull()
    base = Canvas(view)
    skull.draw(base)
    launch = np.array(LAUNCH_OBJ) * np.array([1, -1, -1])
    light = np.array([0.3, 0.6, -0.75])
    light /= np.linalg.norm(light)

    def frame_canvas(fi, cv=None):
        if cv is None:
            cv = Canvas(view)
            cv.img[:] = base.img
            cv.zb[:] = base.zb
        for b, (m, t) in enumerate(bone_worlds(parents, frames[fi])):
            # the animation's positions are in TMD units; draw in DW3 units
            draw_tmd_object(cv, vram, tmd[b], m / MISSILE_SCALE, t / MISSILE_SCALE + launch, light)
        return cv

    imgs = [frame_canvas(i).output() for i in range(len(frames))]
    gif_write(os.path.join(out_dir, "missile.gif"), imgs[::2], delay=6)
    step = 6
    sel = list(range(0, len(frames), step))
    cols = 5
    rows = (len(sel) + cols - 1) // cols
    tw, th = W // 2, H // 2
    strip = np.zeros((rows * th, cols * tw, 3), np.uint8)
    for k, fi in enumerate(sel):
        im = imgs[fi].reshape(th, 2, tw, 2, 3).mean((1, 3)).astype(np.uint8)
        strip[(k // cols) * th:(k // cols + 1) * th, (k % cols) * tw:(k % cols + 1) * tw] = im
    png_write(os.path.join(out_dir, "missile_strip.png"), strip)
    path = Canvas(view)
    path.img[:] = base.img
    path.zb[:] = base.zb
    for fi in range(0, len(frames), 8):
        frame_canvas(fi, path)
    png_write(os.path.join(out_dir, "missile_path.png"), path.output())
    print("wrote", out_dir, "frames", len(frames), "strip", sel)


if __name__ == "__main__":
    main()
