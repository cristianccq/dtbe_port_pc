/* Minimal mod loader: reads mods/mods.ini and applies enabled mods once per frame. */

#define WIN32_LEAN_AND_MEAN
#define RECT WIN32_RECT
#include <windows.h>
#undef RECT
#undef LoadImage

#include <string.h>
#include "common.h"
#include "engine/game/game_state.h"

extern int printf(const char *fmt, ...);
extern GameState GAME_STATE;

static int g_mod_unlock_all;
/* SkullGreymon (character 24): read by pc_cdfs.c (mods/skullgreymon overrides) and the patched select screen */
int pc_mod_skullgreymon = 1;

static void parse_ini(char *buf) {
    char *line = buf;
    while (line && *line) {
        char *next = strchr(line, '\n');
        if (next) *next++ = 0;
        char *p = line;
        while (*p == ' ' || *p == '\t') p++;
        if (*p != ';' && *p != '#' && *p != '[' && *p != '\r' && *p) {
            char *eq = strchr(p, '=');
            if (eq) {
                *eq = 0;
                char *end = p + strlen(p);
                while (end > p && (end[-1] == ' ' || end[-1] == '\t')) *--end = 0;
                char *v = eq + 1;
                while (*v == ' ' || *v == '\t') v++;
                if (strcmp(p, "unlock_all") == 0) g_mod_unlock_all = *v == '1';
                if (strcmp(p, "skullgreymon") == 0) pc_mod_skullgreymon = *v == '1';
            }
        }
        line = next;
    }
}

static HANDLE open_ini(void) {
    /* the exe's folder first: the launcher writes mods/mods.ini there */
    char dir[MAX_PATH], path[MAX_PATH + 32];
    static const char *rel[] = {"mods\\mods.ini", "..\\mods\\mods.ini", "..\\..\\mods\\mods.ini", "mods.ini"};
    int i, len;
    HANDLE h;

    len = (int)GetModuleFileNameA(NULL, dir, MAX_PATH);
    while (len > 0 && dir[len - 1] != '\\' && dir[len - 1] != '/') len--;
    dir[len] = 0;
    for (i = 0; i < 4; i++) {
        lstrcpyA(path, dir);
        lstrcatA(path, rel[i]);
        h = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
        if (h != INVALID_HANDLE_VALUE) {
            printf("[MODS] using %s\n", path);
            return h;
        }
    }
    for (i = 0; i < 4; i++) {
        h = CreateFileA(rel[i], GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
        if (h != INVALID_HANDLE_VALUE) {
            printf("[MODS] using %s (cwd)\n", rel[i]);
            return h;
        }
    }
    return INVALID_HANDLE_VALUE;
}

void pc_mods_init(void) {
    static char buf[4096];
    DWORD n = 0;
    HANDLE h = open_ini();
    if (h == INVALID_HANDLE_VALUE) {
        printf("[MODS] no mods.ini found, no mods active\n");
        return;
    }
    ReadFile(h, buf, sizeof(buf) - 1, &n, NULL);
    CloseHandle(h);
    buf[n] = 0;
    parse_ini(buf);
    printf("[MODS] unlock_all=%d skullgreymon=%d\n", g_mod_unlock_all, pc_mod_skullgreymon);
}

void pc_mods_tick(void) {
    if (!pc_mod_skullgreymon) GAME_STATE.save.unlocked &= ~(1u << 24);
    if (g_mod_unlock_all) {
        GAME_STATE.save.unlocked |= ((1u << CHARACTER_COUNT) - 1) & ~(pc_mod_skullgreymon ? 0u : 1u << 24);
        GAME_STATE.save.bonusGamesUnlocked |= BONUS_GAME_ARENA_BITS;
    }
}
