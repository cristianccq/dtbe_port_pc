# Digimon Rumble Arena (US) — port nativo para Windows

Port nativo de 32 bits para Windows de **Digimon Rumble Arena** (Digimon Tamers: Battle Evolution, PlayStation,
SLUS-01404 / versión US), con un launcher que prepara los datos desde tu propio disco y un sistema de mods
activables desde `mods/mods.ini`. Incluye el mod **SkullGreymon** (jugable en la casilla central de la selección).

> **Proyectos de referencia.** Este port se basa en dos decompilaciones de ReGame-Labs:
>
> - **[dtbe_decomp](https://github.com/ReGame-Labs/dtbe_decomp)**: decompilación de Digimon Rumble Arena (US).
>   Es el código fuente que este proyecto compila. No se modifica: `dtbe_pc` aplica sus parches sobre una copia.
> - **[dw3_decomp](https://github.com/ReGame-Labs/dw3_decomp)**: decompilación de Digimon World 3 / 2003. Los archivos
>   de SkullGreymon (modelo, animaciones, textura y misil Dark Shot) **se generan a partir de los datos de DW3**
>   (ver [Generar los archivos de SkullGreymon](#generar-los-archivos-de-skullgreymon)).

Este repositorio **no contiene ningún archivo del juego**: ni el disco, ni `assets/`, ni `disks/`, ni música, ni
vídeo. Hace falta tu propia copia.

## Captura

![Pantalla de selección con SkullGreymon en la casilla central](docs/seleccion_skullgreymon.png)

SkullGreymon aparece en la casilla central de la selección (con su icono y su portrait al elegirlo).

## Contenido

| Carpeta / archivo | Qué es |
| --- | --- |
| `src/`, `include/`, `launcher/` | Capa PC: sistema de archivos del CD, audio, memoria, GTE, mods, launcher y extractor. |
| `mods/` | Mods: `mods.ini` y `unlock_all/`. Los archivos de SkullGreymon se generan (ver abajo). |
| `tools/` | Scripts de preparación y generación (ver abajo). |
| `CMakeLists.txt`, `build.bat` | Compilación. |
| `LEEME.txt` | Instrucciones en español, con más detalle. |

## Requisitos

- Tu copia de **Digimon Rumble Arena (USA)** como imagen `.cue` + `.bin`. Un `.iso` no sirve para la música y los vídeos.
  El launcher rechaza discos que no sean la versión US.
- Para compilar: CMake, Ninja, toolchain MinGW 32 bits (`i686-w64-mingw32-gcc`/`g++`, usado con Clang/lld) y Python 3.
- Para regenerar SkullGreymon: Python 3 con NumPy (solo para los scripts de portrait) y la carpeta de datos de DW2003
  (ver abajo).

## Compilar

**Antes de compilar**, genera los archivos de SkullGreymon (el build los necesita y no se incluyen en el repositorio;
ver [Generar los archivos de SkullGreymon](#generar-los-archivos-de-skullgreymon)):

```bash
python3 tools/generate_skullgreymon.py
```

Después, desde la carpeta que contiene `dtbe_pc`:

```bat
cd dtbe_pc
build.bat
```

O manualmente:

```bat
cmake -S . -B build -G Ninja -DCMAKE_C_COMPILER=i686-w64-mingw32-gcc -DCMAKE_CXX_COMPILER=i686-w64-mingw32-g++ -DCMAKE_ASM_COMPILER=i686-w64-mingw32-gcc
ninja -C build
```

La compilación deja en `dist/` los dos ejecutables (`DigimonRumbleArena.exe` y `DigimonRumbleArenaLauncher.exe`) junto
con `mods/` y `LEEME.txt`. `dist/` no contiene datos del juego y se puede compartir.

## Controles

Los controles por teclado son los del código del port (`src/pc_video.c`). Si tienes un mando XInput, también funciona.

| Acción del juego (PS1) | Teclado | Mando XInput |
| --- | --- | --- |
| Arriba / Abajo / Izquierda / Derecha | `W` / `S` / `A` / `D` o flechas | D-pad o stick |
| Cruz (confirmar, atacar) | `Z`, `K` o `Espacio` | A |
| Círculo | `X` o `L` | B |
| Triángulo | `V` o `I` | Y |
| Cuadrado | `C` o `J` | X |
| L1 / R1 | `Q` / `E` | LB / RB |
| L2 / R2 | `1` / `3` | LT / RT |
| Start | `Intro` | Start |
| Select | `Retroceso` | Back |
| Salir del juego | `Esc` | — |

## Jugar

1. Abre `DigimonRumbleArenaLauncher.exe`.
2. **Examinar…** y elige el `.cue` (con su `.bin` junto a él) de tu copia de Digimon Rumble Arena (USA).
3. **Preparar juego**: extrae `assets/us/` y `disks/us/` junto al launcher. Se hace una sola vez y ocupa unos 250 MB.
4. Activa o desactiva los mods y pulsa **JUGAR**.

Las partidas se guardan en `saves/`, junto al ejecutable.

## Mods

Los mods se activan en `mods/mods.ini` (el launcher lo edita por ti):

```ini
[mods]
skullgreymon=1   ; 1 = SkullGreymon jugable, 0 = desactivado
unlock_all=1
```

Con `skullgreymon=0` se oculta SkullGreymon: no aparece en la selección, ni en el portrait, ni en las peleas aleatorias,
y el logo vuelve a ser el de DIGIMON.

## Generar los archivos de SkullGreymon

Los archivos de `mods/skullgreymon/` y los headers `src/skullgreymon_*.h` se generan con:

```bash
python3 tools/generate_skullgreymon.py
```

### Entradas

| Entrada | Origen | Para qué |
| --- | --- | --- |
| `0634.bin` | DW2003 (Europa), `data/files/` | Modelo, texturas y 33 animaciones de SkullGreymon |
| `2048.bin` | DW2003 (Europa), `data/files/` | Misil Dark Shot (EffectModel 107) |
| `../dtbe_decomp/assets/us/effect/mon_efc23.tim` | dtbe_decomp (tu extracción) | Hoja de explosión y chispas |
| `../dtbe_decomp/assets/us/system/load23.tim` | dtbe_decomp | Pantalla de carga |
| `../dtbe_decomp/assets/us/title/map/l23.tim`, `r23.tim` | dtbe_decomp | Mapas de la pantalla de título |

Los `.bin` de DW2003 se obtienen con **dw2003-native** (de Feerdus, MIT) a partir de tu propio
disco (*Digimon World 2003 (Europe)*):

```bash
dw2003.exe --extract "ruta/a/Digimon World 2003 (Europe).cue"
```

Eso crea `data/files/` junto al programa. Si lo tienes en otra carpeta, indícalo con la variable `DW3_FILES`:

```bash
DW3_FILES=/ruta/a/data/files python3 tools/generate_skullgreymon.py
```

Los datos de DW2003 se usan con el mismo formato que [dw3_decomp](https://github.com/ReGame-Labs/dw3_decomp).

El script se detiene con un mensaje si falta cualquiera de estas entradas.

### Icono de selección (imagen generada por IA)

El icono de SkullGreymon de la pantalla de selección y de la pantalla previa a la batalla sale de
`tools/portrait/skull_icon_src.jpeg`, una imagen **generada por IA** (no es un dibujo ni una captura del juego).
`tools/portrait/mk_icon.py` la reduce a 32×32 y la escribe en `mods/skullgreymon/title/charasel.tim`.

### Scripts de portrait (opcional)

`tools/portrait/` genera las imágenes de selección (`title/charasel.tim`, `title/map/*`, `system/load24.tim`).
`mk_load.py`, `mk_sel.py` y `mk_icon.py` leen de `../dtbe_decomp/assets/us` y escriben en `mods/skullgreymon`.

Los modelos de referencia de `mods/skullgreymon/raw/` (usados solo para previsualizar) no se incluyen en el repositorio. `mk_charasel.py` necesita además `tools/portrait/vram_charasel.npy` (el VRAM de `charasel.tim`), que **no** se incluye.
Sin ese archivo, se usan los `title/charasel.tim` ya incluidos en el mod.

## Créditos

- **ReGame-Labs**: [dtbe_decomp](https://github.com/ReGame-Labs/dtbe_decomp) y [dw3_decomp](https://github.com/ReGame-Labs/dw3_decomp), ambas MIT.
- **Feerdus**: dw2003-native, MIT. Su extractor (`dw2003.exe --extract`) da los datos de DW2003 que usa SkullGreymon.
- **Digimon Rumble Arena / Digimon World 2003**: Bandai, Digital Monsters Co. Todos los derechos de los juegos y de sus
  datos pertenecen a sus titulares.

## Licencia

Código de este repositorio: [MIT](LICENSE). No incluye datos del juego.

## TODO

Pendiente en SkullGreymon:

- [ ] **Sonidos propios.** Ahora usa los de BlackWarGreymon (voz `0x119` y disparo) y el de explosión de WarGreymon
      (`0x11C`). Hay que buscar o crear sonidos de SkullGreymon en la banca de sonidos.
- [ ] **Movimientos propios con animaciones.** Hoy solo tiene el misil (Dark Shot, especial 1). Faltan los demás
      movimientos (ataques normales, especiales 2 y 3, y la animación de victoria) con sus propias animaciones.
- [ ] Comprobar en juego SkullGreymon con `skullgreymon=1` y con `skullgreymon=0`.
