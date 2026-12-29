/* Native PC Memory Card backend (replaces libmcrd stubs).
 * Persists PS1 save files directly inside ./saves/ next to the executable. */

#define WIN32_LEAN_AND_MEAN
#define RECT WIN32_RECT
#include <windows.h>
#undef RECT
#undef LoadImage

#include <string.h>
#include "common.h"

struct DIRENTRY {
    char name[20];
    long attr;
    long size;
    struct DIRENTRY *next;
    long head;
    char system[4];
};

#include "libmcrd.h"

extern int printf(const char *fmt, ...);
extern int sprintf(char *buf, const char *fmt, ...);

static void (*g_mc_cb)(long, long) = NULL;
static long g_mc_pending_cmd = 0;
static long g_mc_pending_res = 0;
static char g_mc_open_path[MAX_PATH] = "";
static HANDLE g_mc_open_handle = INVALID_HANDLE_VALUE;

static void ensure_saves_dir(void) {
    CreateDirectoryA("saves", NULL);
}

static void build_save_path(char *out, const char *name) {
    ensure_saves_dir();
    /* Sanitize PS1 card filename */
    const char *p = name ? name : "save.bin";
    while (*p == '/' || *p == '\\') p++;
    sprintf(out, "saves/%s", p);
}

static void queue_mc_event(long cmd, long res) {
    g_mc_pending_cmd = cmd;
    g_mc_pending_res = res;
}

void pc_memcard_tick(void) {
    if (g_mc_pending_cmd && g_mc_cb) {
        long cmd = g_mc_pending_cmd;
        long res = g_mc_pending_res;
        g_mc_pending_cmd = 0;
        g_mc_cb(cmd, res);
    }
}

void MemCardInit(long val) {
    (void)val;
    ensure_saves_dir();
}

void MemCardStart(void) {
    ensure_saves_dir();
}

void MemCardStop(void) {
    g_mc_pending_cmd = 0;
    if (g_mc_open_handle != INVALID_HANDLE_VALUE) {
        CloseHandle(g_mc_open_handle);
        g_mc_open_handle = INVALID_HANDLE_VALUE;
    }
}

MemCB MemCardCallback(MemCB func) {
    MemCB prev = g_mc_cb;
    g_mc_cb = func;
    return prev;
}

long MemCardExist(long chan) {
    if (chan == 0) {
        queue_mc_event(McFuncExist, McErrNone);
    } else {
        queue_mc_event(McFuncExist, McErrCardNotExist);
    }
    return 1;
}

long MemCardAccept(long chan) {
    if (chan == 0) {
        queue_mc_event(McFuncAccept, McErrNone);
    } else {
        queue_mc_event(McFuncAccept, McErrCardNotExist);
    }
    return 1;
}

long MemCardFormat(long chan) {
    (void)chan;
    ensure_saves_dir();
    return McErrNone;
}

long MemCardOpen(long chan, char *file, long flag) {
    (void)chan;
    (void)flag;
    if (g_mc_open_handle != INVALID_HANDLE_VALUE) {
        CloseHandle(g_mc_open_handle);
        g_mc_open_handle = INVALID_HANDLE_VALUE;
    }
    build_save_path(g_mc_open_path, file);
    g_mc_open_handle = CreateFileA(
        g_mc_open_path, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ,
        NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (g_mc_open_handle == INVALID_HANDLE_VALUE) {
        return McErrFileNotExist;
    }
    return McErrNone;
}

void MemCardClose(void) {
    if (g_mc_open_handle != INVALID_HANDLE_VALUE) {
        CloseHandle(g_mc_open_handle);
        g_mc_open_handle = INVALID_HANDLE_VALUE;
    }
}

long MemCardCreateFile(long chan, char *file, long blocks) {
    (void)chan;
    char path[MAX_PATH];
    build_save_path(path, file);
    HANDLE h = CreateFileA(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) {
        return McErrBlockFull;
    }
    /* Pre-allocate PS1 blocks (8192 bytes per block) */
    DWORD total = (DWORD)(blocks > 0 ? blocks * 8192 : 8192);
    u8 zeros[1024];
    memset(zeros, 0, sizeof(zeros));
    DWORD left = total;
    while (left > 0) {
        DWORD chunk = left > sizeof(zeros) ? sizeof(zeros) : left;
        DWORD wr = 0;
        WriteFile(h, zeros, chunk, &wr, NULL);
        left -= chunk;
    }
    CloseHandle(h);
    printf("[DTBE-PC] MemCard created save file: %s (%ld blocks)\n", path, blocks);
    return McErrNone;
}

long MemCardReadFile(long chan, char *file, unsigned long *adr, long ofs, long bytes) {
    if (chan != 0 || !adr) {
        queue_mc_event(McFuncReadFile, McErrCardNotExist);
        return 1;
    }
    char path[MAX_PATH];
    build_save_path(path, file);
    HANDLE h = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) {
        queue_mc_event(McFuncReadFile, McErrFileNotExist);
        return 1;
    }
    if (ofs > 0) SetFilePointer(h, ofs, NULL, FILE_BEGIN);
    DWORD got = 0;
    ReadFile(h, adr, (DWORD)bytes, &got, NULL);
    CloseHandle(h);
    printf("[DTBE-PC] MemCard loaded %lu bytes from %s\n", (unsigned long)got, path);
    queue_mc_event(McFuncReadFile, McErrNone);
    return 1;
}

long MemCardWriteData(unsigned long *adr, long ofs, long bytes) {
    if (g_mc_open_handle == INVALID_HANDLE_VALUE || !adr) {
        queue_mc_event(McFuncWriteData, McErrFileNotExist);
        return 1;
    }
    SetFilePointer(g_mc_open_handle, ofs, NULL, FILE_BEGIN);
    DWORD wr = 0;
    WriteFile(g_mc_open_handle, adr, (DWORD)bytes, &wr, NULL);
    FlushFileBuffers(g_mc_open_handle);
    printf("[DTBE-PC] MemCard saved %lu bytes to %s\n", (unsigned long)wr, g_mc_open_path);
    queue_mc_event(McFuncWriteData, McErrNone);
    return 1;
}

long MemCardGetDirentry(long chan, char *name, struct DIRENTRY *pdir, long *files, long ofs, long max) {
    if (files) *files = 0;
    if (chan != 0) return McErrCardNotExist;
    ensure_saves_dir();

    char pattern[MAX_PATH];
    if (!name || name[0] == '\0' || strcmp(name, "*") == 0) {
        strcpy(pattern, "saves/*");
    } else {
        build_save_path(pattern, name);
    }

    WIN32_FIND_DATAA fd;
    HANDLE hf = FindFirstFileA(pattern, &fd);
    if (hf == INVALID_HANDLE_VALUE) {
        return McErrNone;
    }

    long idx = 0;
    long count = 0;
    do {
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        if (idx >= ofs && count < max && pdir) {
            memset(&pdir[count], 0, sizeof(struct DIRENTRY));
            strncpy(pdir[count].name, fd.cFileName, sizeof(pdir[count].name) - 1);
            pdir[count].size = (long)fd.nFileSizeLow;
            count++;
        }
        idx++;
    } while (FindNextFileA(hf, &fd));
    FindClose(hf);

    if (files) *files = count;
    return McErrNone;
}
