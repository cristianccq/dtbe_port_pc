#!/usr/bin/env python3
"""
Genera los archivos de SkullGreymon del mod (mods/skullgreymon) y sus headers
src/skullgreymon_*.h a partir de los datos de Digimon World 3 / 2003.

ENTRADAS (no se incluyen en el repositorio):

  1. Datos de Digimon World 2003 (los que usa dw3_decomp):
       data/files/0634.bin   SkullGreymon: modelo, textura y animaciones
       data/files/2048.bin   Dark Shot (EffectModel 107)
     Se obtienen con dw2003-native:
       dw2003.exe --extract "ruta/a/Digimon World 2003 (Europe).cue"
     Carpeta por defecto: ../dw2003-native/data/files
     Otra carpeta: variable de entorno DW3_FILES.

  2. Assets de Digimon Rumble Arena US, desde dtbe_decomp:
       ../dtbe_decomp/assets/us/effect/mon_efc23.tim
       ../dtbe_decomp/assets/us/system/load23.tim
       ../dtbe_decomp/assets/us/title/map/l23.tim, r23.tim

Uso (desde la carpeta dtbe_pc):
    python3 tools/generate_skullgreymon.py
"""

import os
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DW3_FILES = os.environ.get("DW3_FILES") or os.path.normpath(
    os.path.join(ROOT, "..", "dw2003-native", "data", "files"))
DECOMP_US = os.path.normpath(os.path.join(ROOT, "..", "dtbe_decomp", "assets", "us"))

REQUIRED_DW2003 = ["0634.bin", "2048.bin"]
REQUIRED_DTBE = [
    os.path.join("effect", "mon_efc23.tim"),
    os.path.join("system", "load23.tim"),
    os.path.join("title", "map", "l23.tim"),
    os.path.join("title", "map", "r23.tim"),
]


def check_inputs():
    missing = [os.path.join(DW3_FILES, n) for n in REQUIRED_DW2003
               if not os.path.isfile(os.path.join(DW3_FILES, n))]
    missing += [os.path.join(DECOMP_US, n) for n in REQUIRED_DTBE
                if not os.path.isfile(os.path.join(DECOMP_US, n))]
    if missing:
        print("Faltan entradas:", file=sys.stderr)
        for p in missing:
            print("  " + p, file=sys.stderr)
        return False
    return True


def main():
    if not check_inputs():
        return 1
    script = os.path.join(ROOT, "tools", "convert_skullgreymon.py")
    rc = subprocess.call([sys.executable, script], env=dict(os.environ, DW3_FILES=DW3_FILES))
    if rc != 0:
        print("convert_skullgreymon.py fallo (rc=%d)" % rc, file=sys.stderr)
    return rc


if __name__ == "__main__":
    sys.exit(main())
