/* Native PC CDFS file reader (replaces src/engine/cd/read.c).
 * Reads directly from unpacked assets/jp (or assets/us) on local disk. */

#define WIN32_LEAN_AND_MEAN
#define RECT WIN32_RECT
#include <windows.h>
#undef RECT
#undef LoadImage

#include <string.h>
#include "common.h"
#include "engine/cd/read.h"
#include "engine/cd/cdfs.h"

extern int printf(const char *fmt, ...);
extern int sprintf(char *buf, const char *fmt, ...);

char STR_CDFS_FILE_NOT_FOUND[] = "CDFS: File not found \"%s\"\n";
char STR_CDFS_OFFSET_SIZE_OVER[] = "CDFS: Offset size over \"%s\"\n";

static char g_assets_root[MAX_PATH] = "";
static char g_exe_dir[MAX_PATH] = "";

/* the folder of the exe, with a trailing slash: the launcher prepares assets/us, disks/us and mods/ there */
static const char *exe_dir(void) {
    if (g_exe_dir[0] == '\0') {
        int len = (int)GetModuleFileNameA(NULL, g_exe_dir, MAX_PATH);
        while (len > 0 && g_exe_dir[len - 1] != '\\' && g_exe_dir[len - 1] != '/') len--;
        g_exe_dir[len] = '\0';
        for (int i = 0; i < len; i++)
            if (g_exe_dir[i] == '\\') g_exe_dir[i] = '/';
    }
    return g_exe_dir;
}

static void ensure_assets_root(void) {
    if (g_assets_root[0] != '\0') return;
    {
        char probe[MAX_PATH];
        sprintf(probe, "%sassets/us/ascii.tim", exe_dir());
        DWORD attr = GetFileAttributesA(probe);
        if (attr != INVALID_FILE_ATTRIBUTES && !(attr & FILE_ATTRIBUTE_DIRECTORY)) {
            sprintf(g_assets_root, "%sassets/us", exe_dir());
            printf("[DTBE-PC] Assets root: %s\n", g_assets_root);
            return;
        }
    }
    static const char *candidates[] = {
        "assets/us",
        "../dtbe_decomp/assets/us",
        "../../dtbe_decomp/assets/us",
        "dtbe_decomp/assets/us",
        "C:/Users/brayf/OneDrive/Documentos/Gemini/decompiladores/dtbe_decomp/assets/us",
        "assets/jp",
        "../dtbe_decomp/assets/jp",
        "../../dtbe_decomp/assets/jp",
        "dtbe_decomp/assets/jp",
        "C:/Users/brayf/OneDrive/Documentos/Gemini/decompiladores/dtbe_decomp/assets/jp",
    };
    for (int i = 0; i < (int)(sizeof(candidates) / sizeof(candidates[0])); i++) {
        char probe[MAX_PATH];
        sprintf(probe, "%s/ascii.tim", candidates[i]);
        DWORD attr = GetFileAttributesA(probe);
        if (attr != INVALID_FILE_ATTRIBUTES && !(attr & FILE_ATTRIBUTE_DIRECTORY)) {
            strcpy(g_assets_root, candidates[i]);
            printf("[DTBE-PC] Assets root: %s\n", g_assets_root);
            return;
        }
    }
    strcpy(g_assets_root, ".");
    printf("[DTBE-PC] WARNING: assets/jp not found, using '.'\n");
}

static void build_pc_path(char *out, const char *game_path) {
    ensure_assets_root();
    const char *p = game_path;
    while (*p == '/' || *p == '\\') p++;

    /* Check local mod overrides first (e.g., SkullGreymon assets in mods/skullgreymon/) */
    char exe_mod[MAX_PATH];
    sprintf(exe_mod, "%smods/skullgreymon", exe_dir());
    const char *mod_roots[] = {
        exe_mod,
        "mods/skullgreymon",
        "../mods/skullgreymon",
        "dtbe_pc/mods/skullgreymon",
        "C:/Users/brayf/OneDrive/Documentos/Gemini/decompiladores/dtbe_pc/mods/skullgreymon",
    };
    extern int pc_mod_skullgreymon; /* src/pc_mods.c */
    for (int m = 0; pc_mod_skullgreymon && m < (int)(sizeof(mod_roots) / sizeof(mod_roots[0])); m++) {
        char modp[MAX_PATH];
        sprintf(modp, "%s/%s", mod_roots[m], p);
        char *msemi = strchr(modp, ';');
        if (msemi) *msemi = '\0';
        DWORD mattr = GetFileAttributesA(modp);
        if (mattr != INVALID_FILE_ATTRIBUTES && !(mattr & FILE_ATTRIBUTE_DIRECTORY)) {
            strcpy(out, modp);
            return;
        }
    }

    sprintf(out, "%s/%s", g_assets_root, p);
    /* Strip ";1" ISO version suffix if present */
    char *semi = strchr(out, ';');
    if (semi) *semi = '\0';
    if (GetFileAttributesA(out) == INVALID_FILE_ATTRIBUTES) {
        /* Fallback to disks/jp (for A.XAP, A.STR) */
        char alt[MAX_PATH];
        const char *pos = NULL;
        for (const char *q = strstr(g_assets_root, "assets"); q; q = strstr(q + 1, "assets")) pos = q;
        if (pos) {
            int prefix_len = (int)(pos - g_assets_root);
            sprintf(alt, "%.*sdisks%s/%s", prefix_len, g_assets_root, pos + 6, p);
            semi = strchr(alt, ';');
            if (semi) *semi = '\0';
            if (GetFileAttributesA(alt) != INVALID_FILE_ATTRIBUTES) {
                strcpy(out, alt);
            }
        }
    }
}

/* Pending async queue (completed on updateCdfs / syncCdfs) */
typedef struct PcAsyncReq {
    int active;
    void *buffer;
    u32 offset;
    u32 size;
    char name[CDFS_NAME_MAX];
    CdfsDoneFunc done;
    s32 user;
} PcAsyncReq;

static PcAsyncReq g_async_q[CDFS_REQUEST_MAX];

u32 getFileSize(char *name) {
    if (!name) return 0;
    if (strstr(name, "a.vfs") || strstr(name, "A.VFS")) return 0;
    char full[MAX_PATH];
    build_pc_path(full, name);
    HANDLE h = CreateFileA(full, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) {
        printf("[DTBE-PC] getFileSize: NOT FOUND '%s' -> '%s'\n", name, full);
        return 0;
    }
    DWORD sz = GetFileSize(h, NULL);
    CloseHandle(h);
    return (u32)sz;
}

s32 loadFileSync(void *buffer, char *name, u32 offset, u32 size) {
    if (!name || !buffer) return 0;
    if (strstr(name, "a.vfs") || strstr(name, "A.VFS")) return 0;
    char full[MAX_PATH];
    build_pc_path(full, name);
    HANDLE h = CreateFileA(full, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) {
        printf("[DTBE-PC] loadFileSync: NOT FOUND '%s' -> '%s'\n", name, full);
        return 0;
    }
    DWORD fsize = GetFileSize(h, NULL);
    if (offset >= fsize) {
        CloseHandle(h);
        return 0;
    }
    if (offset > 0) {
        SetFilePointer(h, (LONG)offset, NULL, FILE_BEGIN);
    }
    DWORD to_read = (size == 0 || offset + size > fsize) ? (fsize - offset) : size;
    DWORD got = 0;
    ReadFile(h, buffer, to_read, &got, NULL);
    CloseHandle(h);
    CDFS.result = (s32)got;
    printf("[DTBE-PC] loadFileSync: '%s' (%lu bytes, off=%lu)\n", name, (unsigned long)got, (unsigned long)offset);
    return (s32)got;
}

s32 queueFileLoad(void *buffer, char *name, u32 offset, u32 size) {
    for (int i = 0; i < CDFS_REQUEST_MAX; i++) {
        if (!g_async_q[i].active) {
            g_async_q[i].active = 1;
            g_async_q[i].buffer = buffer;
            g_async_q[i].offset = offset;
            g_async_q[i].size = size;
            strncpy(g_async_q[i].name, name ? name : "", CDFS_NAME_MAX - 1);
            g_async_q[i].name[CDFS_NAME_MAX - 1] = '\0';
            g_async_q[i].done = CDFS.done;
            g_async_q[i].user = CDFS.user;
            return 0;
        }
    }
    return -1;
}

void updateCdfs(void) {
    for (int i = 0; i < CDFS_REQUEST_MAX; i++) {
        if (g_async_q[i].active) {
            PcAsyncReq req = g_async_q[i];
            g_async_q[i].active = 0;
            s32 got = loadFileSync(req.buffer, req.name, req.offset, req.size);
            if (req.done) {
                req.done(req.buffer, (u32)got, req.name, req.user);
            }
        }
    }
}

s32 syncCdfs(s32 noWait) {
    (void)noWait;
    updateCdfs();
    return 0;
}

CdfsDoneFunc setCdfsDone(CdfsDoneFunc done) {
    CdfsDoneFunc prev = CDFS.done;
    CDFS.done = done;
    return prev;
}

s32 setCdfsUser(s32 user) {
    s32 prev = CDFS.user;
    CDFS.user = user;
    return prev;
}

void setCdfsIdle(void (*idle)(s32 arg), s32 arg) {
    CDFS.idle = idle;
    CDFS.idleArg = arg;
}

void getFullPath(char *dst, char *path) {
    if (!path) { dst[0] = '\0'; return; }
    strcpy(dst, path);
}

void resumeCdfs(void) { CDFS.flags |= CDFS_RUNNING; }
void pauseCdfs(void) { CDFS.flags &= ~CDFS_RUNNING; }
void enableCdfs(void) { CDFS.flags |= CDFS_ENABLED; }
void disableCdfs(void) { CDFS.flags &= ~CDFS_ENABLED; }
void initVfsPool(void) {}
s32 vfsUnmount(Vfs *vfs) { (void)vfs; return 0; }
void loadSectors(void *buffer, DslLOC *loc, u32 offset, u32 size) { (void)buffer; (void)loc; (void)offset; (void)size; }
s32 findFile(CdfsFile *file, char *name) {
    u32 sz = getFileSize(name);
    if (!sz) return 0;
    if (file) {
        memset(file, 0, sizeof(*file));
        file->size = sz;
        file->position.word = 1;
    }
    return 1;
}
s32 findIsoFile(CdfsFile *file, char *name) { return findFile(file, name); }
s32 findMountedFile(CdfsFile *file, char *name) { return findFile(file, name); }
s32 findVfsFile(CdfsFile *file, Vfs *vfs, char *path) { (void)vfs; return findFile(file, path); }
