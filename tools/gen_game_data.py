"""Extract the initialized .data / .rodata lookup tables from
dtbe_decomp/asm/jp/main/data/ into an x86-32 COFF assembly file."""

import glob
import os
import re
import sys

DECOMP_ROOT = os.path.abspath(sys.argv[1])
OUT_FILE = os.path.abspath(sys.argv[2])

WANT = {
    "ARC_COS_TABLE",
    "CHARACTER_NAMES",
    "CHARACTER_SOUNDS",
    "CHARACTER_TRACKS",
    "COS_SIN_TABLE",
    "DEFAULT_TEX_WINDOW",
    "DIE_DISPENV",
    "D_8005FD0C",
    "D_8005FD1C",
    "D_8005FD2C",
    "LEVEL_NAMES",
    "OUT_OF_MEMORY_FORMAT",
    "STAGE_NAMES",
    "fixed_td",
    "fixed_tl",
    "inflate_mask",
    "z_errmsg",
}

found = {}
data_root = os.path.join(DECOMP_ROOT, "asm", "us", "main", "data")
for path in sorted(glob.glob(os.path.join(data_root, "**", "*.s"), recursive=True)):
    if path.endswith(".bss.s"):
        continue
    cur = None
    lines = []
    with open(path, "r", encoding="utf-8", errors="ignore") as f:
        for line in f:
            m = re.match(r"^dlabel\s+(\S+)", line)
            if m:
                cur = m.group(1)
                lines = []
                continue
            if cur is not None:
                if line.startswith("enddlabel"):
                    if cur in WANT and cur not in found:
                        found[cur] = lines
                    cur = None
                else:
                    s = line.strip()
                    if s:
                        lines.append(s)

out = []
out.append("/* Auto-generated initialized .data tables from dtbe_decomp/asm/jp/main/data/. */")

for name in sorted(found.keys()):
    lines = found[name]
    out.append(".data")
    out.append(".p2align 4")
    out.append(f".globl _{name}")
    out.append(f"_{name}:")
    for l in lines:
        l = re.sub(r"/\*.*?\*/", "", l).strip()
        if not l:
            continue
        if l.startswith(".word"):
            vals = [v.strip() for v in l[5:].split(",")]
            cvals = []
            for v in vals:
                if v == "D_1":
                    cvals.append("1")
                elif re.match(r"^[A-Za-z_][A-Za-z0-9_]*$", v):
                    cvals.append(f"_{v}")
                else:
                    cvals.append(v)
            out.append("    .long " + ", ".join(cvals))
        elif l.startswith(".half"):
            out.append("    .short " + l[5:].strip())
        elif l.startswith(".short"):
            out.append("    .short " + l[6:].strip())
        elif l.startswith(".byte"):
            out.append("    .byte " + l[5:].strip())
        elif l.startswith(".asciz") or l.startswith(".ascii") or l.startswith(".space") or l.startswith(".balign"):
            out.append("    " + l)
    if name == "CHARACTER_NAMES":
        out.append("    .long _STR_SKULLGREYMON_NAME")
    elif name == "CHARACTER_TRACKS":
        out.append("    .byte 0")
    elif name == "CHARACTER_SOUNDS":
        out.append("    .short 0")

out.append(".data")
out.append(".globl _STR_SKULLGREYMON_NAME")
out.append("_STR_SKULLGREYMON_NAME:")
out.append('    .asciz "SkullGreymon"')

os.makedirs(os.path.dirname(OUT_FILE), exist_ok=True)
text = "\n".join(out) + "\n"
if not (os.path.exists(OUT_FILE) and open(OUT_FILE, "r", encoding="utf-8").read() == text):
    with open(OUT_FILE, "w", encoding="utf-8", newline="\n") as f:
        f.write(text)

print(f"Generated {len(found)} initialized .data tables in {OUT_FILE}")
