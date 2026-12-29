#!/usr/bin/env python3
"""
Converts Digimon World 3 / 2003 (dw3_decomp / dw2003-native) SkullGreymon (0634.bin)
and its signature Dark Shot / Ground Zero 3D organic shark-missile (2048.bin, EffectModel 107)
into native PS1 Digimon Rumble Arena (dtbe_pc) assets:

  - mods/skullgreymon/chara/25.tim   (Authentic DW3 4-bit texture atlas + 8 CLUTs at VRAM 384,0)
  - mods/skullgreymon/chara/25.tmd   (Authentic DW3 22-bone, 697-polygon 3D skeletal mesh)
  - mods/skullgreymon/chara/25.mop   (All 33 FIGHTER_CLIP_* animations adapted from DW3 motions)
  - mods/skullgreymon/chara/25.loop  (Loop table for all 33 clips)
  - mods/skullgreymon/effect/mon_efc24.tim (Explosion/spark sheets + 3D Dark Shot missile textures)
  - src/skullgreymon_missile_data.h  (Embedded PS1 TMD for 3D Dark Shot Shark-Missile + Exhaust + Ring)
"""

import math
import os
import shutil
import struct

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
MOD_DIR = os.path.join(ROOT, "mods", "skullgreymon")
ASSETS_US = os.path.normpath(os.path.join(ROOT, "..", "dtbe_decomp", "assets", "us"))
DW3_FILES = os.environ.get("DW3_FILES") or os.path.normpath(os.path.join(ROOT, "..", "dw2003-native", "data", "files"))

SKULL_SCALE = 0.115
MISSILE_SCALE = 0.135


# ---------------------------------------------------------------------------
# DW3 Archive & RLEN Decompressor (matches dw3_decomp/src/engine/file/)
# ---------------------------------------------------------------------------
def rlen_decompress_if_needed(data, pos):
    magic = struct.unpack_from("<I", data, pos)[0]
    if magic != 0x4E454C52:  # "RLEN"
        return data[pos:]
    src = pos + 8
    out = bytearray()
    while src < len(data):
        c = data[src]
        if c == 0:
            break
        if c & 0x80:
            n = c & 0x7F
            val = data[src + 1]
            out.extend([val] * n)
            src += 2
        else:
            n = c
            out.extend(data[src + 1 : src + 1 + n])
            src += 1 + n
    return bytes(out)


def get_archive_entry(buf, arch_off, idx):
    rel = struct.unpack_from("<I", buf, arch_off + (idx & 0xFFFF) * 4)[0]
    return arch_off + rel


def ps1_get_clut(cx, cy):
    return ((cy & 0x1FF) << 6) | ((cx >> 4) & 0x3F)


def ps1_get_tpage(tp, abr, x, y):
    return (((tp & 0x3) << 7) | ((abr & 0x3) << 5) | ((y & 0x100) >> 4) |
            (((x & 0x3FF) >> 6) & 0xF) | ((y & 0x200) << 2))


def pack_tim_4bit(px_x, px_y, px_w_hw, px_h, pdata, clut_x, clut_y, clut_bytes):
    out = bytearray()
    out.extend(struct.pack("<II", 0x10, 0x08))  # 4-bit TIM with CLUT
    out.extend(struct.pack("<IHHHH", 12 + len(clut_bytes), clut_x, clut_y, len(clut_bytes) // 2, 1))
    out.extend(clut_bytes)
    out.extend(struct.pack("<IHHHH", 12 + len(pdata), px_x, px_y, px_w_hw, px_h))
    out.extend(pdata)
    return out


# ---------------------------------------------------------------------------
# Parse DW3 Mesh Commands & Textures (matches dw3_decomp model_mesh.c)
# ---------------------------------------------------------------------------
def extract_dw3_vram_page(bin_bytes, tex_entry_idx):
    arch_off = struct.unpack_from("<I", bin_bytes, tex_entry_idx * 4)[0]
    rel0 = struct.unpack_from("<I", bin_bytes, arch_off)[0]
    raw_tim = rlen_decompress_if_needed(bin_bytes, arch_off + rel0)
    magic, flag = struct.unpack_from("<II", raw_tim, 0)
    assert magic == 0x10 and (flag & 7) == 2, f"Unexpected TIM format {magic:#x}/{flag:#x}"
    isz, ix, iy, iw, ih = struct.unpack_from("<IHHHH", raw_tim, 8)
    assert iw == 64 and ih == 256
    pixels = raw_tim[20 : 20 + 64 * 2 * 256]
    return pixels  # 128 bytes per row x 256 rows


def collect_dw3_model_cluts(bin_bytes, model_entry_idx):
    moff = struct.unpack_from("<I", bin_bytes, model_entry_idx * 4)[0]
    tex_e, bcnt_m1 = struct.unpack_from("<ii", bin_bytes, moff)
    cluts = set()
    for bi in range(1, bcnt_m1 + 1):
        parent, mesh_e, key_e = struct.unpack_from("<iii", bin_bytes, moff + 8 + (bi - 1) * 12)
        arch = struct.unpack_from("<I", bin_bytes, mesh_e * 4)[0]
        p = get_archive_entry(bin_bytes, arch, 2)
        quad = textured = lit = 0
        while bin_bytes[p] != 0xFF:
            op = bin_bytes[p]
            hi, lo = op >> 4, op & 0xF
            if hi != 0:
                if hi == 8: quad = lo
                elif hi == 9: textured = lo
                elif hi == 12: lit = lo
                p += 1
            else:
                if lo == 1:
                    cx_off = bin_bytes[p + 4]
                    cy_off = bin_bytes[p + 5]
                    cluts.add((cx_off, cy_off))
                    p += 7
                elif lo in (2, 3, 4, 5):
                    p += 4
                elif lo == 0:
                    while bin_bytes[p] == 0:
                        p += 1
                        n = 4 if quad else 3
                        p += n + (n if lit else 0) + (n * 2 if textured else 0)
    return sorted(cluts)


def convert_dw3_mesh_to_tmd_object(bin_bytes, mesh_entry_idx, scale, vram_x, clut_remap=None, double_sided_unlit=False):
    arch = struct.unpack_from("<I", bin_bytes, mesh_entry_idx * 4)[0]
    v_off = get_archive_entry(bin_bytes, arch, 0)
    n_off = get_archive_entry(bin_bytes, arch, 1)
    c_off = get_archive_entry(bin_bytes, arch, 2)

    vcnt = struct.unpack_from("<h", bin_bytes, v_off)[0]
    verts = []
    for vi in range(vcnt):
        vx, vy, vz = struct.unpack_from("<hhh", bin_bytes, v_off + 6 + vi * 6)
        sx = max(-32767, min(32767, int(round(vx * scale))))
        sy = max(-32767, min(32767, int(round(vy * scale))))
        sz = max(-32767, min(32767, int(round(vz * scale))))
        verts.append((sx, sy, sz))

    ncnt = struct.unpack_from("<h", bin_bytes, n_off)[0]
    norms = []
    for ni in range(ncnt):
        nx, ny, nz = struct.unpack_from("<hhh", bin_bytes, n_off + 6 + ni * 6)
        norms.append((
            max(-4096, min(4095, nx)),
            max(-4096, min(4095, ny)),
            max(-4096, min(4095, nz)),
        ))
    if not norms:
        norms.append((0, -4096, 0))

    prims = []
    p = c_off
    quad = textured = lit = gouraud = abr = 0
    u_base = v_base = 0
    cur_cba = ps1_get_clut(vram_x, 240)
    cur_tsb = ps1_get_tpage(0, 0, vram_x, 0)
    flat_rgb = (0x80, 0x80, 0x80)

    while bin_bytes[p] != 0xFF:
        op = bin_bytes[p]
        hi, lo = op >> 4, op & 0xF
        if hi != 0:
            if hi == 8: quad = lo
            elif hi == 9: textured = lo
            elif hi == 12: lit = lo
            elif hi == 13: gouraud = lo
            elif hi == 14:
                abr = lo
                cur_tsb = ps1_get_tpage(0, abr - 1 if abr > 0 else 0, vram_x, 0)
            p += 1
        else:
            if lo == 1:
                c1, c2, c3, cx_off, cy_off, tp = bin_bytes[p + 1 : p + 7]
                u_base = c1 + (c2 << 8)
                v_base = c3
                if clut_remap and (cx_off, cy_off) in clut_remap:
                    rcx, rcy = clut_remap[(cx_off, cy_off)]
                else:
                    rcx, rcy = vram_x + cx_off, cy_off
                cur_cba = ps1_get_clut(rcx, rcy)
                cur_tsb = ps1_get_tpage(tp, abr - 1 if abr > 0 else 0, vram_x + (c2 << 6), 0)
                p += 7
            elif lo in (2, 3, 4, 5):
                if lo == 2:
                    flat_rgb = (bin_bytes[p + 1], bin_bytes[p + 2], bin_bytes[p + 3])
                p += 4
            elif lo == 0:
                while bin_bytes[p] == 0:
                    p += 1
                    n = 4 if quad else 3
                    v_idx = list(bin_bytes[p : p + n])
                    p += n
                    if lit:
                        n_idx = list(bin_bytes[p : p + n])
                        p += n
                    else:
                        n_idx = [0] * n
                    if textured:
                        raw_uv = bin_bytes[p : p + n * 2]
                        p += n * 2
                        uvs = [
                            (max(0, min(255, raw_uv[k * 2] + (u_base & 0xFF))),
                             max(0, min(255, raw_uv[k * 2 + 1] + v_base)))
                            for k in range(n)
                        ]
                    else:
                        uvs = [(0, 0)] * n

                    semi_bit = 0x02 if abr > 0 else 0x00

                    if not quad:
                        if lit and gouraud:
                            # GsTMDfastTG3L: mode 0x34 (or 0x36 semi), flag=0, olen=9, ilen=6 (28 bytes)
                            prims.append(struct.pack(
                                "<BBBB BBH BBH BBH HH HH HH",
                                9, 6, 0, 0x34 | semi_bit,
                                uvs[0][0], uvs[0][1], cur_cba,
                                uvs[1][0], uvs[1][1], cur_tsb,
                                uvs[2][0], uvs[2][1], 0,
                                n_idx[0], v_idx[0],
                                n_idx[1], v_idx[1],
                                n_idx[2], v_idx[2],
                            ))
                        elif lit:
                            # GsTMDfastTF3L: mode 0x24, flag=0, olen=7, ilen=5 (24 bytes)
                            prims.append(struct.pack(
                                "<BBBB BBH BBH BBH HHHH",
                                7, 5, 0, 0x24 | semi_bit,
                                uvs[0][0], uvs[0][1], cur_cba,
                                uvs[1][0], uvs[1][1], cur_tsb,
                                uvs[2][0], uvs[2][1], 0,
                                n_idx[0], v_idx[0], v_idx[1], v_idx[2],
                            ))
                        else:
                            # GsTMDfastTNF3: mode 0x25, flag=1, olen=7, ilen=6 (28 bytes)
                            r0, g0, b0 = flat_rgb
                            prims.append(struct.pack(
                                "<BBBB BBH BBH BBH BBBB HHHH",
                                7, 6, 1, 0x25 | semi_bit,
                                uvs[0][0], uvs[0][1], cur_cba,
                                uvs[1][0], uvs[1][1], cur_tsb,
                                uvs[2][0], uvs[2][1], 0,
                                r0, g0, b0, 0,
                                v_idx[0], v_idx[1], v_idx[2], 0,
                            ))
                            if double_sided_unlit:
                                prims.append(struct.pack(
                                    "<BBBB BBH BBH BBH BBBB HHHH",
                                    7, 6, 1, 0x25 | semi_bit,
                                    uvs[0][0], uvs[0][1], cur_cba,
                                    uvs[2][0], uvs[2][1], cur_tsb,
                                    uvs[1][0], uvs[1][1], 0,
                                    r0, g0, b0, 0,
                                    v_idx[0], v_idx[2], v_idx[1], 0,
                                ))
                    else:
                        if lit and gouraud:
                            # GsTMDfastTG4L: mode 0x3C, flag=0, olen=12, ilen=8 (36 bytes)
                            prims.append(struct.pack(
                                "<BBBB BBH BBH BBH BBH HH HH HH HH",
                                12, 8, 0, 0x3C | semi_bit,
                                uvs[0][0], uvs[0][1], cur_cba,
                                uvs[1][0], uvs[1][1], cur_tsb,
                                uvs[2][0], uvs[2][1], 0,
                                uvs[3][0], uvs[3][1], 0,
                                n_idx[0], v_idx[0],
                                n_idx[1], v_idx[1],
                                n_idx[2], v_idx[2],
                                n_idx[3], v_idx[3],
                            ))
                        elif lit:
                            # GsTMDfastTF4L: mode 0x2C, flag=0, olen=9, ilen=7 (32 bytes)
                            prims.append(struct.pack(
                                "<BBBB BBH BBH BBH BBH HHHHHH",
                                9, 7, 0, 0x2C | semi_bit,
                                uvs[0][0], uvs[0][1], cur_cba,
                                uvs[1][0], uvs[1][1], cur_tsb,
                                uvs[2][0], uvs[2][1], 0,
                                uvs[3][0], uvs[3][1], 0,
                                n_idx[0], v_idx[0], v_idx[1], v_idx[2], v_idx[3], 0,
                            ))
                        else:
                            # GsTMDfastTNF4: mode 0x2D, flag=1, olen=9, ilen=7 (32 bytes)
                            r0, g0, b0 = flat_rgb
                            prims.append(struct.pack(
                                "<BBBB BBH BBH BBH BBH BBBB HHHH",
                                9, 7, 1, 0x2D | semi_bit,
                                uvs[0][0], uvs[0][1], cur_cba,
                                uvs[1][0], uvs[1][1], cur_tsb,
                                uvs[2][0], uvs[2][1], 0,
                                uvs[3][0], uvs[3][1], 0,
                                r0, g0, b0, 0,
                                v_idx[0], v_idx[1], v_idx[2], v_idx[3],
                            ))
                            if double_sided_unlit:
                                # PS1 quad vertices are Z-order (0, 1, 2, 3) -> swap (0<->1, 2<->3) reverses winding!
                                prims.append(struct.pack(
                                    "<BBBB BBH BBH BBH BBH BBBB HHHH",
                                    9, 7, 1, 0x2D | semi_bit,
                                    uvs[1][0], uvs[1][1], cur_cba,
                                    uvs[0][0], uvs[0][1], cur_tsb,
                                    uvs[3][0], uvs[3][1], 0,
                                    uvs[2][0], uvs[2][1], 0,
                                    r0, g0, b0, 0,
                                    v_idx[1], v_idx[0], v_idx[3], v_idx[2],
                                ))

    if not verts:
        verts.append((0, 0, 0))
    if not prims:
        prims.append(struct.pack(
            "<BBBB BBH BBH BBH HH HH HH",
            9, 6, 0, 0x34,
            0, 0, cur_cba, 0, 0, cur_tsb, 0, 0, 0,
            0, 0, 0, 0, 0, 0,
        ))
    return verts, norms, prims


def assemble_tmd_binary(objects_list):
    nobj = len(objects_list)
    obj_table_size = nobj * 28
    body = bytearray()
    entries = []
    for verts, norms, prims in objects_list:
        vtop = obj_table_size + len(body)
        for vx, vy, vz in verts:
            body.extend(struct.pack("<hhhh", vx, vy, vz, 0))
        ntop = obj_table_size + len(body)
        for nx, ny, nz in norms:
            body.extend(struct.pack("<hhhh", nx, ny, nz, 0))
        ptop = obj_table_size + len(body)
        for pkt in prims:
            body.extend(pkt)
        entries.append((vtop, len(verts), ntop, len(norms), ptop, len(prims), 0))

    out = bytearray()
    out.extend(struct.pack("<III", 0x41, 0, nobj))
    for e in entries:
        out.extend(struct.pack("<IIIIIII", *e))
    out.extend(body)
    return bytes(out)


# ---------------------------------------------------------------------------
# Build SkullGreymon 25.tim & 25.tmd from DW3 0634.bin
# ---------------------------------------------------------------------------
def build_skullgreymon_tim_and_tmd(dw3_0634):
    vram_page = extract_dw3_vram_page(dw3_0634, 45)
    cluts = collect_dw3_model_cluts(dw3_0634, 46)

    # Pixel rows 0..231 (232 rows x 128 bytes/row)
    use_h = 232
    pix_data = vram_page[: use_h * 128]

    def read_clut_bytes(cx_off, cy_off):
        byte_off = cy_off * 128 + cx_off * 2
        return vram_page[byte_off : byte_off + 32]

    tim_out = bytearray()
    cx0, cy0 = cluts[0]
    tim_out.extend(pack_tim_4bit(384, 0, 64, use_h, pix_data, 384 + cx0, cy0, read_clut_bytes(cx0, cy0)))
    for cx_off, cy_off in cluts[1:]:
        tim_out.extend(pack_tim_4bit(447, 232, 1, 1, b"\x00\x00", 384 + cx_off, cy_off, read_clut_bytes(cx_off, cy_off)))
    tim_out.extend(b"\x00\x00\x00\x00")

    out_tim = os.path.join(MOD_DIR, "chara", "25.tim")
    os.makedirs(os.path.dirname(out_tim), exist_ok=True)
    with open(out_tim, "wb") as f:
        f.write(tim_out)
    print(f"[TIM] Wrote {out_tim} ({len(tim_out)} bytes, {len(cluts)} DW3 CLUTs)")

    # Build 22-object TMD matching DW3 Bones 1..22 -> DRA Nodes/Objects 0..21
    moff = struct.unpack_from("<I", dw3_0634, 46 * 4)[0]
    tex_e, bcnt_m1 = struct.unpack_from("<ii", dw3_0634, moff)
    assert bcnt_m1 == 22

    tmd_objs = []
    parents = []
    key_entries = []
    for bi in range(1, bcnt_m1 + 1):
        parent, mesh_e, key_e = struct.unpack_from("<iii", dw3_0634, moff + 8 + (bi - 1) * 12)
        parents.append(parent - 1)  # DW3 parent 0 -> DRA root -1
        key_entries.append(key_e)
        tmd_objs.append(convert_dw3_mesh_to_tmd_object(dw3_0634, mesh_e, SKULL_SCALE, 384))

    tmd_bytes = assemble_tmd_binary(tmd_objs)
    out_tmd = os.path.join(MOD_DIR, "chara", "25.tmd")
    with open(out_tmd, "wb") as f:
        f.write(tmd_bytes)
    tot_v = sum(len(o[0]) for o in tmd_objs)
    tot_p = sum(len(o[2]) for o in tmd_objs)
    print(f"[TMD] Wrote {out_tmd} ({len(tmd_bytes)} bytes, {len(tmd_objs)} bones, {tot_v} verts, {tot_p} polys)")
    return parents, key_entries


# ---------------------------------------------------------------------------
# DW3 Animation Evaluator & DRA .mop / .loop Builder
# ---------------------------------------------------------------------------
def euler_zyx_to_quat_float(rx_gte, ry_gte, rz_gte):
    """
    Exact quaternion for DW3 RotMatrixZYX_gte(rx, ry, rz) = Rz(rz) * Ry(ry) * Rx(rx),
    matching DRA's matrixInitFromQuaternion convention!
    """
    hx = (rx_gte * math.pi) / 4096.0
    hy = (ry_gte * math.pi) / 4096.0
    hz = (rz_gte * math.pi) / 4096.0
    cx, sx = math.cos(hx), math.sin(hx)
    cy, sy = math.cos(hy), math.sin(hy)
    cz, sz = math.cos(hz), math.sin(hz)

    # q = qz * qy * qx
    # qz = (0, 0, sz, cz), qy = (0, sy, 0, cy), qx = (sx, 0, 0, cx)
    qw = cz * cy * cx + sz * sy * sx
    qx = cz * cy * sx - sz * sy * cx
    qy = cz * sy * cx + sz * cy * sx
    qz = sz * cy * cx - cz * sy * sx
    n = math.sqrt(qx * qx + qy * qy + qz * qz + qw * qw)
    if n > 1e-9:
        qx /= n; qy /= n; qz /= n; qw /= n
    return (qx, qy, qz, qw)


def quat_mul_f(a, b):
    ax, ay, az, aw = a
    bx, by, bz, bw = b
    qx = aw * bx + ax * bw + ay * bz - az * by
    qy = aw * by - ax * bz + ay * bw + az * bx
    qz = aw * bz + ax * by - ay * bx + az * bw
    qw = aw * bw - ax * bx - ay * by - az * bz
    n = math.sqrt(qx * qx + qy * qy + qz * qz + qw * qw)
    if n > 1e-9:
        qx /= n; qy /= n; qz /= n; qw /= n
    return (qx, qy, qz, qw)


def quat_slerp_f(a, b, t):
    ax, ay, az, aw = a
    bx, by, bz, bw = b
    dot = ax * bx + ay * by + az * bz + aw * bw
    if dot < 0.0:
        dot = -dot
        bx, by, bz, bw = -bx, -by, -bz, -bw
    if dot > 0.9995:
        qx = ax + (bx - ax) * t
        qy = ay + (by - ay) * t
        qz = az + (bz - az) * t
        qw = aw + (bw - aw) * t
    else:
        theta = math.acos(max(-1.0, min(1.0, dot)))
        st = math.sin(theta)
        sa = math.sin((1.0 - t) * theta) / st
        sb = math.sin(t * theta) / st
        qx = ax * sa + bx * sb
        qy = ay * sa + by * sb
        qz = az * sa + bz * sb
        qw = aw * sa + bw * sb
    n = math.sqrt(qx * qx + qy * qy + qz * qz + qw * qw)
    return (qx / n, qy / n, qz / n, qw / n)


def quantize_quat(qf, ref_qf=None):
    qx, qy, qz, qw = qf
    if ref_qf is not None:
        if (qx * ref_qf[0] + qy * ref_qf[1] + qz * ref_qf[2] + qw * ref_qf[3]) < 0.0:
            qx, qy, qz, qw = -qx, -qy, -qz, -qw
    elif qw < 0.0:
        qx, qy, qz, qw = -qx, -qy, -qz, -qw
    ix = max(-4096, min(4096, int(round(qx * 4096.0))))
    iy = max(-4096, min(4096, int(round(qy * 4096.0))))
    iz = max(-4096, min(4096, int(round(qz * 4096.0))))
    iw = max(-4096, min(4096, int(round(qw * 4096.0))))
    return (ix, iy, iz, iw), (qx, qy, qz, qw)


class DW3BoneSampler:
    def __init__(self, dw3_0634, key_entries):
        self.channels = []  # per node (0..21): (pos_keys, rot_keys, scl_keys)
        for key_e in key_entries:
            karch = struct.unpack_from("<I", dw3_0634, key_e * 4)[0]
            node_ch = []
            for ch in range(3):
                koff = get_archive_entry(dw3_0634, karch, ch)
                keys = []
                k = 0
                while True:
                    vx, vy, vz, pad = struct.unpack_from("<hhhh", dw3_0634, koff + k * 8)
                    keys.append((pad, vx, vy, vz))
                    if pad >= 30000:
                        break
                    k += 1
                node_ch.append(keys)
            self.channels.append(node_ch)

    @staticmethod
    def _eval_channel(keys, frame):
        if frame <= keys[0][0]:
            return (float(keys[0][1]), float(keys[0][2]), float(keys[0][3]))
        for i in range(len(keys)):
            pad, vx, vy, vz = keys[i]
            if pad == frame:
                return (float(vx), float(vy), float(vz))
            if pad > frame:
                ppad, px, py, pz = keys[i - 1]
                t = (frame - ppad) / float(pad - ppad)
                return (px + (vx - px) * t, py + (vy - py) * t, pz + (vz - pz) * t)
        last = keys[-1]
        return (float(last[1]), float(last[2]), float(last[3]))

    def sample_frame(self, dw3_frame, show_missile=True):
        """
        Returns list of 22 tuples: (quat_f, scale_i3, trans_i3) for DRA nodes 0..21.
        """
        poses = []
        for ni in range(len(self.channels)):
            p_keys, r_keys, s_keys = self.channels[ni]
            px, py, pz = self._eval_channel(p_keys, dw3_frame)
            rx, ry, rz = self._eval_channel(r_keys, dw3_frame)
            sx, sy, sz = self._eval_channel(s_keys, dw3_frame)

            if ni == 21:
                # Dorsal missile visibility control
                if show_missile is True:
                    sx = sy = sz = 4096.0
                elif show_missile is False:
                    sx = sy = sz = 0.0
                elif isinstance(show_missile, float):
                    sx = sy = sz = 4096.0 * show_missile

            qf = euler_zyx_to_quat_float(rx, ry, rz)
            si = (int(round(sx)), int(round(sy)), int(round(sz)))
            ti = (
                int(round(px * SKULL_SCALE)),
                int(round(py * SKULL_SCALE)),
                int(round(pz * SKULL_SCALE)),
            )
            poses.append((qf, si, ti))
        return poses


def blend_poses(pose_a, pose_b, t):
    out = []
    for (qa, sa, ta), (qb, sb, tb) in zip(pose_a, pose_b):
        q = quat_slerp_f(qa, qb, t)
        s = tuple(int(round(sa[k] + (sb[k] - sa[k]) * t)) for k in range(3))
        tr = tuple(int(round(ta[k] + (tb[k] - ta[k]) * t)) for k in range(3))
        out.append((q, s, tr))
    return out


def sample_dw3_segment(sampler, f_start, f_end, out_frames, blend_in_pose=None, blend_in_n=0,
                       blend_out_pose=None, blend_out_n=0, show_missile=True):
    frames = []
    core_n = out_frames - blend_in_n - blend_out_n
    assert core_n >= 1

    first_core = sampler.sample_frame(f_start, show_missile=show_missile)
    last_core = sampler.sample_frame(f_end, show_missile=show_missile)

    if blend_in_n > 0 and blend_in_pose is not None:
        for i in range(blend_in_n):
            t = (i + 1) / float(blend_in_n + 1)
            frames.append(blend_poses(blend_in_pose, first_core, t))

    for i in range(core_n):
        t = (i / float(core_n - 1)) if core_n > 1 else 0.0
        f = f_start + (f_end - f_start) * t
        frames.append(sampler.sample_frame(f, show_missile=show_missile))

    if blend_out_n > 0 and blend_out_pose is not None:
        for i in range(blend_out_n):
            t = (i + 1) / float(blend_out_n + 1)
            frames.append(blend_poses(last_core, blend_out_pose, t))

    return frames


def apply_node_rot_offset(pose, node_rot_offsets_gte, root_dy=0, root_dz=0):
    """Layer extra local Euler ZYX offsets (in PS1 4096=360 units) and root bob onto a sampled DW3 pose."""
    out = []
    for ni, (qf, si, ti) in enumerate(pose):
        if ni in node_rot_offsets_gte:
            drx, dry, drz = node_rot_offsets_gte[ni]
            dq = euler_zyx_to_quat_float(drx, dry, drz)
            qf = quat_mul_f(qf, dq)
        if ni in (0, 11) and (root_dy != 0 or root_dz != 0):
            ti = (ti[0], ti[1] + root_dy, ti[2] + root_dz)
        out.append((qf, si, ti))
    return out


def build_walk_clip(sampler, n_frames=24):
    """Synthesize a menacing skeletal predator walk cycle on top of DW3 Idle base pose."""
    frames = []
    for i in range(n_frames):
        phase = (2.0 * math.pi * i) / n_frames
        # Sample gentle breathing from DW3 idle (frames 10..99)
        base_f = 10.0 + (89.0 * i) / n_frames
        base = sampler.sample_frame(base_f, show_missile=True)

        s = math.sin(phase)
        c = math.cos(phase)
        bob_y = int(round(-6.0 * abs(math.cos(phase))))

        # Hind legs: Right (12 thigh, 13 shin, 14 foot), Left (18 thigh, 19 shin, 20 foot)
        r_hip = 220.0 * s
        r_knee = 160.0 * max(0.0, -c)
        l_hip = -220.0 * s
        l_knee = 160.0 * max(0.0, c)

        # Giant Forearms counter-swing: Left (3, 4, 5), Right (7, 8, 9)
        l_arm = 180.0 * s
        r_arm = -180.0 * s

        # Spine hunch forward + predatory skull/tail sway
        offs = {
            11: (70.0, 35.0 * s, 0.0),     # Ribcage slight forward lean + yaw
            0:  (80.0, -35.0 * s, 0.0),    # Neck counter-yaw
            1:  (-40.0, 25.0 * c, 0.0),    # Skull gaze
            2:  (55.0 * (0.5 + 0.5 * s), 0.0, 0.0),  # Jaw breathing snarl
            12: (r_hip, 0.0, 0.0),
            13: (-r_knee, 0.0, 0.0),
            14: (r_knee * 0.5, 0.0, 0.0),
            18: (l_hip, 0.0, 0.0),
            19: (-l_knee, 0.0, 0.0),
            20: (l_knee * 0.5, 0.0, 0.0),
            3:  (l_arm, 0.0, 0.0),
            4:  (-abs(l_arm) * 0.35, 0.0, 0.0),
            7:  (r_arm, 0.0, 0.0),
            8:  (-abs(r_arm) * 0.35, 0.0, 0.0),
            16: (0.0, -110.0 * s, 0.0),    # Tail base swish
            17: (0.0, -140.0 * c, 0.0),    # Tail tip whip
        }
        frames.append(apply_node_rot_offset(base, offs, root_dy=bob_y))
    return frames


def build_dash_clip(sampler, n_frames=16):
    """Aggressive lowered-skull charging dash cycle."""
    frames = []
    base = sampler.sample_frame(720.0, show_missile=True)  # Lunging posture from DW3 Attack
    for i in range(n_frames):
        phase = (2.0 * math.pi * i) / n_frames
        s = math.sin(phase)
        c = math.cos(phase)
        bob_y = int(round(8.0 - 10.0 * abs(s)))
        offs = {
            11: (180.0, 0.0, 0.0),         # Deep forward charge lean
            0:  (140.0, 0.0, 0.0),
            1:  (-120.0, 0.0, 0.0),        # Skull leveled forward horn-first
            2:  (130.0, 0.0, 0.0),         # Jaws wide open
            12: (340.0 * s, 0.0, 0.0),
            13: (-240.0 * max(0.0, -c), 0.0, 0.0),
            18: (-340.0 * s, 0.0, 0.0),
            19: (-240.0 * max(0.0, c), 0.0, 0.0),
            3:  (-260.0 + 120.0 * s, 0.0, 80.0),  # Claws swept back aggressively
            7:  (-260.0 - 120.0 * s, 0.0, -80.0),
            16: (-120.0, 90.0 * s, 0.0),
            17: (-80.0, 120.0 * c, 0.0),
        }
        frames.append(apply_node_rot_offset(base, offs, root_dy=bob_y))
    return frames


def build_jump_and_fall_clips(sampler):
    idle = sampler.sample_frame(10.0, show_missile=True)
    leap = sampler.sample_frame(1225.0, show_missile=True)  # Reared-up roar pose
    jump_frames = []
    for i in range(12):
        t = i / 11.0
        p = blend_poses(idle, leap, min(1.0, t * 1.3))
        offs = {
            12: (-220.0 * t, 0.0, 0.0),
            13: (260.0 * t, 0.0, 0.0),
            18: (-220.0 * t, 0.0, 0.0),
            19: (260.0 * t, 0.0, 0.0),
            3:  (-180.0 * t, 0.0, 80.0 * t),
            7:  (-180.0 * t, 0.0, -80.0 * t),
        }
        jump_frames.append(apply_node_rot_offset(p, offs))

    fall_frames = []
    for i in range(12):
        ph = (2.0 * math.pi * i) / 12.0
        offs = {
            11: (90.0, 0.0, 0.0),
            12: (140.0 + 35.0 * math.sin(ph), 0.0, 0.0),
            13: (180.0, 0.0, 0.0),
            18: (140.0 - 35.0 * math.sin(ph), 0.0, 0.0),
            19: (180.0, 0.0, 0.0),
            3:  (-240.0 + 40.0 * math.sin(ph), 0.0, 110.0),
            7:  (-240.0 + 40.0 * math.cos(ph), 0.0, -110.0),
            16: (110.0, 70.0 * math.sin(ph), 0.0),
        }
        fall_frames.append(apply_node_rot_offset(idle, offs))
    return jump_frames, fall_frames


def build_dark_shot_clip(sampler, total_frames=48, launch_frame=22):
    """
    Adapts DW3 Motion 51 (Skill 76: Dark Shot / Ground Zero, DW3 frames 1200..1334):
      - 0 .. launch_frame-9   : Spine charge & roar (DW3 1200..1269)
      - launch_frame-8 .. launch_frame-1 : Hunch & aim dorsal spinal silo (DW3 1280..1309)
      - launch_frame          : MISSILE FIRES! Node 21 scales to 0 (DW3 1310)!
      - launch_frame+1 .. total_frames-7 : Spinal recoil with empty silo (DW3 1311..1334)
      - total_frames-6 .. total_frames-1 : Dorsal missile reloads smoothly & returns to stance
    """
    idle = sampler.sample_frame(10.0, show_missile=True)
    frames = []
    charge_end = max(6, launch_frame - 9)

    for f in range(total_frames):
        if f <= charge_end:
            dw3_f = 1200.0 + (69.0 * f) / float(charge_end)
            frames.append(sampler.sample_frame(dw3_f, show_missile=True))
        elif f < launch_frame:
            t = (f - charge_end) / float(launch_frame - charge_end)
            dw3_f = 1280.0 + 29.0 * t
            frames.append(sampler.sample_frame(dw3_f, show_missile=True))
        elif f < total_frames - 6:
            t = (f - launch_frame) / float(max(1, (total_frames - 7) - launch_frame))
            dw3_f = 1310.0 + 24.0 * t
            frames.append(sampler.sample_frame(dw3_f, show_missile=False))
        else:
            # Reload new organic shark-missile in dorsal silo while blending back to idle
            t = (f - (total_frames - 6) + 1) / 7.0
            recoil_end = sampler.sample_frame(1334.0, show_missile=t)
            idle_grow = sampler.sample_frame(10.0, show_missile=t)
            frames.append(blend_poses(recoil_end, idle_grow, t))
    return frames


def build_skullgreymon_mop_and_loop(dw3_0634, parents, key_entries):
    sampler = DW3BoneSampler(dw3_0634, key_entries)
    idle0 = sampler.sample_frame(10.0, show_missile=True)
    jump_clip, fall_clip = build_jump_and_fall_clips(sampler)

    # All 33 FIGHTER_CLIP_* entries: (frames_list, loopFrame, plays)
    # Note: in DRA .loop, plays == 0 means infinite loop; plays == 1 means one-shot!
    clips_spec = [
        # 0x00 STAND: DW3 Motion 1 (10..99 -> 60 smooth frames)
        (sample_dw3_segment(sampler, 10, 99, 60), 0, 0),
        # 0x01 WALK: Synthesized quadruped/hunched skeletal prowl (24 frames)
        (build_walk_clip(sampler, 24), 0, 0),
        # 0x02 DASH: Aggressive horned charge (16 frames)
        (build_dash_clip(sampler, 16), 0, 1),
        # 0x03 JUMP (12 frames, hold frame 11)
        (jump_clip, 11, 0),
        # 0x04 FALL (12 frames, loop)
        (fall_clip, 0, 0),
        # 0x05 ATTACK1: DW3 Strike 1 (Motion 15/33: 710..775 -> 18 frames)
        (sample_dw3_segment(sampler, 710, 775, 18, blend_out_pose=idle0, blend_out_n=3), 0, 1),
        # 0x06 ATTACK2: DW3 Strike 2 (Motion 27/33: 785..850 -> 20 frames)
        (sample_dw3_segment(sampler, 785, 850, 20, blend_out_pose=idle0, blend_out_n=3), 0, 1),
        # 0x07 ATTACK3: DW3 Strike 3 Finisher (Motion 33: 860..935 -> 24 frames)
        (sample_dw3_segment(sampler, 860, 935, 24, blend_out_pose=idle0, blend_out_n=4), 0, 1),
        # 0x08 DASH_ATTACK: Lunging DW3 Strike 3 slam (18 frames)
        (sample_dw3_segment(sampler, 865, 935, 18, blend_out_pose=idle0, blend_out_n=3), 0, 1),
        # 0x09 AIR_ATTACK: Aerial claw slash (712..770 -> 16 frames)
        (sample_dw3_segment(sampler, 712, 770, 16), 0, 1),
        # 0x0A AIR_UP_ATTACK: Upward skull/horn gore (1095..1144 -> 16 frames)
        (sample_dw3_segment(sampler, 1095, 1144, 16), 0, 1),
        # 0x0B THROW: Jaws crush & slam (860..935 -> 56 frames)
        (sample_dw3_segment(sampler, 860, 935, 56, blend_in_pose=idle0, blend_in_n=4, blend_out_pose=idle0, blend_out_n=6), 0, 1),
        # 0x0C GUARD: DW3 Motion 3 defensive brace (245..255 -> 10 frames, hold frame 9)
        (sample_dw3_segment(sampler, 245, 255, 10, blend_in_pose=idle0, blend_in_n=2), 9, 0),
        # 0x0D FLINCH: DW3 Motion 4 hit recoil (275..310 -> 14 frames)
        (sample_dw3_segment(sampler, 275, 310, 14), 0, 1),
        # 0x0E AIR_FLINCH: DW3 Motion 5 air hitstun (330..349 -> 10 frames, loop)
        (sample_dw3_segment(sampler, 330, 349, 10), 0, 0),
        # 0x0F DIZZY: DW3 Motion 2 staggered sway (110..229 -> 40 frames, plays 5)
        (sample_dw3_segment(sampler, 110, 229, 40), 0, 5),
        # 0x10 KNOCKED_DOWN: DW3 Motion 6 slam down (360..400 -> 18 frames)
        (sample_dw3_segment(sampler, 360, 400, 18), 0, 1),
        # 0x11 DOWN: DW3 Motion 11 collapsed / KO on floor (410..510 -> 36 frames)
        (sample_dw3_segment(sampler, 410, 510, 36), 0, 1),
        # 0x12 GET_UP: DW3 Motion 12 rising back up (525..595 -> 20 frames)
        (sample_dw3_segment(sampler, 525, 595, 20, blend_out_pose=idle0, blend_out_n=3), 0, 1),
        # 0x13 CROUCH: DW3 Motion 2 low crouch loop (110..229 -> 32 frames)
        (sample_dw3_segment(sampler, 110, 229, 32), 0, 0),
        # 0x14 CROUCH_ATTACK: Low sweeping claw/tail tear (785..848 -> 16 frames)
        (sample_dw3_segment(sampler, 785, 848, 16, blend_out_pose=idle0, blend_out_n=3), 0, 1),
        # 0x15 CROUCH_GUARD: Low defensive brace (245..255 -> 8 frames, hold frame 7)
        (sample_dw3_segment(sampler, 245, 255, 8), 7, 0),
        # 0x16 SPECIAL1 (Circle): DARK SHOT / GROUND ZERO MISSILE! (DW3 Motion 51, 46 frames, fires at frame 20)
        (build_dark_shot_clip(sampler, total_frames=46, launch_frame=20), 0, 1),
        # 0x17 AIR_SPECIAL1 (Air Circle): AIR DARK SHOT MISSILE! (38 frames, fires at frame 14)
        (build_dark_shot_clip(sampler, total_frames=38, launch_frame=14), 0, 1),
        # 0x18 SPECIAL2 (Triangle): DARK MATTER / OBLIVION BREATH! (DW3 Motion 39: 960..1069 -> 40 frames)
        (sample_dw3_segment(sampler, 960, 1069, 40, blend_out_pose=idle0, blend_out_n=5), 0, 1),
        # 0x19 AIR_SPECIAL2 (Air Triangle): AIR DARK MATTER BREATH! (960..1069 -> 34 frames)
        (sample_dw3_segment(sampler, 960, 1069, 34, blend_out_pose=idle0, blend_out_n=4), 0, 1),
        # 0x1A SPECIAL3 (R1 Ultimate): GIGA DARK SHOT BARRAGE! (DW3 Motion 51 full 72 frames, salvo at 24/34/44)
        (build_dark_shot_clip(sampler, total_frames=72, launch_frame=24), 0, 1),
        # 0x1B AIR_SPECIAL3 (Air R1 Ultimate): AIR GIGA DARK SHOT BARRAGE! (64 frames, salvo at 20/30/40)
        (build_dark_shot_clip(sampler, total_frames=64, launch_frame=20), 0, 1),
        # 0x1C WIN_POSE: DW3 Motion 14 Victory Roar (615..684 -> 56 frames)
        (sample_dw3_segment(sampler, 615, 684, 56, blend_in_pose=idle0, blend_in_n=4), 0, 1),
        # 0x1D END_POSE: DW3 Motion 2 Defeat / Exhausted (110..229 -> 60 frames)
        (sample_dw3_segment(sampler, 110, 229, 60), 0, 1),
        # 0x1E INTRO: DW3 Motion 13 Battle Entrance Roar (1200..1269 -> 76 frames, hold 75)
        (sample_dw3_segment(sampler, 1200, 1269, 76, blend_out_pose=idle0, blend_out_n=10), 75, 15),
        # 0x1F UP_ATTACK: DW3 Motion 45 Roaring Uppercut (1095..1144 -> 20 frames)
        (sample_dw3_segment(sampler, 1095, 1144, 20, blend_out_pose=idle0, blend_out_n=3), 0, 1),
        # 0x20 CLIP_32 (Held pose, 1 frame)
        ([sampler.sample_frame(290.0, show_missile=True)], 0, 0),
    ]

    assert len(clips_spec) == 33
    node_count = len(parents)  # 22

    # DW3 models face -Z; DRA expects +X forward after Fighter yaw. Turn every root node 180 deg around Y.
    FLIP_Q = (0.0, 1.0, 0.0, 0.0)
    flipped = []
    for frames_list, loop_frame, plays in clips_spec:
        nf = []
        for fp in frames_list:
            np_ = []
            for ni, (qf, si, ti) in enumerate(fp):
                if parents[ni] < 0:
                    qf = quat_mul_f(FLIP_Q, qf)
                    ti = (-ti[0], ti[1], -ti[2])
                np_.append((qf, si, ti))
            nf.append(np_)
        flipped.append((nf, loop_frame, plays))
    clips_spec = flipped

    # Reference quaternion per node from Stand frame 0 so every clip stays in the same hemisphere!
    ref_quats = [clips_spec[0][0][0][ni][0] for ni in range(node_count)]

    rot_map = {}
    rot_list = []
    scl_map = {}
    scl_list = []
    trn_map = {}
    trn_list = []

    def add_unique(mp, lst, item):
        if item in mp:
            return mp[item]
        idx = len(lst)
        lst.append(item)
        mp[item] = idx
        return idx

    clip_key_arrays = []
    for frames_list, _, _ in clips_spec:
        prev_q = list(ref_quats)
        ckeys = []
        for frame_pose in frames_list:
            frame_indices = []
            for ni in range(node_count):
                qf, si, ti = frame_pose[ni]
                qi, aligned_qf = quantize_quat(qf, prev_q[ni])
                prev_q[ni] = aligned_qf
                ri = add_unique(rot_map, rot_list, qi)
                sci = add_unique(scl_map, scl_list, si)
                tri = add_unique(trn_map, trn_list, ti)
                frame_indices.append((ri, sci, tri))
            ckeys.append(frame_indices)
        clip_key_arrays.append(ckeys)

    def bits_needed(n):
        b = 1
        while (1 << b) < max(2, n):
            b += 1
        return b

    r_bits = bits_needed(len(rot_list))
    s_bits = bits_needed(len(scl_list))
    t_bits = bits_needed(len(trn_list))
    assert r_bits + s_bits + t_bits <= 32, f"Key bit overflow: {r_bits}+{s_bits}+{t_bits} > 32 (R={len(rot_list)}, S={len(scl_list)}, T={len(trn_list)})"

    r_mask = (1 << r_bits) - 1
    s_shift = r_bits
    s_mask = (1 << s_bits) - 1
    t_shift = s_bits  # animator.c shifts `key >>= scaleShift` THEN `key >>= translationShift`!
    t_mask = (1 << t_bits) - 1

    # Layout AnimData (.mop) binary:
    # 0x00..0x30: AnimData header (48 bytes)
    out = bytearray(0x30)
    parents_off = len(out)
    for p in parents:
        out.extend(struct.pack("<h", p))
    objects_off = len(out)
    for oid in range(node_count):
        out.extend(struct.pack("<h", oid))
    while len(out) % 4 != 0:
        out.append(0)

    clips_off = len(out)
    out.extend(b"\x00" * (len(clips_spec) * 8))

    clip_headers = []
    for ckeys in clip_key_arrays:
        k_off = len(out)
        for frame_indices in ckeys:
            for ri, sci, tri in frame_indices:
                packed_key = (ri & r_mask) | ((sci & s_mask) << s_shift) | ((tri & t_mask) << (s_shift + t_shift))
                out.extend(struct.pack("<I", packed_key))
        clip_headers.append((len(ckeys), k_off))

    for ci, (fcnt, k_off) in enumerate(clip_headers):
        struct.pack_into("<II", out, clips_off + ci * 8, fcnt, k_off)

    rot_off = len(out)
    for qx, qy, qz, qw in rot_list:
        out.extend(struct.pack("<hhhh", qx, qy, qz, qw))

    scl_off = len(out)
    for sx, sy, sz in scl_list:
        out.extend(struct.pack("<hhh", sx, sy, sz))
    while len(out) % 4 != 0:
        out.append(0)

    trn_off = len(out)
    for tx, ty, tz in trn_list:
        out.extend(struct.pack("<hhh", tx, ty, tz))
    while len(out) % 4 != 0:
        out.append(0)

    struct.pack_into(
        "<iiIIIIIIIHHHHHH",
        out,
        0,
        0,                  # flags (relocated at runtime)
        node_count,         # nodeCount = 22
        parents_off,
        objects_off,
        len(clips_spec),    # clipCount = 33
        clips_off,
        rot_off,
        scl_off,
        trn_off,
        0,                  # unk24
        r_mask,
        s_shift,
        s_mask,
        t_shift,
        t_mask,
    )

    out_mop = os.path.join(MOD_DIR, "chara", "25.mop")
    with open(out_mop, "wb") as f:
        f.write(out)

    loop_bytes = bytearray()
    for _, lf, pl in clips_spec:
        loop_bytes.extend(struct.pack("<HH", lf, pl))
    out_loop = os.path.join(MOD_DIR, "chara", "25.loop")
    with open(out_loop, "wb") as f:
        f.write(loop_bytes)

    print(
        f"[MOP] Wrote {out_mop} ({len(out)} bytes, {len(clips_spec)} clips, "
        f"R={len(rot_list)}[{r_bits}b] S={len(scl_list)}[{s_bits}b] T={len(trn_list)}[{t_bits}b])"
    )
    print(f"[LOOP] Wrote {out_loop} ({len(loop_bytes)} bytes)")


# ---------------------------------------------------------------------------
# Build Dark Shot 3D Missile TMD + Append Missile Textures to mon_efc24.tim
# ---------------------------------------------------------------------------
def build_dark_shot_missile_assets(dw3_2048):
    vram_page = extract_dw3_vram_page(dw3_2048, 9)
    m_cluts = collect_dw3_model_cluts(dw3_2048, 10)

    # Read base explosion/spark effect TIMs from assets/us/effect/mon_efc23.tim
    # Note: mon_efc23.tim uses X=448..511, Y=128..239 for pixels and X=448..463, Y=247..255 for CLUTs.
    # So X=448..511, Y=0..63 (pixels) and X=464..495, Y=248..255 (CLUTs) are 100% free in TPage 7!
    base_efc = open(os.path.join(ASSETS_US, "effect", "mon_efc23.tim"), "rb").read()
    # Strip trailing zero padding after last valid TIM in mon_efc23.tim so ReadTIM chains cleanly!
    p = 0
    while p + 8 <= len(base_efc):
        mg, fl = struct.unpack_from("<II", base_efc, p)
        if mg != 0x10:
            break
        q = p + 8
        if fl & 8:
            csz = struct.unpack_from("<I", base_efc, q)[0]
            q += csz
        isz = struct.unpack_from("<I", base_efc, q)[0]
        p = q + isz

    efc_out = bytearray(base_efc[:p])

    clut_remap = {}
    pix_64 = vram_page[: 64 * 128]  # top 64 rows x 64 halfwords
    for idx, (cx_off, cy_off) in enumerate(m_cluts):
        # Place CLUTs at X = 464 (or 480), Y = 248 + idx (all inside Y < 256!)
        dst_cx = 464 + (idx // 8) * 16
        dst_cy = 248 + (idx % 8)
        clut_remap[(cx_off, cy_off)] = (dst_cx, dst_cy)
        c_bytes = vram_page[cy_off * 128 + cx_off * 2 : cy_off * 128 + cx_off * 2 + 32]
        if idx == 0:
            efc_out.extend(pack_tim_4bit(448, 0, 64, 64, pix_64, dst_cx, dst_cy, c_bytes))
        else:
            efc_out.extend(pack_tim_4bit(511, 63, 1, 1, b"\x00\x00", dst_cx, dst_cy, c_bytes))

    efc_out.extend(b"\x00\x00\x00\x00")
    out_efc = os.path.join(MOD_DIR, "effect", "mon_efc24.tim")
    os.makedirs(os.path.dirname(out_efc), exist_ok=True)
    with open(out_efc, "wb") as f:
        f.write(efc_out)
    print(f"[EFC TIM] Wrote {out_efc} ({len(efc_out)} bytes, missile atlas at VRAM 448,0 + {len(m_cluts)} CLUTs)")

    # Convert EffectModel 107's 3D meshes, one TMD object per bone in DW3's
    # bone order (ring, flash, body, plume), at the same scale so the
    # animation's positions and scales apply as they are.
    import missile_anim
    m_bones = missile_anim.read_bones(dw3_2048)
    objs = [convert_dw3_mesh_to_tmd_object(dw3_2048, mesh_e, MISSILE_SCALE, 448, clut_remap=clut_remap,
                                           double_sided_unlit=(mesh_e != 7))
            for _, mesh_e, _ in m_bones]
    obj_body, obj_plume, obj_ring = objs[2], objs[3], objs[0]
    write_missile_anim_header(dw3_2048, m_bones)
    missile_tmd = assemble_tmd_binary(objs)

    hdr_path = os.path.join(ROOT, "src", "skullgreymon_missile_data.h")
    hex_lines = []
    for i in range(0, len(missile_tmd), 16):
        chunk = missile_tmd[i : i + 16]
        hex_lines.append("    " + ", ".join(f"0x{b:02X}" for b in chunk) + ",")

    hdr_text = (
        "/* Auto-generated from Digimon World 3 (2048.bin, EffectModel 107: SkullGreymon Dark Shot 3D Missile).\n"
        " * One object per bone (skullgreymon_missile_anim.h): 0 ring, 1 flash, 2 body, 3 plume (child of body) */\n"
        "#ifndef DTBE_PC_SKULLGREYMON_MISSILE_DATA_H\n"
        "#define DTBE_PC_SKULLGREYMON_MISSILE_DATA_H\n\n"
        f"#define SKULLGREYMON_MISSILE_TMD_SIZE {len(missile_tmd)}\n\n"
        "static const unsigned char SKULLGREYMON_MISSILE_TMD_RAW[SKULLGREYMON_MISSILE_TMD_SIZE] = {\n"
        + "\n".join(hex_lines)
        + "\n};\n\n#endif\n"
    )
    with open(hdr_path, "w", encoding="utf-8", newline="\n") as f:
        f.write(hdr_text)
    print(
        f"[MISSILE TMD] Wrote {hdr_path} ({len(missile_tmd)} bytes: "
        f"body={len(obj_body[2])}p, plume={len(obj_plume[2])}p, ring={len(obj_ring[2])}p)"
    )


def write_missile_anim_header(dw3_2048, m_bones):
    """The missile's motion, posed per frame like FIGHTSTG_poseBone (missile_anim.py)."""
    import missile_anim
    keys = {kf: missile_anim.read_keys(dw3_2048, kf) for _, _, kf in m_bones}
    frames = missile_anim.read_motion(dw3_2048)
    rows = []
    for f in frames:
        poses = missile_anim.bone_worlds(dw3_2048, f, m_bones, keys)
        cells = []
        for b in poses:
            pos = tuple(int(round(v * MISSILE_SCALE)) for v in b["pos"])
            cells.append("{ { %d, %d, %d }, { %d, %d, %d }, { %d, %d, %d } }" % (pos + tuple(b["rot"]) + tuple(b["scale"])))
        rows.append("    { " + ", ".join(cells) + " }, /* frame %d */" % f)
    parents = ", ".join(str(p - 1) for p, _, _ in m_bones)
    text = (
        "/* Auto-generated by tools/convert_skullgreymon.py from Digimon World 3 (2048.bin, EffectModel 107).\n"
        " * Dark Shot missile motion: per frame and bone, position (scaled like the TMD), rotation\n"
        " * (RotMatrixZYX, 4096 = full turn) and scale (4096 = 1). Bones = TMD objects. */\n"
        "#ifndef DTBE_PC_SKULLGREYMON_MISSILE_ANIM_H\n"
        "#define DTBE_PC_SKULLGREYMON_MISSILE_ANIM_H\n\n"
        f"#define SKULLGREYMON_MISSILE_BONES {len(m_bones)}\n"
        f"#define SKULLGREYMON_MISSILE_FRAMES {len(frames)}\n\n"
        "typedef struct { short pos[3], rot[3], scale[3]; } SkullMissileKey;\n\n"
        f"/* parent bone, -1 = root */\nstatic const signed char SKULLGREYMON_MISSILE_PARENTS[SKULLGREYMON_MISSILE_BONES] = {{ {parents} }};\n\n"
        "static const SkullMissileKey SKULLGREYMON_MISSILE_ANIM[SKULLGREYMON_MISSILE_FRAMES][SKULLGREYMON_MISSILE_BONES] = {\n"
        + "\n".join(rows) + "\n};\n\n#endif\n"
    )
    path = os.path.join(ROOT, "src", "skullgreymon_missile_anim.h")
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write(text)
    print(f"[MISSILE ANIM] Wrote {path} ({len(frames)} frames x {len(m_bones)} bones)")


def copy_ui_fallbacks():
    for ext in ("tim", "tmd", "mop", "loop"):
        oldp = os.path.join(MOD_DIR, "chara", f"24.{ext}")
        if os.path.exists(oldp):
            os.remove(oldp)
    for src_rel, dst_rel in [
        ("system/load23.tim", "system/load24.tim"),
        ("title/map/l23.tim", "title/map/l24.tim"),
        ("title/map/r23.tim", "title/map/r24.tim"),
    ]:
        src = os.path.join(ASSETS_US, src_rel)
        dst = os.path.join(MOD_DIR, dst_rel)
        os.makedirs(os.path.dirname(dst), exist_ok=True)
        if os.path.exists(dst):
            continue  # keep custom portraits
        shutil.copy2(src, dst)


def main():
    p0634 = os.path.join(DW3_FILES, "0634.bin")
    p2048 = os.path.join(DW3_FILES, "2048.bin")
    assert os.path.exists(p0634), f"Missing {p0634}"
    assert os.path.exists(p2048), f"Missing {p2048}"

    dw3_0634 = open(p0634, "rb").read()
    dw3_2048 = open(p2048, "rb").read()

    parents, key_entries = build_skullgreymon_tim_and_tmd(dw3_0634)
    build_skullgreymon_mop_and_loop(dw3_0634, parents, key_entries)
    build_dark_shot_missile_assets(dw3_2048)
    copy_ui_fallbacks()
    print("[OK] DW3 SkullGreymon model, 33 animations, and 3D Dark Shot missile converted!")


if __name__ == "__main__":
    main()
