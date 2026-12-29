/* Minimal remaining PsyQ stubs (kernel, GTE math helpers, CD/DS drive stubs, MDEC).
 * GPU/VSync/Pad -> pc_video.c | TMD 3D -> pc_tmd.c | CDFS -> pc_cdfs.c
 * SPU/VAB Audio -> pc_audio.c | MemCard -> pc_memcard.c */

#include "common.h"
#include "psyq.h"
#include "gte.h"
#include <math.h>
#include <string.h>

void func_8003DF08(void) {}
void func_80046D50(void) {}

/* Missing rodata/data fallbacks */
u8 D_80010874[64];
u8 D_800108B4[64];
u8 PAUSE_JOIN[64];

/* ---- Kernel / libapi ---- */
int ResetCallback(void) { return 0; }
int StopCallback(void) { return 0; }
void FlushCache(void) {}
void SetConf(unsigned long ev, unsigned long tcb, unsigned long sp) { (void)ev; (void)tcb; (void)sp; }
long LoadExec(char *name, unsigned long s_addr, unsigned long s_size) { (void)name; (void)s_addr; (void)s_size; return 0; }
static u8 g_pc_krom_glyph[32];
long Krom2RawAdd(unsigned long sjiscode) { (void)sjiscode; return (long)(uintptr_t)g_pc_krom_glyph; }
void _96_init(void) {}

/* ---- libgte ---- */
void InitGeom(void) { pc_gte_init(); }
VECTOR *ApplyMatrix(MATRIX *m, SVECTOR *v0, VECTOR *v1) {
    v1->vx = (s32)(((s64)m->m[0][0] * v0->vx + (s64)m->m[0][1] * v0->vy + (s64)m->m[0][2] * v0->vz) >> 12);
    v1->vy = (s32)(((s64)m->m[1][0] * v0->vx + (s64)m->m[1][1] * v0->vy + (s64)m->m[1][2] * v0->vz) >> 12);
    v1->vz = (s32)(((s64)m->m[2][0] * v0->vx + (s64)m->m[2][1] * v0->vy + (s64)m->m[2][2] * v0->vz) >> 12);
    return v1;
}
MATRIX *TransposeMatrix(MATRIX *m0, MATRIX *m1) {
    MATRIX tmp = *m0;
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++)
            m1->m[i][j] = tmp.m[j][i];
    return m1;
}
long VectorNormal(VECTOR *v0, VECTOR *v1) {
    double len = sqrt((double)v0->vx * v0->vx + (double)v0->vy * v0->vy + (double)v0->vz * v0->vz);
    if (len < 1e-6) { v1->vx = v1->vy = v1->vz = 0; return 0; }
    v1->vx = (s32)(v0->vx * 4096.0 / len);
    v1->vy = (s32)(v0->vy * 4096.0 / len);
    v1->vz = (s32)(v0->vz * 4096.0 / len);
    return (long)len;
}
long RotTransPers(SVECTOR *v0, long *sxy, long *p, long *flag) {
    pc_gte_ldv0(v0);
    pc_gte_rtps();
    if (sxy) *sxy = (long)g_pc_gte.sxy[2];
    if (p) *p = g_pc_gte.ir[0];
    if (flag) *flag = (long)g_pc_gte.flag;
    return g_pc_gte.sz[3] >> 2;
}
long SquareRoot0(long a) { return a > 0 ? (long)sqrt((double)a) : 0; }
long SquareRoot12(long a) { return a > 0 ? (long)(sqrt((double)a) * 64.0) : 0; }
long ratan2(long y, long x) {
    double ang = atan2((double)y, (double)x);
    return (long)(ang * (2048.0 / 3.14159265358979323846));
}

/* ---- libds / libcd / streaming ---- */
int DsInit(void) { return 1; }
int DsReset(void) { return 1; }
int DsSystemStatus(void) { return 0; }
int DsCommand(u_char com, u_char *param, void (*cb)(u_char, u_char *), int count) { (void)com; (void)param; (void)cb; (void)count; return 0; }
int DsPacket(u_char mode, DslLOC *pos, u_char com, void (*cb)(u_char, u_char *), int count) { (void)mode; (void)pos; (void)com; (void)cb; (void)count; return 0; }
void *DsDataCallback(void (*func)()) { (void)func; return NULL; }
void (*DsReadyCallback(void (*func)(u_char, u_char *)))(u_char, u_char *) { (void)func; return NULL; }
int DsStartReadySystem(DslRCB func, int max) { (void)func; (void)max; return 0; }
void DsEndReadySystem(void) {}
void DsFlush(void) {}
int DsGetSector(void *madr, int size) { (void)madr; (void)size; return 1; }
DslLOC *DsIntToPos(int i, DslLOC *p) { if (p) memset(p, 0, sizeof(*p)); (void)i; return p; }
int DsPosToInt(DslLOC *p) { (void)p; return 0; }
int DsRead2(DslLOC *pos, int mode) { (void)pos; (void)mode; return 0; }
DslFILE *DsSearchFile(DslFILE *fp, char *name) { (void)fp; (void)name; return NULL; }
int CdMix(CdlATV *vol) { (void)vol; return 1; }
void StCdInterrupt(void) {}
void StSetRing(u_long *ring_addr, u_long ring_size) { (void)ring_addr; (void)ring_size; }
void StUnSetRing(void) {}
u_long StFreeRing(u_long *base) { (void)base; return 0; }
void StSetStream(u_long mode, u_long start_frame, u_long end_frame, void (*func1)(), void (*func2)()) {
    (void)mode; (void)start_frame; (void)end_frame; (void)func1; (void)func2;
}
int StGetBackloc(CdlLOC *loc) { (void)loc; return 0; }
u_long StGetNext(u_long **addr, u_long **header) { (void)addr; (void)header; return 1; }

/* ---- libpress (MDEC) ---- */
void DecDCTReset(int mode) { (void)mode; }
void DecDCTin(u_long *buf, int mode) { (void)buf; (void)mode; }
void DecDCTout(u_long *buf, int size) { (void)buf; (void)size; }
void (*DecDCToutCallback(void (*func)(void)))(void) { (void)func; return NULL; }
int DecDCTvlc2(u_long *bs, u_long *buf, void *table) { (void)bs; (void)buf; (void)table; return 0; }
void DecDCTvlcBuild(u_short *table) { (void)table; }
