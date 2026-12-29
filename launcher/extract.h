/* Game data extraction from the user's own disc image (.cue/.bin, .iso). */
#ifndef DRA_EXTRACT_H
#define DRA_EXTRACT_H

typedef void (*ExtractProgress)(void *user, int percent, const char *message);

/* Reads the disc image at image_path (a .cue, a raw .bin or a 2048-byte .iso) and writes, under out_dir:
 *   disks/us/A.XAP, disks/us/A.STR   (the XA music and the FMVs, as 2048-byte sectors)
 *   assets/us/...                    (A.VFS unpacked and inflated, as tools/unpack_vfs.py does)
 * Returns 0 on success; else writes the reason to error (error_size bytes). */
int extract_game(const char *image_path, const char *out_dir, ExtractProgress progress, void *user,
                 char *error, int error_size);

#endif
