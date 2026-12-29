/* Game data extraction from the user's own disc image: the same as dtbe_decomp's tools/extract_disc.py (only the
 * three files the port reads) followed by tools/unpack_vfs.py. Paths are UTF-8. */

#include <ctype.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "extract.h"
#include "inflate.h"

#ifdef _WIN32
#include <windows.h>
#include <direct.h>
static FILE *u8_fopen(const char *path, const char *mode) {
    wchar_t wp[1024], wm[8];
    MultiByteToWideChar(CP_UTF8, 0, path, -1, wp, 1024);
    MultiByteToWideChar(CP_UTF8, 0, mode, -1, wm, 8);
    return _wfopen(wp, wm);
}
static void u8_mkdir(const char *path) {
    wchar_t wp[1024];
    MultiByteToWideChar(CP_UTF8, 0, path, -1, wp, 1024);
    _wmkdir(wp);
}
#define fseek64 _fseeki64
#define PATH_SEP '\\'
#else
#include <sys/stat.h>
#define u8_fopen fopen
static void u8_mkdir(const char *path) { mkdir(path, 0777); }
#define fseek64 fseeko
#define PATH_SEP '/'
#endif

#define ISO_SECTOR 2048

typedef struct {
    FILE *f;
    int raw_size;   /* bytes per sector in the image: 2352 or 2048 */
    int user_data;  /* offset of the 2048 user bytes in a sector */
    char *error;
    int error_size;
    ExtractProgress progress;
    void *user;
} Disc;

static int fail(Disc *d, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(d->error, d->error_size, fmt, ap);
    va_end(ap);
    return -1;
}

static int read_sector(Disc *d, uint32_t lba, unsigned char *out) {
    if (fseek64(d->f, (int64_t)lba * d->raw_size + d->user_data, SEEK_SET) != 0) return -1;
    return fread(out, 1, ISO_SECTOR, d->f) == ISO_SECTOR ? 0 : -1;
}

static uint32_t le32(const unsigned char *p) {
    return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24);
}

/* mkdir -p of the directory part of path */
static void make_parents(const char *path) {
    char tmp[1024];
    size_t i, n = strlen(path);
    if (n >= sizeof(tmp)) return;
    memcpy(tmp, path, n + 1);
    for (i = 1; i < n; i++) {
        if (tmp[i] == '/' || tmp[i] == '\\') {
            char c = tmp[i];
            if (i == 2 && tmp[1] == ':') continue;
            tmp[i] = 0;
            u8_mkdir(tmp);
            tmp[i] = c;
        }
    }
}

static void join(char *out, size_t size, const char *a, const char *b) {
    size_t n = strlen(a);
    snprintf(out, size, "%s%s%s", a, (n && (a[n - 1] == '/' || a[n - 1] == '\\')) ? "" : "/", b);
#ifdef _WIN32
    for (char *p = out; *p; p++)
        if (*p == '/') *p = PATH_SEP;
#endif
}

/* The image's data file: a .cue names it in its first FILE line, relative to the .cue's folder. */
static int resolve_image(const char *path, char *bin, size_t size, char *error, int error_size) {
    size_t n = strlen(path);
    if (n > 4 && (path[n - 4] == '.') && tolower(path[n - 3]) == 'c' && tolower(path[n - 2]) == 'u' &&
        tolower(path[n - 1]) == 'e') {
        FILE *f = u8_fopen(path, "rb");
        char line[1024];
        if (!f) return snprintf(error, error_size, "No se puede abrir el .cue:\n%s", path), -1;
        while (fgets(line, sizeof(line), f)) {
            char *p = line;
            while (*p == ' ' || *p == '\t' || *p == '\xEF' || *p == '\xBB' || *p == '\xBF') p++;
            if (strncmp(p, "FILE", 4) == 0 || strncmp(p, "file", 4) == 0) {
                char name[1024];
                char *q = p + 4, *e;
                while (*q == ' ' || *q == '\t') q++;
                if (*q == '"') {
                    q++;
                    e = strchr(q, '"');
                } else {
                    e = q;
                    while (*e && *e != ' ' && *e != '\t') e++;
                }
                if (!e) break;
                snprintf(name, sizeof(name), "%.*s", (int)(e - q), q);
                fclose(f);
                if (name[0] == '/' || name[0] == '\\' || (name[0] && name[1] == ':')) {
                    snprintf(bin, size, "%s", name);
                } else {
                    char dir[1024];
                    snprintf(dir, sizeof(dir), "%s", path);
                    char *slash = NULL;
                    for (char *c = dir; *c; c++)
                        if (*c == '/' || *c == '\\') slash = c;
                    if (slash) {
                        slash[1] = 0;
                        snprintf(bin, size, "%s%s", dir, name);
                    } else {
                        snprintf(bin, size, "%s", name);
                    }
                }
                return 0;
            }
        }
        fclose(f);
        return snprintf(error, error_size, "El .cue no tiene ninguna linea FILE:\n%s", path), -1;
    }
    snprintf(bin, size, "%s", path);
    return 0;
}

/* Sector layout: find the ISO9660 volume descriptor at sector 16 under each known layout. */
static int detect_layout(Disc *d) {
    static const int layouts[][2] = {{2352, 24}, {2352, 16}, {2048, 0}};
    unsigned char s[ISO_SECTOR];
    for (int i = 0; i < 3; i++) {
        d->raw_size = layouts[i][0];
        d->user_data = layouts[i][1];
        if (read_sector(d, 16, s) == 0 && s[0] == 1 && memcmp(s + 1, "CD001", 5) == 0) return 0;
    }
    return fail(d, "El archivo no parece una imagen de CD de PlayStation (no se encontro el sistema ISO9660).\n"
                   "Elige el .cue o el .bin del juego.");
}

typedef struct {
    uint32_t lba, size;
} DiscFile;

/* Root directory entries the port needs */
static int find_root_files(Disc *d, const char **names, DiscFile *found, int count, int *is_us) {
    unsigned char pvd[ISO_SECTOR], s[ISO_SECTOR];
    if (read_sector(d, 16, pvd)) return fail(d, "No se pudo leer el disco.");
    const unsigned char *root = pvd + 156;
    uint32_t lba = le32(root + 2), size = le32(root + 10);
    *is_us = 0;
    for (int i = 0; i < count; i++) found[i].lba = found[i].size = 0;
    for (uint32_t off = 0; off < size; off += ISO_SECTOR) {
        if (read_sector(d, lba + off / ISO_SECTOR, s)) return fail(d, "No se pudo leer el directorio del disco.");
        int j = 0;
        while (j < ISO_SECTOR) {
            int len = s[j];
            if (len == 0 || j + len > ISO_SECTOR) break;
            int name_len = s[j + 32];
            char name[64];
            snprintf(name, sizeof(name), "%.*s", name_len, (const char *)s + j + 33);
            char *semi = strchr(name, ';');
            if (semi) *semi = 0;
            if (strcmp(name, "SLUS_014.04") == 0) *is_us = 1;
            for (int k = 0; k < count; k++) {
                if (strcmp(name, names[k]) == 0) {
                    found[k].lba = le32(s + j + 2);
                    found[k].size = le32(s + j + 10);
                }
            }
            j += len;
        }
    }
    return 0;
}

static int copy_file(Disc *d, const DiscFile *file, const char *dest, int pct_from, int pct_to, const char *label) {
    unsigned char s[ISO_SECTOR];
    FILE *w;
    uint32_t sectors = (file->size + ISO_SECTOR - 1) / ISO_SECTOR, left = file->size;
    make_parents(dest);
    w = u8_fopen(dest, "wb");
    if (!w) return fail(d, "No se puede escribir:\n%s", dest);
    for (uint32_t i = 0; i < sectors; i++) {
        uint32_t n = left < ISO_SECTOR ? left : ISO_SECTOR;
        if (read_sector(d, file->lba + i, s)) {
            fclose(w);
            return fail(d, "Error leyendo %s (sector %u). La imagen esta incompleta?", label, file->lba + i);
        }
        if (fwrite(s, 1, n, w) != n) {
            fclose(w);
            return fail(d, "Error escribiendo %s (disco lleno?)", dest);
        }
        left -= n;
        if (d->progress && (i & 1023) == 0) {
            char msg[128];
            snprintf(msg, sizeof(msg), "Copiando %s... %u%%", label, (unsigned)((uint64_t)i * 100 / sectors));
            d->progress(d->user, pct_from + (int)((int64_t)(pct_to - pct_from) * i / sectors), msg);
        }
    }
    fclose(w);
    return 0;
}

static unsigned char *read_whole(Disc *d, const DiscFile *file) {
    unsigned char *buf = (unsigned char *)malloc(((size_t)file->size + ISO_SECTOR - 1) / ISO_SECTOR * ISO_SECTOR);
    if (!buf) return NULL;
    for (uint32_t i = 0; i * ISO_SECTOR < file->size; i++) {
        if (read_sector(d, file->lba + i, buf + (size_t)i * ISO_SECTOR)) {
            free(buf);
            return NULL;
        }
    }
    return buf;
}

/* A.VFS (see dtbe_decomp's tools/unpack_vfs.py for the format) */
typedef struct {
    uint32_t at;
    int32_t size;
    uint16_t name_offset, flags;
} VfsEntry;

#define VFS_DIRECTORY 0x800
#define VFS_OFFSET_MASK 0x7FF

static int unpack_vfs(Disc *d, const unsigned char *data, size_t data_len, const char *out) {
    if (data_len < 16 || memcmp(data, "VFS2", 4) != 0) return fail(d, "A.VFS no es un archivo VFS2 valido.");
    uint32_t count = le32(data + 4), data_sector = le32(data + 8);
    if (count == 0 || count > 100000 || (size_t)data_sector * ISO_SECTOR > data_len)
        return fail(d, "A.VFS tiene una cabecera invalida.");

    size_t cap = (size_t)count * 12 + 65536;
    unsigned char *table = NULL;
    long table_len = -1;
    while (table_len < 0 && cap < (64u << 20)) {
        free(table);
        table = (unsigned char *)malloc(cap);
        table_len = zlib_inflate(data + ISO_SECTOR, (size_t)(data_sector - 1) * ISO_SECTOR, table, cap);
        cap *= 4;
    }
    if (table_len < (long)(count * 12)) {
        free(table);
        return fail(d, "No se pudo descomprimir la tabla de A.VFS.");
    }
    VfsEntry *entries = (VfsEntry *)malloc(count * sizeof(VfsEntry));
    for (uint32_t i = 0; i < count; i++) {
        const unsigned char *e = table + i * 12;
        entries[i].at = le32(e);
        entries[i].size = (int32_t)le32(e + 4);
        entries[i].name_offset = (uint16_t)(e[8] | (e[9] << 8));
        entries[i].flags = (uint16_t)(e[10] | (e[11] << 8));
    }
    const char *names = (const char *)table + count * 12;
    size_t names_len = (size_t)table_len - count * 12;

    /* the directories still to walk: first entry, entry count, output path */
    typedef struct {
        uint32_t first;
        int32_t size;
        char path[512];
    } Pending;
    Pending *stack = (Pending *)malloc(sizeof(Pending) * 256);
    int top = 0, files = 0, rc = 0;
    stack[top].first = entries[0].at / 12;
    stack[top].size = entries[0].size;
    snprintf(stack[top].path, sizeof(stack[top].path), "%s", out);
    top++;
    size_t inflate_cap = 1u << 20;
    unsigned char *inflated = (unsigned char *)malloc(inflate_cap);

    while (top > 0 && rc == 0) {
        Pending cur = stack[--top];
        for (int32_t k = 0; k < cur.size && rc == 0; k++) {
            uint32_t idx = cur.first + (uint32_t)k;
            if (idx >= count) {
                rc = fail(d, "A.VFS: tabla corrupta.");
                break;
            }
            const VfsEntry *e = &entries[idx];
            if (e->name_offset >= names_len) {
                rc = fail(d, "A.VFS: nombre fuera de la tabla.");
                break;
            }
            const char *name = names + e->name_offset;
            if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0) continue;
            char dest[1024];
            join(dest, sizeof(dest), cur.path, name);
            if (e->flags & VFS_DIRECTORY) {
                if (top >= 256) {
                    rc = fail(d, "A.VFS: demasiados directorios.");
                    break;
                }
                stack[top].first = e->at / 12;
                stack[top].size = e->size;
                snprintf(stack[top].path, sizeof(stack[top].path), "%s", dest);
                top++;
                continue;
            }
            size_t start = ((size_t)data_sector + e->at) * ISO_SECTOR + (e->flags & VFS_OFFSET_MASK);
            if (e->size < 0 || start + (size_t)e->size > data_len) {
                rc = fail(d, "A.VFS: el archivo %s queda fuera del archivo.", name);
                break;
            }
            const unsigned char *body = data + start;
            size_t body_len = (size_t)e->size;
            if (body_len >= 8 && memcmp(body, "ZP00", 4) == 0) {
                size_t want = le32(body + 4);
                if (want > inflate_cap) {
                    free(inflated);
                    inflate_cap = want + 16;
                    inflated = (unsigned char *)malloc(inflate_cap);
                }
                long got = zlib_inflate(body + 8, body_len - 8, inflated, inflate_cap);
                if (got != (long)want) {
                    rc = fail(d, "A.VFS: no se pudo descomprimir %s.", dest);
                    break;
                }
                body = inflated;
                body_len = want;
            }
            make_parents(dest);
            FILE *w = u8_fopen(dest, "wb");
            if (!w || fwrite(body, 1, body_len, w) != body_len) {
                if (w) fclose(w);
                rc = fail(d, "No se puede escribir:\n%s", dest);
                break;
            }
            fclose(w);
            files++;
            if (d->progress && (files % 16) == 0) {
                char msg[128];
                snprintf(msg, sizeof(msg), "Descomprimiendo datos del juego... %d archivos", files);
                d->progress(d->user, 10 + (files * 15 / 1150 > 15 ? 15 : files * 15 / 1150), msg);
            }
        }
    }
    free(inflated);
    free(stack);
    free(entries);
    free(table);
    if (rc == 0 && files == 0) return fail(d, "A.VFS no contiene archivos.");
    return rc;
}

int extract_game(const char *image_path, const char *out_dir, ExtractProgress progress, void *user, char *error,
                 int error_size) {
    static const char *names[3] = {"A.VFS", "A.XAP", "A.STR"};
    char bin[1024], path[1024];
    DiscFile files[3];
    int is_us;
    Disc d;
    memset(&d, 0, sizeof(d));
    d.error = error;
    d.error_size = error_size;
    d.progress = progress;
    d.user = user;
    error[0] = 0;

    if (resolve_image(image_path, bin, sizeof(bin), error, error_size)) return -1;
    d.f = u8_fopen(bin, "rb");
    if (!d.f) return fail(&d, "No se puede abrir la imagen del disco:\n%s\n\n(El .bin debe estar junto al .cue.)", bin);
    if (progress) progress(user, 0, "Leyendo el disco...");
    if (detect_layout(&d) || find_root_files(&d, names, files, 3, &is_us)) goto bad;
    if (!is_us) {
        fail(&d, "Esta imagen no es Digimon Rumble Arena (USA, SLUS-01404).\n"
                 "El port solo funciona con la version americana.");
        goto bad;
    }
    for (int i = 0; i < 3; i++) {
        if (files[i].size == 0) {
            fail(&d, "Falta %s en el disco. La imagen esta incompleta?", names[i]);
            goto bad;
        }
    }

    {
        unsigned char *vfs = read_whole(&d, &files[0]);
        if (!vfs) {
            fail(&d, "No se pudo leer A.VFS del disco.");
            goto bad;
        }
        if (progress) progress(user, 5, "Descomprimiendo datos del juego...");
        join(path, sizeof(path), out_dir, "assets/us");
        make_parents(path);
        u8_mkdir(path);
        int rc = unpack_vfs(&d, vfs, files[0].size, path);
        free(vfs);
        if (rc) goto bad;
    }
    join(path, sizeof(path), out_dir, "disks/us/A.STR");
    if (copy_file(&d, &files[2], path, 25, 40, "videos (A.STR)")) goto bad;
    join(path, sizeof(path), out_dir, "disks/us/A.XAP");
    if (copy_file(&d, &files[1], path, 40, 99, "musica (A.XAP)")) goto bad;

    fclose(d.f);
    if (progress) progress(user, 100, "Listo.");
    return 0;
bad:
    fclose(d.f);
    return -1;
}
