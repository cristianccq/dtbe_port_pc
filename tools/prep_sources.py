"""Generate PC-patched copies of the few dtbe_decomp source files that contain
inline MIPS assembly, leaving dtbe_decomp completely untouched."""

import os
import re
import sys

DECOMP_ROOT = os.path.abspath(sys.argv[1])
OUT_ROOT = os.path.abspath(sys.argv[2])


def patch_file(rel_path, replacements):
    src = os.path.join(DECOMP_ROOT, rel_path)
    dst = os.path.join(OUT_ROOT, rel_path)
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    text = open(src, "r", encoding="utf-8").read()
    # Replace full-width Shift-JIS "ＹＥＳ"/"ＮＯ" with ASCII "YES"/"NO" so /ascii.tim renders them
    # without needing the PS1 BIOS Kanji ROM (Krom2RawAdd).
    text = text.replace('"ＹＥＳ"', '"YES"').replace('"ＮＯ"', '"NO"')
    for pattern, repl in replacements:
        new_text, count = re.subn(pattern, repl, text, flags=re.MULTILINE | re.DOTALL)
        if count == 0:
            raise RuntimeError(f"Pattern not found in {rel_path}: {pattern[:80]}")
        text = new_text
    if os.path.exists(dst) and open(dst, "r", encoding="utf-8").read() == text:
        return
    with open(dst, "w", encoding="utf-8", newline="\n") as f:
        f.write(text)


# 1. src/engine/gfx/camera.c: gte_setOffsetX / gte_setOffsetY
patch_file("src/engine/gfx/camera.c", [
    (r'#define gte_setOffsetX\(x\)[^\n]+', '#define gte_setOffsetX(x) (g_pc_gte.ofx = (s32)(x))'),
    (r'#define gte_setOffsetY\(y\)[^\n]+', '#define gte_setOffsetY(y) (g_pc_gte.ofy = (s32)(y))'),
])

# 2. src/engine/gfx/lights.c: gte_mulLightMatrix
patch_file("src/engine/gfx/lights.c", [
    (r'#define gte_mulLightMatrix\(m0, m1\).*?: "\$2", "\$3", "\$8", "\$9", "\$10", "\$11", "\$12", "\$13", "\$14", "\$15"\)',
     '#define gte_mulLightMatrix(m0, m1) pc_gte_mul_light_matrix((m0), (m1))'),
])

# 3. src/engine/system/main.c: readFp + rename main -> game_main + SCRATCHPAD/RAM seed
patch_file("src/engine/system/main.c", [
    (r'#define SCRATCHPAD \(\(u8 \*\)0x1F800000\)', 'static u8 PC_SCRATCHPAD_BUF[0x400];\n#define SCRATCHPAD PC_SCRATCHPAD_BUF'),
    (r'#define readFp\(out\)[^\n]+', '#define readFp(out) ((out) = 0)'),
    (r'void main\(void\) \{', 'void game_main(void) {'),
])

# 4. src/engine/system/memory.c: readRa
patch_file("src/engine/system/memory.c", [
    (r'#define readRa\(out\)[^\n]+', '#define readRa(out) ((out) = (u32)(uintptr_t)__builtin_return_address(0))'),
    (r'#include "stdio\.h"', '#include "stdio.h"\n#include <stdint.h>'),
])

# 5. src/engine/game/character.cpp: scratchStackEnter / scratchStackLeave
patch_file("src/engine/game/character.cpp", [
    (r'#define scratchStackEnter\(top\).*?: "memory"\)', '#define scratchStackEnter(top) ((void)(top))'),
    (r'#define scratchStackLeave\(\)[^\n]+', '#define scratchStackLeave() ((void)0)'),
])

# 6. src/title/guide.cpp: scratchStackEnter / scratchStackLeave
patch_file("src/title/guide.cpp", [
    (r'#define scratchStackEnter\(\).*?: "memory"\)', '#define scratchStackEnter() ((void)0)'),
    (r'#define scratchStackLeave\(\)[^\n]+', '#define scratchStackLeave() ((void)0)'),
])

# 7. src/battle/stages/st01/st01.cpp: gte_loadViewMatrix + isolate StageHit symbols
patch_file("src/battle/stages/st01/st01.cpp", [
    (r'#define gte_loadViewMatrix\(m\) \{.*?\}', '#define gte_loadViewMatrix(m) pc_gte_load_rot_trans((m))'),
    (r'\b(StageHit_init|STAGE_HIT_VTABLE|StageHit_apply|StageHit_destroy|StageHit_setKnockback)\b', r'st01_\1'),
    # SkullGreymon (24): extend the by-character tables
    (r'ST01_STEP_PUFF_LOW_PEAKS\[24\] = \{([^}]*)\}', r'ST01_STEP_PUFF_LOW_PEAKS[25] = {\1, 0}'),
    (r'ST01_CHARACTER_PICTURES\[24\] = \{(.*?)\};', r'ST01_CHARACTER_PICTURES[25] = {\1    -1,\n};'),
])

# Stage-local symbol isolation (identical helper classes / same-offset unnamed symbols across stage overlays)
patch_file("src/battle/stages/st03/st03.c", [
    (r'\bD_800D38E4\b', 'st03_D_800D38E4'),
])
patch_file("src/battle/stages/st04/st04.c", [
    (r'\b(StageHit_init|STAGE_HIT_VTABLE|StageHit_apply|StageHit_destroy|StageHit_setKnockback)\b', r'st04_\1'),
    (r'\(MATRIX \*\)0x1F800000', '(MATRIX *)g_pc_scratchpad'),
])
patch_file("src/battle/stages/st06/st06.c", [
    (r'\bfunc_800D508C\b', 'st06_func_800D508C'),
    (r'\bD_800D385C\b', 'st06_D_800D385C'),
])
patch_file("src/battle/stages/st09/st09.c", [
    (r'\b(BonusThrower_init|BonusLandingMark_init|BONUS_LANDING_MARK_VTABLE|BONUS_THROWER_VTABLE|BonusThrower_place|BonusThrower_destroy|BonusThrower_tick|BonusThrower_throw|BonusThrower_draw|BonusLandingMark_destroy|BonusLandingMark_tick|BonusLandingMark_draw)\b', r'st09_\1'),
])

# 8. src/title/title_logo.cpp: GCC 2.95 member-function-pointer const syntax
patch_file("src/title/title_logo.cpp", [
    (r'extern const void \(TitleLogoTask::\*TITLE_LOGO_STEPS\[\]\)\(\)',
     'extern void (TitleLogoTask::*const TITLE_LOGO_STEPS[])()'),
])

# 10. Generate patched_inc/ adding __attribute__((cdecl)) to non-virtual C++ methods that bridge to C
#     via __asm__("...") so C and C++ share the exact same calling convention on x86-32.
import glob
INC_SRC = os.path.join(DECOMP_ROOT, "include")
INC_OUT = os.path.join(OUT_ROOT, "inc")
SKIP_INC = {os.path.normpath("engine/task/task.h")}

for hpath in sorted(glob.glob(os.path.join(INC_SRC, "**", "*.h"), recursive=True)):
    rel = os.path.normpath(os.path.relpath(hpath, INC_SRC))
    if rel in SKIP_INC:
        continue
    text = open(hpath, "r", encoding="utf-8", errors="ignore").read()
    if "class " not in text and "struct " not in text:
        continue
    if "__asm__(" not in text:
        continue

    out_lines = []
    changed = False
    in_class = 0
    VIRTUAL_NAMES = {
        "confirm", "cancel", "focus", "blur", "stepUp", "stepDown",
        "refresh", "draw", "input", "update", "survives", "tick",
        "afterDecode", "beforeShow",
    }
    for line in text.splitlines(True):
        stripped = line.strip()
        if re.match(r'^class\s+\w+', stripped):
            in_class += 1
        if in_class > 0 and stripped.startswith("};"):
            in_class = max(0, in_class - 1)

        if in_class > 0 and "__asm__(" in stripped:
            m_name = re.search(r'\b([A-Za-z_][A-Za-z0-9_]*)\s*\(', stripped)
            mname = m_name.group(1) if m_name else ""
            if (not stripped.startswith("static ")
                and not stripped.startswith("virtual ")
                and mname not in VIRTUAL_NAMES
                and "TitleLogoTask_" not in stripped
                and "func_80067B" not in stripped
                and "__attribute__((cdecl))" not in stripped):
                indent = line[:len(line) - len(line.lstrip())]
                body = line.lstrip()
                line = f"{indent}__attribute__((cdecl)) {body}"
                changed = True
        out_lines.append(line)

    if changed:
        dst = os.path.join(INC_OUT, rel)
        os.makedirs(os.path.dirname(dst), exist_ok=True)
        new_text = "".join(out_lines)
        if rel == os.path.normpath("title/title_classes.h"):
            # Align TickTask's vtable to offset 0x00 to match Task on PC
            new_text = re.sub(
                r'typedef struct TickTask \{\s*([^\}]+?)const TickTaskVtable \*vtable;',
                r'typedef struct TickTask {\n    const TickTaskVtable *vtable;\n    \1',
                new_text,
                flags=re.DOTALL,
            )
        if not (os.path.exists(dst) and open(dst, "r", encoding="utf-8").read() == new_text):
            with open(dst, "w", encoding="utf-8", newline="\n") as f:
                f.write(new_text)

# 8b. src/engine/game/sequencer.c: COFF leading underscore on APP_SEQUENCER_VTABLE
#     + CharacterSelectTask grew by 4 bytes (pickable[25]), increase operatorNew(0x234) -> 0x260
patch_file("src/engine/game/sequencer.c", [
    (r'__asm__\("APP_SEQUENCER_VTABLE"\)', '__asm__("_APP_SEQUENCER_VTABLE")'),
    (r'characterSelectTaskInit\(operatorNew\(0x234\)', 'characterSelectTaskInit(operatorNew(0x260)'),
])

# 8c. src/engine/cd/file_load.c: skip loading PS1 code overlays into OVERLAY_MEMORY
patch_file("src/engine/cd/file_load.c", [
    (r'void loadCompressedFileInto\(void \*dst, char \*path\) \{',
     'extern u8 OVERLAY_MEMORY[];\nextern u8 STAGE_OVERLAY_MEMORY[];\nvoid loadCompressedFileInto(void *dst, char *path) {\n    if (dst == OVERLAY_MEMORY || dst == STAGE_OVERLAY_MEMORY) { return; }'),
])

# 8d. src/movie/movie.cpp: skip FMV playback until MDEC decoder is implemented (Milestone 4)
patch_file("src/movie/movie.cpp", [
    (r'MovieTask::MovieTask\(\) : Task\(0, "no name"\) \{.*?\n\}',
     'MovieTask::MovieTask() : Task(0, "no name") {\n    this->player = NULL;\n    this->frames = -1;\n    taskKill(this);\n}'),
    (r'MovieTask::~MovieTask\(\) \{.*?\n\}',
     'MovieTask::~MovieTask() {\n    if (player) delete player;\n    displaySetOverride(CURRENT_DISPLAY, NULL);\n}'),
])

# 8e. src/title/main_menu.c: use native C++ StepperGroup / PcMainMenuItem bridge
patch_file("src/title/main_menu.c", [
    (r'stepperGroupInit\(&this->items, 1, &MAIN_MENU_BUTTONS\);',
     'extern void pc_stepperGroup_init(void *, s32, const StepperButtons *);\n    pc_stepperGroup_init(&this->items, 1, &MAIN_MENU_BUTTONS);'),
    (r'MainMenuItem_init\(operatorNew\(sizeof\(MainMenuItem\)\), ([^,]+), ([01])\)',
     r'({ extern void *pc_mainMenuItem_create(const TitleImage *, s32); pc_mainMenuItem_create(\1, \2); })'),
    (r'this->items\.wraps = 1;',
     'extern void pc_stepperGroup_setWraps(void *, s32); pc_stepperGroup_setWraps(&this->items, 1);'),
    (r'stepperGroupDestroy\(&this->items, DESTROY_BASES\);',
     'extern void pc_stepperGroup_destroy(void *, s32); pc_stepperGroup_destroy(&this->items, DESTROY_BASES);'),
])

# 8f. src/battle/game_main.c: align Unk8006ECEC's vtable to offset 0x00 (matching Task on PC)
#     and give GameMainTask_showLoading room for FightLoadingScreen's extra 4-byte unk14 field
patch_file("src/battle/game_main.c", [
    (r'typedef struct Unk8006ECEC \{\s*/\* 0x00 \*/ ListNode link;\s*/\* 0x08 \*/ u8 unk8\[0x1C - 0x8\];\s*/\* 0x1C \*/ const Unk8006ECECVtable \*vtable;',
     'typedef struct Unk8006ECEC {\n    /* 0x00 */ const Unk8006ECECVtable *vtable;\n    /* 0x04 */ ListNode link;\n    /* 0x0C */ u8 unk8[0x1C - 0x8];'),
    (r'void GameMainTask_showLoading\(GameMainTask \*this\) \{\s*LoadingScreen loading;',
     'void GameMainTask_showLoading(GameMainTask *this) {\n    struct { LoadingScreen base; s32 unk14; s32 pad[2]; } loading_box;\n    #define loading (loading_box.base)'),
    (r'threadSwitchBack\(&this->thread, 0\);\s*\}\s*\}',
     'threadSwitchBack(&this->thread, 0);\n    }\n    #undef loading\n}'),
    (r'0xEF, 0xF5, 0xFB, 0xFF, 0x105, 0x10D, 0x116, 0x11F,\s*\};',
     '0xEF, 0xF5, 0xFB, 0xFF, 0x105, 0x10D, 0x116, 0x11F, 0x11F,\n};'),
])

# 8g. src/engine/task/entity.c: guard NULL Entity* reads (PS1 allows reading address 0x10 without faulting)
patch_file("src/engine/task/entity.c", [
    (r's32 entityGetKind\(Entity \*this\) \{\s*return this->kind;\s*\}',
     's32 entityGetKind(Entity *this) {\n    if (this == NULL) return -1;\n    return this->kind;\n}'),
    (r'u32 entityGetHandle\(Entity \*this\) \{\s*return this->handle;\s*\}',
     'u32 entityGetHandle(Entity *this) {\n    if (this == NULL) return 0;\n    return this->handle;\n}'),
])

# 9. src/title/memory_card.cpp: convert UTF-8 Japanese string literals to Shift-JIS escapes
def sjis_escape_literals(rel_path):
    src = os.path.join(DECOMP_ROOT, rel_path)
    dst = os.path.join(OUT_ROOT, rel_path)
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    text = open(src, "r", encoding="utf-8").read()
    # Replace full-width Shift-JIS "ＹＥＳ"/"ＮＯ" with ASCII "YES"/"NO" so /ascii.tim renders them
    # without needing the PS1 BIOS Kanji ROM (Krom2RawAdd).
    text = text.replace('"ＹＥＳ"', '"YES"').replace('"ＮＯ"', '"NO"')
    def repl_str(m):
        s = m.group(0)
        if all(ord(c) < 128 for c in s):
            return s
        out = ['"']
        for ch in s[1:-1]:
            if ord(ch) < 128:
                out.append(ch)
            else:
                for b in ch.encode("shift_jis"):
                    out.append(f"\\x{b:02X}")
        out.append('"')
        return "".join(out)
    new_text = re.sub(r'"(?:\\.|[^"\\])*"', repl_str, text)
    if os.path.exists(dst) and open(dst, "r", encoding="utf-8").read() == new_text:
        return
    with open(dst, "w", encoding="utf-8", newline="\n") as f:
        f.write(new_text)

sjis_escape_literals("src/title/memory_card.cpp")

# 10b. Patch sound_control.h so SoundControl's vtable is at offset 0x00 (matching Task on PC)
sc_src = os.path.join(INC_SRC, "engine", "sound", "sound_control.h")
sc_dst = os.path.join(INC_OUT, "engine", "sound", "sound_control.h")
os.makedirs(os.path.dirname(sc_dst), exist_ok=True)
sc_txt = open(sc_src, "r", encoding="utf-8").read()
sc_new = sc_txt.replace(
    "    /* 0x00 */ u8 task[0x1C]; /* the Task fields before its vtable */\n    /* 0x1C */ const SoundControlVtable *vtable;",
    "    /* 0x00 */ const SoundControlVtable *vtable;\n    /* 0x04 */ u8 task[0x1C];",
)
if not (os.path.exists(sc_dst) and open(sc_dst, "r", encoding="utf-8").read() == sc_new):
    with open(sc_dst, "w", encoding="utf-8", newline="\n") as f:
        f.write(sc_new)

# 10c. Patch camera.h so SCRATCH_VIEW_MATRIX / SCRATCH_LIGHT_MATRIX use PC scratchpad buffer
cam_src = os.path.join(INC_SRC, "engine", "gfx", "camera.h")
cam_dst = os.path.join(INC_OUT, "engine", "gfx", "camera.h")
os.makedirs(os.path.dirname(cam_dst), exist_ok=True)
cam_txt = open(cam_src, "r", encoding="utf-8").read()
cam_new = cam_txt.replace(
    "#define SCRATCH_VIEW_MATRIX ((MATRIX *)0x1F800000)\n#define SCRATCH_LIGHT_MATRIX ((MATRIX *)0x1F800020)",
    "extern u8 g_pc_scratchpad[0x400];\n#define SCRATCH_VIEW_MATRIX ((MATRIX *)(g_pc_scratchpad + 0x00))\n#define SCRATCH_LIGHT_MATRIX ((MATRIX *)(g_pc_scratchpad + 0x20))",
)
if not (os.path.exists(cam_dst) and open(cam_dst, "r", encoding="utf-8").read() == cam_new):
    with open(cam_dst, "w", encoding="utf-8", newline="\n") as f:
        f.write(cam_new)

# =============================================================================
# 11. SkullGreymon Mod (CHARACTER_SKULLGREYMON = 24, slot 24 in center gap)
# =============================================================================
def patch_header(rel_inc, replacements):
    src = os.path.join(INC_SRC, rel_inc)
    dst = os.path.join(INC_OUT, rel_inc)
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    text = open(src, "r", encoding="utf-8").read()
    for pat, repl in replacements:
        new_text = re.sub(pat, repl, text, flags=re.S)
        assert new_text != text, f"Header patch did not match in {rel_inc}: {pat[:60]}"
        text = new_text
    if not (os.path.exists(dst) and open(dst, "r", encoding="utf-8").read() == text):
        with open(dst, "w", encoding="utf-8", newline="\n") as f:
            f.write(text)

# 11a. game_state.h: CHARACTER_COUNT 24 -> 25, define CHARACTER_SKULLGREYMON 24
patch_header("engine/game/game_state.h", [
    (r'#define CHARACTER_COUNT 24', '#define CHARACTER_COUNT 25'),
    (r'#define CHARACTER_BLACKWARGREYMON 23',
     '#define CHARACTER_BLACKWARGREYMON 23\n#define CHARACTER_SKULLGREYMON 24\n'
     '/* skullgreymon=1/0 in mods/mods.ini (src/pc_mods.c) */\n'
     '#ifdef __cplusplus\nextern "C" int pc_mod_skullgreymon;\n#else\nextern int pc_mod_skullgreymon;\n#endif'),
])

# 11b. game_state.cpp: unlock SkullGreymon, extend tables, safe sound/track lookup
patch_file("src/engine/game/game_state.cpp", [
    (r'return characters \| gameState->save\.unlocked;',
     'return characters | gameState->save.unlocked | (pc_mod_skullgreymon ? CHARACTER_BIT(CHARACTER_SKULLGREYMON) : 0);'),
    # random fights (attract demo) only pick SkullGreymon while its mod is on
    (r'getRandomExcept\(gameState->fighters\[0\]\.character, CHARACTER_COUNT\);\s*'
     r'gameState->fighters\[1\]\.character = getRandomExcept\(gameState->fighters\[1\]\.character, CHARACTER_COUNT\);',
     'getRandomExcept(gameState->fighters[0].character, pc_mod_skullgreymon ? CHARACTER_COUNT : 24);\n'
     '    gameState->fighters[1].character = getRandomExcept(gameState->fighters[1].character, pc_mod_skullgreymon ? CHARACTER_COUNT : 24);'),
    (r's32 gameStatePickWinnerTrack\(GameState \*gameState\) \{\s*s32 character = gameState->winnerCharacter;',
     's32 gameStatePickWinnerTrack(GameState *gameState) {\n    s32 character = gameState->winnerCharacter;\n    if (character >= 24) character = CHARACTER_BLACKWARGREYMON;'),
    (r'for \(i = 0; i < CHARACTER_COUNT; i\+\+\) \{\s*s32 sound = CHARACTER_SOUNDS\[i\];',
     'for (i = 0; i < 24; i++) {\n        s32 sound = CHARACTER_SOUNDS[i];'),
    (r'gameState->sounds\[i\] = sound;\s*\}',
     'gameState->sounds[i] = sound;\n    }\n    gameState->sounds[CHARACTER_SKULLGREYMON] = gameState->sounds[CHARACTER_BLACKWARGREYMON];'),
    (r'16, 4, 14, 5, 16, 21, 22, 23,\s*\};',
     '16, 4, 14, 5, 16, 21, 22, 23, 24,\n};'),
    (r'12, 10, 14, 12, 12, 10, 6, 12,\s*\};',
     '12, 10, 14, 12, 12, 10, 6, 12, 6,\n};'),
    (r'0, 0x1CE, 0x25F, 0x233, 0x1DB, 0, 0, 0,\s*\};',
     '0, 0x1CE, 0x25F, 0x233, 0x1DB, 0, 0, 0, 0,\n};'),
    (r'0, 0x224, 0x25F, 0x233, 0x242, 0, 0, 0,\s*\};',
     '0, 0x224, 0x25F, 0x233, 0x242, 0, 0, 0, 0,\n};'),
    (r'2, 0, 2, 1, 2, 1, 3, 3,\s*\};',
     '2, 0, 2, 1, 2, 1, 3, 3, 3,\n};'),
])

# 11d. game_0f.c: FIGHTER_PARAMS & FIGHTER_PART_MAPS for CHARACTER_SKULLGREYMON
patch_file("src/battle/game_0f.c", [
    (r'(\[CHARACTER_BLACKWARGREYMON\] = \{.*?\n    \},\n\};)',
     r'\1'[:-3] + '''    [CHARACTER_SKULLGREYMON] = {
        FIGHTER_PARAM_EVOLVED | FIGHTER_PARAM_SINGLE_FORM | FIGHTER_PARAM_START_UNTURNED | FIGHTER_PARAM_TYPE(0),
        0xE8, 0x14000, 0x2500, 0x3C00, 0x6AA4, 0xA000, 0x88, 0x8,
        { 0x1100, 0x1100, 0x1100, 0x1100, 0x1100, 0x1100, 0x1100, 0x1100, 0x1100, 0x1100, 0x1B00, 0x2800, 0x0, 0xACC, 0x900, 0x0 },
        {
            { 0x4, 0, 5, 0x0, 0x0, 0x0, 0x1, 0xE38, 0x0, 0x2000 | HIT_MOVE(MOVE_ATTACK1) | HIT_FLAG_COMBO },
            { 0x8, 4, 9, 0x1C70, 0x0, 0x0, 0x8, 0xE38, 0x0, 0x1F00 | HIT_MOVE(MOVE_ATTACK2) | HIT_FLAG_COMBO },
            { 0x4, 6, 11, 0x1554, 0x0, 0x0, 0x0, 0x38E0, 0x2AA8, 0x2E00 | HIT_MOVE(MOVE_ATTACK3) | HIT_FLAG_COMBO | HIT_FLAG_KNOCK_DOWN },
            { 0x4, 4, 13, 0x4718, 0x31C4, 0x0, 0x50, 0x1C70, 0xE38, 0x1F00 | HIT_MOVE(MOVE_DASH) | HIT_FLAG_COMBO | HIT_FLAG_OVERHEAD | HIT_FLAG_LAUNCH },
            { 0x4, 0, 11, 0x0, 0x0, 0x0, 0xD, 0xE38, 0x71C0, 0x1F00 | HIT_MOVE(MOVE_UP) | HIT_FLAG_COMBO | HIT_FLAG_OVERHEAD | HIT_FLAG_LAUNCH },
            { 0x10, 5, 9, 0x0, 0x0, 0x0, 0x50, 0xE38, 0x0, 0x2000 | HIT_MOVE(MOVE_CROUCH) | HIT_FLAG_COMBO | HIT_FLAG_LOW | HIT_FLAG_KNOCK_DOWN },
            { 0x4, 4, 11, 0x0, 0x4718, 0x0, 0x50, 0x1C70, 0x4718, 0x1F00 | HIT_MOVE(MOVE_AIR_UP) | HIT_FLAG_COMBO },
            { 0x4, 4, 13, 0x4718, 0x31C4, 0x0, 0x50, 0x4718, 0xE38, 0x1F00 | HIT_MOVE(MOVE_AIR_SIDE) | HIT_FLAG_COMBO },
            { 0x10, 3, 9, 0x0, 0x0, 0x0, 0x50, 0x1C70, 0xE38, 0x1F00 | HIT_MOVE(MOVE_AIR) | HIT_FLAG_COMBO | HIT_FLAG_OVERHEAD },
        },
    },
};'''),
    (r'\[CHARACTER_BLACKWARGREYMON\] = \{ 0, 7, 5, 16, 10, 19, 0, 0, 0, 0 \},',
     '[CHARACTER_BLACKWARGREYMON] = { 0, 7, 5, 16, 10, 19, 0, 0, 0, 0 },\n    [CHARACTER_SKULLGREYMON] = { 0, 7, 5, 16, 10, 19, 0, 0, 0, 0 },'),
])

# 11h. By-character tables read with the fighter's character (index 24 was out of bounds: crash when
#      Seraphimon/WarGreymon/BlackWarGreymon threw SkullGreymon). Values copied from BlackWarGreymon.
patch_file("src/battle/fighters/wargreymon.c", [
    (r'(WARGREYMON_THROW_HELD_CLIPS\[\] = \{.*?0x4, 0xC, 0x4,)', r'\1 0x4,'),
])
patch_file("src/battle/fighter.c", [
    (r'case 23:\s*fighter = BlackWarGreymon_init\(entityOperatorNew\(0x4C8\)\);\s*break;',
     'case 23:\n        fighter = BlackWarGreymon_init(entityOperatorNew(0x4C8));\n        break;\n'
     '    case 24: {\n        extern Fighter *SkullGreymon_init(void *memory); /* src/pc_skullgreymon.c */\n'
     '        fighter = SkullGreymon_init(entityOperatorNew(0x4C8));\n        break;\n    }'),
    (r'(FIGHTER_ATTACK_VOICES\[\] = \{.*?0x11D,)', r'\1 0x11D,'),
])
patch_file("src/battle/game_0g.c", [
    (r'(CHARA_OTHER_FORM\[\] = \{[^}]*0x17) \}', r'\1, 0x18 }'),
    (r'(TRANSFORM_SPHERE_CLUT_ROWS\[\] = \{.*?1, 0, 0, 0,)', r'\1 0,'),
])
patch_file("src/battle/game_0k.c", [
    (r'(D_8006DF5C\[\] = \{.*?5, 5,)(\s*\};)', r'\1 5,\2'),
])
patch_file("src/battle/fighters/patamon.c", [
    (r'(\{ 0xC, 0x199, 0x19, 0x199 \},   /\* BLACKWARGREYMON \*/)',
     r'\1\n    { 0xC, 0x199, 0x19, 0x199 },   /* SKULLGREYMON */'),
])

# 11e. battle_scene.c, cpu_input.c, hud.c, side_hud.c
# Note: /chara/24.* in assets/us is Calumon! Map CHARACTER_SKULLGREYMON (24) -> chara asset ID 25 (/chara/25.*)
patch_file("src/battle/battle_scene.c", [
    (r'NULL,\s*/\* BLACKWARGREYMON \*/',
     'NULL,              /* BLACKWARGREYMON */\n    NULL,              /* SKULLGREYMON */'),
    (r'\{ -224, 0x80, 0x80 \}, /\* BLACKWARGREYMON \*/',
     '{ -224, 0x80, 0x80 }, /* BLACKWARGREYMON */\n    { 128, 0x80, 0x80 },  /* SKULLGREYMON */'),
    (r'charaInit\(operatorNew\(0x30\), (character0|character1|evolved0|evolved1)\)',
     r'charaInit(operatorNew(0x30), (\1 == CHARACTER_SKULLGREYMON ? 25 : \1))'),
])

# 10z. st02.c: st02_turnPoints writes into ST02_ITEM_SPAWN_POINTS; on PC .rdata is read-only -> make it writable
patch_file("src/battle/stages/st02/st02.c", [
    (r'extern const ItemSpawnPoint ST02_ITEM_SPAWN_POINTS\[\];', 'extern ItemSpawnPoint ST02_ITEM_SPAWN_POINTS[];'),
    (r'const ItemSpawnPoint ST02_ITEM_SPAWN_POINTS\[8\] = \{', 'ItemSpawnPoint ST02_ITEM_SPAWN_POINTS[8] = {'),
])

patch_file("src/battle/cpu_input.c", [
    (r'character == CHARACTER_BLACKWARGREYMON',
     '(character == CHARACTER_BLACKWARGREYMON || character == CHARACTER_SKULLGREYMON)'),
    (r'case CHARACTER_BLACKWARGREYMON:',
     'case CHARACTER_BLACKWARGREYMON:\n                case CHARACTER_SKULLGREYMON:'),
])

patch_file("src/battle/hud.c", [
    (r'2, 2, 0, 0, 0, 2, 0, 2, 0, 1, 0, 0,\s*\};',
     '2, 2, 0, 0, 0, 2, 0, 2, 0, 1, 0, 0, 0,\n};'),
])

patch_file("src/battle/side_hud.c", [
    (r'POLY_FT4 \*SideHud_createPortrait\(SideHud \*this, s32 character, s32 x, s32 y, s32 brightness\) \{\s*u8 u = \(character & 3\) \* 48;',
     'POLY_FT4 *SideHud_createPortrait(SideHud *this, s32 character, s32 x, s32 y, s32 brightness) {\n    s32 pchar = (character >= 24) ? CHARACTER_BLACKWARGREYMON : character;\n    u8 u = (pchar & 3) * 48;'),
    (r'u8 v = \(character >> 2\) \* 28;',
     'u8 v = (pchar >> 2) * 28;'),
])

# 11f. chara_select.cpp: add cell 24 in the center gap (col 4, row 0 — where green "DIGIMON" is!)
patch_file("src/title/chara_select.cpp", [
    # GRID_CELLS: add cell 24 (SkullGreymon)
    (r'\{ 0, 0, CHARACTER_HOLYDRAMON, CHARACTER_HOLYDRAMON, 3, 4, 0 \},\s*\};',
     '{ 0, 0, CHARACTER_HOLYDRAMON, CHARACTER_HOLYDRAMON, 3, 4, 0 },\n    /* Mod: SkullGreymon in center gap */\n    { 1, 0, CHARACTER_SKULLGREYMON, CHARACTER_SKULLGREYMON, -1, 23, 0 },\n};'),
    # CHARACTER_CELLS: map CHARACTER_SKULLGREYMON (24) -> cell 24
    (r'11, 20, 18, 17, 21, 14, 9, 13, 12, 16, 0, 1,\s*\};',
     '11, 20, 18, 17, 21, 14, 9, 13, 12, 16, 0, 1, 24,\n};'),
    # Do not lock cell 24 in 1P Arcade mode (only lock evolved row 15..23)
    (r'if \(GAME_STATE\.singleFight == 0\) \{\s*for \(i = 0xF; i < CHARACTER_COUNT; i\+\+\) \{\s*this->pickable\[i\] = 0;\s*\}\s*\}',
     'if (GAME_STATE.singleFight == 0) {\n        for (i = 0xF; i < 24; i++) {\n            this->pickable[i] = 0;\n        }\n    }'),
    # CELL_NEIGHBORS: connect cell 24 in center gap (L=2, R=3, U=19, D=10)
    (r'extern const s32 CELL_NEIGHBORS\[CHARACTER_COUNT\]\[4\] = \{.*?\};',
     '''extern const s32 CELL_NEIGHBORS[CHARACTER_COUNT][4] = {
    { 5, 1, 15, 6 }, { 0, 2, 16, 7 }, { 1, 24, 17, 8 },
    { 24, 4, 21, 12 }, { 3, 5, 22, 13 }, { 4, 0, 23, 14 },
    { 14, 7, 0, 15 }, { 6, 8, 1, 16 }, { 7, 9, 2, 17 },
    { 8, 10, 18, 18 }, { 9, 11, 24, 19 }, { 10, 12, 20, 20 },
    { 11, 13, 3, 21 }, { 12, 14, 4, 22 }, { 13, 6, 5, 23 },
    { 23, 16, 6, 0 }, { 15, 17, 7, 1 }, { 16, 18, 8, 2 },
    { 17, 19, 9, 9 }, { 18, 20, 10, 24 }, { 19, 21, 11, 11 },
    { 20, 22, 12, 3 }, { 21, 23, 13, 4 }, { 22, 15, 14, 5 },
    { 2, 3, 19, 10 },
};'''),
    # with the mod off a last pick of SkullGreymon (an earlier session) starts on Agumon instead
    (r'(this->tamers\[1\] = GAME_STATE\.fighters\[1\]\.tamer;)',
     r'\1\n    if (!pc_mod_skullgreymon) {\n        if (this->characters[0] == CHARACTER_SKULLGREYMON) this->characters[0] = CHARACTER_AGUMON;\n'
     r'        if (this->characters[1] == CHARACTER_SKULLGREYMON) this->characters[1] = CHARACTER_AGUMON;\n    }'),
    # with the mod off the cursor goes through cell 24 (its neighbours are those of the original grid)
    (r'side->cell = CELL_NEIGHBORS\[side->cell\]\[(\d)\];',
     r'side->cell = CELL_NEIGHBORS[side->cell][\1];\n        if (side->cell == 24 && !pc_mod_skullgreymon) side->cell = CELL_NEIGHBORS[24][\1];'),
    # and the empty gap gets no "locked" cover
    (r'if \(task->pickable\[cell\] == 0\) \{\s*getCellPosition',
     'if (task->pickable[cell] == 0 && cell != 24) {\n            getCellPosition'),
    # CELL_PAIRS: add { 24, 24 }
    (r'\{ 12, 21 \}, \{ 13, 22 \}, \{ 14, 23 \},\s*\};',
     '{ 12, 21 }, { 13, 22 }, { 14, 23 },\n    { 24, 24 },\n};'),
    # CHARACTER_TAMERS: add entry 24 (no tamer)
    (r'(\{ 0, 0, 0, \{ \{ 0, 0 \}, \{ 0, 0 \} \} \},\s*\{ 0, 0, 0, \{ \{ 0, 0 \}, \{ 0, 0 \} \} \},\s*\};)',
     '{ 0, 0, 0, { { 0, 0 }, { 0, 0 } } },\n    { 0, 0, 0, { { 0, 0 }, { 0, 0 } } },\n    { 0, 0, 0, { { 0, 0 }, { 0, 0 } } },\n};'),
    # getCellPosition: put cell 24 dead center in the top gap (col 4, row 0)
    (r'void getCellPosition\(DVECTOR \*pos, s32 x, s32 y, s32 cell\) \{\s*if \(cell < 6\) \{',
     'void getCellPosition(DVECTOR *pos, s32 x, s32 y, s32 cell) {\n    if (cell == 24) {\n        pos->vx = 4 * 30 + 8;\n        pos->vy = 11;\n    } else if (cell < 6) {'),
    # CharacterSelectTask_drawGrid: SkullGreymon's 32x32 icon (mods/skullgreymon/title/charasel.tim, 8bpp at VRAM
    # 352,216, clut 336,245) in the center gap. AddPrim is LIFO (first added draws on top): it is added right after
    # the cursors, so only they go over it; the backdrop, strips and logo are all behind.
    (r'(drawSelectSpriteShaded\(ot, &pos, 1, task->sides\[1\]\.pickFlash \+ 0x80, 0\);\s*\}\s*\})',
     r'''\1
    if (pc_mod_skullgreymon) {
        SPRT *ic = allocSprt();
        setXY0(ic, x + 128, y + 11);
        setUV0(ic, 64, 216);
        setWH(ic, 32, 32);
        setRGB0(ic, 0x80, 0x80, 0x80);
        ic->clut = getClut(336, 245);
        setSemiTrans(ic, 0);
        AddPrim(ot, ic);
        AddPrim(ot, allocDrTpage(getTPage(1, 0, 320, 0)));
    }'''),
    # the green DIGIMON logo sat in that gap: the icon takes its place
    (r'(pos\.vx = x \+ 100;\s*pos\.vy = y \+ 14;\s*drawSelectSprite\(ot, &pos, 4, 0\);)',
     r'if (!pc_mod_skullgreymon) {\n        \1\n    }'),
    # 11g. cell 24 hover portrait and name plate (extra TIMs of mods/skullgreymon/title/charasel.tim)
    (r'(void drawCharacterPortrait\(u_long \*ot, s32 x, s32 y, s32 index, s32 side\) \{\n)',
     r'''\1    if (index == 24) {
        SPRT *sk = allocSprt();
        setXY0(sk, x, y);
        setUV0(sk, 0, 96);
        setWH(sk, 108, 120);
        setRGB0(sk, 0x80, 0x80, 0x80);
        sk->clut = getClut(336, 244);
        setSemiTrans(sk, 0);
        AddPrim(ot, sk);
        AddPrim(ot, allocDrTpage(getTPage(1, 0, 320, 0)));
        return;
    }
'''),
    (r'tpage = allocDrTpage\(picture >= 10 \? 13 : 12\);',
     'tpage = allocDrTpage(index == 24 ? getTPage(0, 0, 320, 0) : (picture >= 10 ? 13 : 12));'),
    (r'(sprt->clut = getClut\(clutX, 0xF0 \+ \(picture & 0xF\)\);)',
     r'\1\n    if (index == 24) {\n        setUV0(sprt, 0, 216);\n        sprt->clut = getClut(336, 246);\n    }'),
])

print("Patched source files cleanly into", OUT_ROOT)
