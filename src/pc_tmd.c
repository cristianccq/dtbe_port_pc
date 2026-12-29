/* Native PC implementation of PsyQ libgs GsTMDfast* 3D TMD packet builders.
 * Projects 3D vertices via pc_gte, computes directional+ambient lighting, and emits
 * standard PS1 GPU packets into the Ordering Table for pc_video.c to rasterize. */

#include "common.h"
#include "psyq.h"
#include "libgs.h"
#include "gte.h"
#include <string.h>

static inline u8 clamp_u8(int v) {
    if (v < 0) return 0;
    if (v > 255) return 255;
    return (u8)v;
}

static void gte_light_color(const SVECTOR *n, u8 mr, u8 mg, u8 mb, u8 *out_r, u8 *out_g, u8 *out_b) {
    /* L = LLM * normal (4.12) */
    int l0 = (int)(((s64)g_pc_gte.llm[0][0] * n->vx + (s64)g_pc_gte.llm[0][1] * n->vy + (s64)g_pc_gte.llm[0][2] * n->vz) >> 12);
    int l1 = (int)(((s64)g_pc_gte.llm[1][0] * n->vx + (s64)g_pc_gte.llm[1][1] * n->vy + (s64)g_pc_gte.llm[1][2] * n->vz) >> 12);
    int l2 = (int)(((s64)g_pc_gte.llm[2][0] * n->vx + (s64)g_pc_gte.llm[2][1] * n->vy + (s64)g_pc_gte.llm[2][2] * n->vz) >> 12);
    if (l0 < 0) l0 = 0;
    if (l1 < 0) l1 = 0;
    if (l2 < 0) l2 = 0;

    /* C = BK + LCM * L (4.12) */
    int cr = (g_pc_gte.rbk >> 4) + (int)(((s64)g_pc_gte.lcm[0][0] * l0 + (s64)g_pc_gte.lcm[0][1] * l1 + (s64)g_pc_gte.lcm[0][2] * l2) >> 12);
    int cg = (g_pc_gte.gbk >> 4) + (int)(((s64)g_pc_gte.lcm[1][0] * l0 + (s64)g_pc_gte.lcm[1][1] * l1 + (s64)g_pc_gte.lcm[1][2] * l2) >> 12);
    int cb = (g_pc_gte.bbk >> 4) + (int)(((s64)g_pc_gte.lcm[2][0] * l0 + (s64)g_pc_gte.lcm[2][1] * l1 + (s64)g_pc_gte.lcm[2][2] * l2) >> 12);
    if (cr < 0) cr = 0;
    if (cg < 0) cg = 0;
    if (cb < 0) cb = 0;

    /* Fallback if lighting wasn't initialized yet */
    if (cr == 0 && cg == 0 && cb == 0 &&
        g_pc_gte.rbk == 0 && g_pc_gte.gbk == 0 && g_pc_gte.bbk == 0 &&
        g_pc_gte.llm[0][0] == 0 && g_pc_gte.llm[0][1] == 0 && g_pc_gte.llm[0][2] == 0) {
        *out_r = mr; *out_g = mg; *out_b = mb;
        return;
    }

    *out_r = clamp_u8((mr * cr) >> 12);
    *out_g = clamp_u8((mg * cg) >> 12);
    *out_b = clamp_u8((mb * cb) >> 12);
}

static inline int project_tri(const SVECTOR *v0, const SVECTOR *v1, const SVECTOR *v2, int dbl,
                              s16 *sx, s16 *sy, int *out_z) {
    g_pc_gte.v[0] = *v0;
    g_pc_gte.v[1] = *v1;
    g_pc_gte.v[2] = *v2;
    pc_gte_rtpt();
    if ((g_pc_gte.sz[1] == 0 && g_pc_gte.sz[2] == 0 && g_pc_gte.sz[3] == 0)) return 0;
    if (!dbl) {
        pc_gte_nclip();
        if (g_pc_gte.mac[0] <= 0) return 0;
    }
    sx[0] = (s16)(g_pc_gte.sxy[0] & 0xFFFF); sy[0] = (s16)(g_pc_gte.sxy[0] >> 16);
    sx[1] = (s16)(g_pc_gte.sxy[1] & 0xFFFF); sy[1] = (s16)(g_pc_gte.sxy[1] >> 16);
    sx[2] = (s16)(g_pc_gte.sxy[2] & 0xFFFF); sy[2] = (s16)(g_pc_gte.sxy[2] >> 16);
    *out_z = (g_pc_gte.sz[1] + g_pc_gte.sz[2] + g_pc_gte.sz[3]) / 3;
    return 1;
}

static inline int project_quad(const SVECTOR *v0, const SVECTOR *v1, const SVECTOR *v2, const SVECTOR *v3, int dbl,
                               s16 *sx, s16 *sy, int *out_z) {
    g_pc_gte.v[0] = *v0;
    g_pc_gte.v[1] = *v1;
    g_pc_gte.v[2] = *v2;
    pc_gte_rtpt();
    if (!dbl) {
        pc_gte_nclip();
        if (g_pc_gte.mac[0] <= 0) return 0;
    }
    sx[0] = (s16)(g_pc_gte.sxy[0] & 0xFFFF); sy[0] = (s16)(g_pc_gte.sxy[0] >> 16);
    sx[1] = (s16)(g_pc_gte.sxy[1] & 0xFFFF); sy[1] = (s16)(g_pc_gte.sxy[1] >> 16);
    sx[2] = (s16)(g_pc_gte.sxy[2] & 0xFFFF); sy[2] = (s16)(g_pc_gte.sxy[2] >> 16);
    g_pc_gte.v[0] = *v3;
    pc_gte_rtps();
    sx[3] = (s16)(g_pc_gte.sxy[2] & 0xFFFF); sy[3] = (s16)(g_pc_gte.sxy[2] >> 16);
    if (g_pc_gte.sz[0] == 0 && g_pc_gte.sz[1] == 0 && g_pc_gte.sz[2] == 0 && g_pc_gte.sz[3] == 0) return 0;
    *out_z = (g_pc_gte.sz[0] + g_pc_gte.sz[1] + g_pc_gte.sz[2] + g_pc_gte.sz[3]) >> 2;
    return 1;
}

static inline u_long *ot_slot(GsOT *ot, int z, int shift) {
    int max_idx = (1 << ot->length) - 1;
    int idx = (z >> shift) + ot->offset;
    if (idx < 0) idx = 0;
    if (idx > max_idx) idx = max_idx;
    return (u_long *)&ot->org[idx];
}

/* 1. Flat lit triangle (size 0x10): hdr(4), rgb+mode(4), n0(2), v0(2), v1(2), v2(2) */
u_long *GsTMDfastF3L(u_long *op, u_long *vp, u_long *np, u_long *pk, int n, int shift, GsOT *ot) {
    const SVECTOR *verts = (const SVECTOR *)vp;
    const SVECTOR *norms = (const SVECTOR *)np;
    u8 *p = (u8 *)op;
    POLY_F3 *poly = (POLY_F3 *)pk;

    for (int i = 0; i < n; i++, p += 0x10) {
        u32 hdr = *(const u32 *)p;
        int dbl = (hdr >> 17) & 1;
        int semi = (hdr >> 25) & 1;
        u8 r = p[4], g = p[5], b = p[6];
        u16 n0 = *(const u16 *)(p + 8);
        u16 v0 = *(const u16 *)(p + 10);
        u16 v1 = *(const u16 *)(p + 12);
        u16 v2 = *(const u16 *)(p + 14);
        s16 sx[3], sy[3]; int z;
        if (!project_tri(&verts[v0], &verts[v1], &verts[v2], dbl, sx, sy, &z)) continue;
        setPolyF3(poly);
        SetSemiTrans(poly, semi);
        gte_light_color(&norms[n0], r, g, b, &poly->r0, &poly->g0, &poly->b0);
        poly->x0 = sx[0]; poly->y0 = sy[0];
        poly->x1 = sx[1]; poly->y1 = sy[1];
        poly->x2 = sx[2]; poly->y2 = sy[2];
        AddPrim(ot_slot(ot, z, shift), poly);
        poly++;
    }
    return (u_long *)poly;
}

/* 2. Flat lit quad (size 0x14): hdr(4), rgb+mode(4), n0(2), v0(2), v1(2), v2(2), v3(2), pad(2) */
u_long *GsTMDfastF4L(u_long *op, u_long *vp, u_long *np, u_long *pk, int n, int shift, GsOT *ot) {
    const SVECTOR *verts = (const SVECTOR *)vp;
    const SVECTOR *norms = (const SVECTOR *)np;
    u8 *p = (u8 *)op;
    POLY_F4 *poly = (POLY_F4 *)pk;

    for (int i = 0; i < n; i++, p += 0x14) {
        u32 hdr = *(const u32 *)p;
        int dbl = (hdr >> 17) & 1;
        int semi = (hdr >> 25) & 1;
        u8 r = p[4], g = p[5], b = p[6];
        u16 n0 = *(const u16 *)(p + 8);
        u16 v0 = *(const u16 *)(p + 10);
        u16 v1 = *(const u16 *)(p + 12);
        u16 v2 = *(const u16 *)(p + 14);
        u16 v3 = *(const u16 *)(p + 16);
        s16 sx[4], sy[4]; int z;
        if (!project_quad(&verts[v0], &verts[v1], &verts[v2], &verts[v3], dbl, sx, sy, &z)) continue;
        setPolyF4(poly);
        SetSemiTrans(poly, semi);
        gte_light_color(&norms[n0], r, g, b, &poly->r0, &poly->g0, &poly->b0);
        poly->x0 = sx[0]; poly->y0 = sy[0];
        poly->x1 = sx[1]; poly->y1 = sy[1];
        poly->x2 = sx[2]; poly->y2 = sy[2];
        poly->x3 = sx[3]; poly->y3 = sy[3];
        AddPrim(ot_slot(ot, z, shift), poly);
        poly++;
    }
    return (u_long *)poly;
}

/* 3. Gouraud lit triangle (size 0x14): hdr(4), rgb+mode(4), n0(2), v0(2), n1(2), v1(2), n2(2), v2(2) */
u_long *GsTMDfastG3L(u_long *op, u_long *vp, u_long *np, u_long *pk, int n, int shift, GsOT *ot) {
    const SVECTOR *verts = (const SVECTOR *)vp;
    const SVECTOR *norms = (const SVECTOR *)np;
    u8 *p = (u8 *)op;
    POLY_G3 *poly = (POLY_G3 *)pk;

    for (int i = 0; i < n; i++, p += 0x14) {
        u32 hdr = *(const u32 *)p;
        int dbl = (hdr >> 17) & 1;
        int semi = (hdr >> 25) & 1;
        u8 r = p[4], g = p[5], b = p[6];
        u16 n0 = *(const u16 *)(p + 8),  v0 = *(const u16 *)(p + 10);
        u16 n1 = *(const u16 *)(p + 12), v1 = *(const u16 *)(p + 14);
        u16 n2 = *(const u16 *)(p + 16), v2 = *(const u16 *)(p + 18);
        s16 sx[3], sy[3]; int z;
        if (!project_tri(&verts[v0], &verts[v1], &verts[v2], dbl, sx, sy, &z)) continue;
        setPolyG3(poly);
        SetSemiTrans(poly, semi);
        gte_light_color(&norms[n0], r, g, b, &poly->r0, &poly->g0, &poly->b0);
        gte_light_color(&norms[n1], r, g, b, &poly->r1, &poly->g1, &poly->b1);
        gte_light_color(&norms[n2], r, g, b, &poly->r2, &poly->g2, &poly->b2);
        poly->x0 = sx[0]; poly->y0 = sy[0];
        poly->x1 = sx[1]; poly->y1 = sy[1];
        poly->x2 = sx[2]; poly->y2 = sy[2];
        AddPrim(ot_slot(ot, z, shift), poly);
        poly++;
    }
    return (u_long *)poly;
}

/* 4. Gouraud lit quad (size 0x18): hdr(4), rgb+mode(4), n0,v0,n1,v1,n2,v2,n3,v3 */
u_long *GsTMDfastG4L(u_long *op, u_long *vp, u_long *np, u_long *pk, int n, int shift, GsOT *ot) {
    const SVECTOR *verts = (const SVECTOR *)vp;
    const SVECTOR *norms = (const SVECTOR *)np;
    u8 *p = (u8 *)op;
    POLY_G4 *poly = (POLY_G4 *)pk;

    for (int i = 0; i < n; i++, p += 0x18) {
        u32 hdr = *(const u32 *)p;
        int dbl = (hdr >> 17) & 1;
        int semi = (hdr >> 25) & 1;
        u8 r = p[4], g = p[5], b = p[6];
        u16 n0 = *(const u16 *)(p + 8),  v0 = *(const u16 *)(p + 10);
        u16 n1 = *(const u16 *)(p + 12), v1 = *(const u16 *)(p + 14);
        u16 n2 = *(const u16 *)(p + 16), v2 = *(const u16 *)(p + 18);
        u16 n3 = *(const u16 *)(p + 20), v3 = *(const u16 *)(p + 22);
        s16 sx[4], sy[4]; int z;
        if (!project_quad(&verts[v0], &verts[v1], &verts[v2], &verts[v3], dbl, sx, sy, &z)) continue;
        setPolyG4(poly);
        SetSemiTrans(poly, semi);
        gte_light_color(&norms[n0], r, g, b, &poly->r0, &poly->g0, &poly->b0);
        gte_light_color(&norms[n1], r, g, b, &poly->r1, &poly->g1, &poly->b1);
        gte_light_color(&norms[n2], r, g, b, &poly->r2, &poly->g2, &poly->b2);
        gte_light_color(&norms[n3], r, g, b, &poly->r3, &poly->g3, &poly->b3);
        poly->x0 = sx[0]; poly->y0 = sy[0];
        poly->x1 = sx[1]; poly->y1 = sy[1];
        poly->x2 = sx[2]; poly->y2 = sy[2];
        poly->x3 = sx[3]; poly->y3 = sy[3];
        AddPrim(ot_slot(ot, z, shift), poly);
        poly++;
    }
    return (u_long *)poly;
}

/* 5. Textured flat lit triangle (size 0x18): hdr(4), u0,v0,clut(4), u1,v1,tpage(4), u2,v2,pad(4), n0,v0,v1,v2(8) */
u_long *GsTMDfastTF3L(u_long *op, u_long *vp, u_long *np, u_long *pk, int n, int shift, GsOT *ot) {
    const SVECTOR *verts = (const SVECTOR *)vp;
    const SVECTOR *norms = (const SVECTOR *)np;
    u8 *p = (u8 *)op;
    POLY_FT3 *poly = (POLY_FT3 *)pk;

    for (int i = 0; i < n; i++, p += 0x18) {
        u32 hdr = *(const u32 *)p;
        int dbl = (hdr >> 17) & 1;
        int semi = (hdr >> 25) & 1;
        u16 n0 = *(const u16 *)(p + 16), v0 = *(const u16 *)(p + 18);
        u16 v1 = *(const u16 *)(p + 20), v2 = *(const u16 *)(p + 22);
        s16 sx[3], sy[3]; int z;
        if (!project_tri(&verts[v0], &verts[v1], &verts[v2], dbl, sx, sy, &z)) continue;
        setPolyFT3(poly);
        SetSemiTrans(poly, semi);
        gte_light_color(&norms[n0], 0x80, 0x80, 0x80, &poly->r0, &poly->g0, &poly->b0);
        poly->u0 = p[4];  poly->v0 = p[5];  poly->clut = *(const u16 *)(p + 6);
        poly->u1 = p[8];  poly->v1 = p[9];  poly->tpage = *(const u16 *)(p + 10);
        poly->u2 = p[12]; poly->v2 = p[13];
        poly->x0 = sx[0]; poly->y0 = sy[0];
        poly->x1 = sx[1]; poly->y1 = sy[1];
        poly->x2 = sx[2]; poly->y2 = sy[2];
        AddPrim(ot_slot(ot, z, shift), poly);
        poly++;
    }
    return (u_long *)poly;
}

/* 6. Textured flat unlit triangle (size 0x1C): hdr(4), u0,v0,clut(4), u1,v1,tpage(4), u2,v2,pad(4), rgb+pad(4), v0,v1,v2,pad(8) */
u_long *GsTMDfastTNF3(u_long *op, u_long *vp, u_long *pk, int n, int shift, GsOT *ot) {
    const SVECTOR *verts = (const SVECTOR *)vp;
    u8 *p = (u8 *)op;
    POLY_FT3 *poly = (POLY_FT3 *)pk;

    for (int i = 0; i < n; i++, p += 0x1C) {
        u32 hdr = *(const u32 *)p;
        int dbl = (hdr >> 17) & 1;
        int semi = (hdr >> 25) & 1;
        u16 v0 = *(const u16 *)(p + 20), v1 = *(const u16 *)(p + 22), v2 = *(const u16 *)(p + 24);
        s16 sx[3], sy[3]; int z;
        if (!project_tri(&verts[v0], &verts[v1], &verts[v2], dbl, sx, sy, &z)) continue;
        setPolyFT3(poly);
        SetSemiTrans(poly, semi);
        poly->r0 = p[16]; poly->g0 = p[17]; poly->b0 = p[18];
        poly->u0 = p[4];  poly->v0 = p[5];  poly->clut = *(const u16 *)(p + 6);
        poly->u1 = p[8];  poly->v1 = p[9];  poly->tpage = *(const u16 *)(p + 10);
        poly->u2 = p[12]; poly->v2 = p[13];
        poly->x0 = sx[0]; poly->y0 = sy[0];
        poly->x1 = sx[1]; poly->y1 = sy[1];
        poly->x2 = sx[2]; poly->y2 = sy[2];
        AddPrim(ot_slot(ot, z, shift), poly);
        poly++;
    }
    return (u_long *)poly;
}

/* 7. Textured flat lit quad (size 0x20): hdr(4), uv0+clut(4), uv1+tpage(4), uv2(4), uv3(4), n0,v0,v1,v2,v3,pad(12) */
u_long *GsTMDfastTF4L(u_long *op, u_long *vp, u_long *np, u_long *pk, int n, int shift, GsOT *ot) {
    const SVECTOR *verts = (const SVECTOR *)vp;
    const SVECTOR *norms = (const SVECTOR *)np;
    u8 *p = (u8 *)op;
    POLY_FT4 *poly = (POLY_FT4 *)pk;

    for (int i = 0; i < n; i++, p += 0x20) {
        u32 hdr = *(const u32 *)p;
        int dbl = (hdr >> 17) & 1;
        int semi = (hdr >> 25) & 1;
        u16 n0 = *(const u16 *)(p + 20), v0 = *(const u16 *)(p + 22);
        u16 v1 = *(const u16 *)(p + 24), v2 = *(const u16 *)(p + 26), v3 = *(const u16 *)(p + 28);
        s16 sx[4], sy[4]; int z;
        if (!project_quad(&verts[v0], &verts[v1], &verts[v2], &verts[v3], dbl, sx, sy, &z)) continue;
        setPolyFT4(poly);
        SetSemiTrans(poly, semi);
        gte_light_color(&norms[n0], 0x80, 0x80, 0x80, &poly->r0, &poly->g0, &poly->b0);
        poly->u0 = p[4];  poly->v0 = p[5];  poly->clut = *(const u16 *)(p + 6);
        poly->u1 = p[8];  poly->v1 = p[9];  poly->tpage = *(const u16 *)(p + 10);
        poly->u2 = p[12]; poly->v2 = p[13];
        poly->u3 = p[16]; poly->v3 = p[17];
        poly->x0 = sx[0]; poly->y0 = sy[0];
        poly->x1 = sx[1]; poly->y1 = sy[1];
        poly->x2 = sx[2]; poly->y2 = sy[2];
        poly->x3 = sx[3]; poly->y3 = sy[3];
        AddPrim(ot_slot(ot, z, shift), poly);
        poly++;
    }
    return (u_long *)poly;
}

/* 8. Textured flat unlit quad (size 0x20): hdr(4), uv0+clut(4), uv1+tpage(4), uv2(4), uv3(4), rgb(4), v0,v1,v2,v3(8) */
u_long *GsTMDfastTNF4(u_long *op, u_long *vp, u_long *pk, int n, int shift, GsOT *ot) {
    const SVECTOR *verts = (const SVECTOR *)vp;
    u8 *p = (u8 *)op;
    POLY_FT4 *poly = (POLY_FT4 *)pk;

    for (int i = 0; i < n; i++, p += 0x20) {
        u32 hdr = *(const u32 *)p;
        int dbl = (hdr >> 17) & 1;
        int semi = (hdr >> 25) & 1;
        u16 v0 = *(const u16 *)(p + 24), v1 = *(const u16 *)(p + 26);
        u16 v2 = *(const u16 *)(p + 28), v3 = *(const u16 *)(p + 30);
        s16 sx[4], sy[4]; int z;
        if (!project_quad(&verts[v0], &verts[v1], &verts[v2], &verts[v3], dbl, sx, sy, &z)) continue;
        setPolyFT4(poly);
        SetSemiTrans(poly, semi);
        poly->r0 = p[20]; poly->g0 = p[21]; poly->b0 = p[22];
        poly->u0 = p[4];  poly->v0 = p[5];  poly->clut = *(const u16 *)(p + 6);
        poly->u1 = p[8];  poly->v1 = p[9];  poly->tpage = *(const u16 *)(p + 10);
        poly->u2 = p[12]; poly->v2 = p[13];
        poly->u3 = p[16]; poly->v3 = p[17];
        poly->x0 = sx[0]; poly->y0 = sy[0];
        poly->x1 = sx[1]; poly->y1 = sy[1];
        poly->x2 = sx[2]; poly->y2 = sy[2];
        poly->x3 = sx[3]; poly->y3 = sy[3];
        AddPrim(ot_slot(ot, z, shift), poly);
        poly++;
    }
    return (u_long *)poly;
}

/* 9. Textured Gouraud lit triangle (size 0x1C): hdr(4), uv0+clut(4), uv1+tpage(4), uv2(4), n0,v0,n1,v1,n2,v2(12) */
u_long *GsTMDfastTG3L(u_long *op, u_long *vp, u_long *np, u_long *pk, int n, int shift, GsOT *ot) {
    const SVECTOR *verts = (const SVECTOR *)vp;
    const SVECTOR *norms = (const SVECTOR *)np;
    u8 *p = (u8 *)op;
    POLY_GT3 *poly = (POLY_GT3 *)pk;

    for (int i = 0; i < n; i++, p += 0x1C) {
        u32 hdr = *(const u32 *)p;
        int dbl = (hdr >> 17) & 1;
        int semi = (hdr >> 25) & 1;
        u16 n0 = *(const u16 *)(p + 16), v0 = *(const u16 *)(p + 18);
        u16 n1 = *(const u16 *)(p + 20), v1 = *(const u16 *)(p + 22);
        u16 n2 = *(const u16 *)(p + 24), v2 = *(const u16 *)(p + 26);
        s16 sx[3], sy[3]; int z;
        if (!project_tri(&verts[v0], &verts[v1], &verts[v2], dbl, sx, sy, &z)) continue;
        setPolyGT3(poly);
        SetSemiTrans(poly, semi);
        gte_light_color(&norms[n0], 0x80, 0x80, 0x80, &poly->r0, &poly->g0, &poly->b0);
        gte_light_color(&norms[n1], 0x80, 0x80, 0x80, &poly->r1, &poly->g1, &poly->b1);
        gte_light_color(&norms[n2], 0x80, 0x80, 0x80, &poly->r2, &poly->g2, &poly->b2);
        poly->u0 = p[4];  poly->v0 = p[5];  poly->clut = *(const u16 *)(p + 6);
        poly->u1 = p[8];  poly->v1 = p[9];  poly->tpage = *(const u16 *)(p + 10);
        poly->u2 = p[12]; poly->v2 = p[13];
        poly->x0 = sx[0]; poly->y0 = sy[0];
        poly->x1 = sx[1]; poly->y1 = sy[1];
        poly->x2 = sx[2]; poly->y2 = sy[2];
        AddPrim(ot_slot(ot, z, shift), poly);
        poly++;
    }
    return (u_long *)poly;
}

/* 10. Textured Gouraud unlit triangle (size 0x24): hdr(4), uv0+clut(4), uv1+tpage(4), uv2(4), rgb0(4), rgb1(4), rgb2(4), v0,v1,v2,pad(8) */
u_long *GsTMDfastTNG3(u_long *op, u_long *vp, u_long *pk, int n, int shift, GsOT *ot) {
    const SVECTOR *verts = (const SVECTOR *)vp;
    u8 *p = (u8 *)op;
    POLY_GT3 *poly = (POLY_GT3 *)pk;

    for (int i = 0; i < n; i++, p += 0x24) {
        u32 hdr = *(const u32 *)p;
        int dbl = (hdr >> 17) & 1;
        int semi = (hdr >> 25) & 1;
        u16 v0 = *(const u16 *)(p + 28), v1 = *(const u16 *)(p + 30), v2 = *(const u16 *)(p + 32);
        s16 sx[3], sy[3]; int z;
        if (!project_tri(&verts[v0], &verts[v1], &verts[v2], dbl, sx, sy, &z)) continue;
        setPolyGT3(poly);
        SetSemiTrans(poly, semi);
        poly->r0 = p[16]; poly->g0 = p[17]; poly->b0 = p[18];
        poly->r1 = p[20]; poly->g1 = p[21]; poly->b1 = p[22];
        poly->r2 = p[24]; poly->g2 = p[25]; poly->b2 = p[26];
        poly->u0 = p[4];  poly->v0 = p[5];  poly->clut = *(const u16 *)(p + 6);
        poly->u1 = p[8];  poly->v1 = p[9];  poly->tpage = *(const u16 *)(p + 10);
        poly->u2 = p[12]; poly->v2 = p[13];
        poly->x0 = sx[0]; poly->y0 = sy[0];
        poly->x1 = sx[1]; poly->y1 = sy[1];
        poly->x2 = sx[2]; poly->y2 = sy[2];
        AddPrim(ot_slot(ot, z, shift), poly);
        poly++;
    }
    return (u_long *)poly;
}

/* 11. Textured Gouraud lit quad (size 0x24): hdr(4), uv0+clut(4), uv1+tpage(4), uv2(4), uv3(4), n0,v0,n1,v1,n2,v2,n3,v3(16) */
u_long *GsTMDfastTG4L(u_long *op, u_long *vp, u_long *np, u_long *pk, int n, int shift, GsOT *ot) {
    const SVECTOR *verts = (const SVECTOR *)vp;
    const SVECTOR *norms = (const SVECTOR *)np;
    u8 *p = (u8 *)op;
    POLY_GT4 *poly = (POLY_GT4 *)pk;

    for (int i = 0; i < n; i++, p += 0x24) {
        u32 hdr = *(const u32 *)p;
        int dbl = (hdr >> 17) & 1;
        int semi = (hdr >> 25) & 1;
        u16 n0 = *(const u16 *)(p + 20), v0 = *(const u16 *)(p + 22);
        u16 n1 = *(const u16 *)(p + 24), v1 = *(const u16 *)(p + 26);
        u16 n2 = *(const u16 *)(p + 28), v2 = *(const u16 *)(p + 30);
        u16 n3 = *(const u16 *)(p + 32), v3 = *(const u16 *)(p + 34);
        s16 sx[4], sy[4]; int z;
        if (!project_quad(&verts[v0], &verts[v1], &verts[v2], &verts[v3], dbl, sx, sy, &z)) continue;
        setPolyGT4(poly);
        SetSemiTrans(poly, semi);
        gte_light_color(&norms[n0], 0x80, 0x80, 0x80, &poly->r0, &poly->g0, &poly->b0);
        gte_light_color(&norms[n1], 0x80, 0x80, 0x80, &poly->r1, &poly->g1, &poly->b1);
        gte_light_color(&norms[n2], 0x80, 0x80, 0x80, &poly->r2, &poly->g2, &poly->b2);
        gte_light_color(&norms[n3], 0x80, 0x80, 0x80, &poly->r3, &poly->g3, &poly->b3);
        poly->u0 = p[4];  poly->v0 = p[5];  poly->clut = *(const u16 *)(p + 6);
        poly->u1 = p[8];  poly->v1 = p[9];  poly->tpage = *(const u16 *)(p + 10);
        poly->u2 = p[12]; poly->v2 = p[13];
        poly->u3 = p[16]; poly->v3 = p[17];
        poly->x0 = sx[0]; poly->y0 = sy[0];
        poly->x1 = sx[1]; poly->y1 = sy[1];
        poly->x2 = sx[2]; poly->y2 = sy[2];
        poly->x3 = sx[3]; poly->y3 = sy[3];
        AddPrim(ot_slot(ot, z, shift), poly);
        poly++;
    }
    return (u_long *)poly;
}

/* 12. Textured Gouraud unlit quad (size 0x2C): hdr(4), uv0+clut(4), uv1+tpage(4), uv2(4), uv3(4), rgb0..3(16), v0..3(8) */
u_long *GsTMDfastTNG4(u_long *op, u_long *vp, u_long *pk, int n, int shift, GsOT *ot) {
    const SVECTOR *verts = (const SVECTOR *)vp;
    u8 *p = (u8 *)op;
    POLY_GT4 *poly = (POLY_GT4 *)pk;

    for (int i = 0; i < n; i++, p += 0x2C) {
        u32 hdr = *(const u32 *)p;
        int dbl = (hdr >> 17) & 1;
        int semi = (hdr >> 25) & 1;
        u16 v0 = *(const u16 *)(p + 36), v1 = *(const u16 *)(p + 38);
        u16 v2 = *(const u16 *)(p + 40), v3 = *(const u16 *)(p + 42);
        s16 sx[4], sy[4]; int z;
        if (!project_quad(&verts[v0], &verts[v1], &verts[v2], &verts[v3], dbl, sx, sy, &z)) continue;
        setPolyGT4(poly);
        SetSemiTrans(poly, semi);
        poly->r0 = p[20]; poly->g0 = p[21]; poly->b0 = p[22];
        poly->r1 = p[24]; poly->g1 = p[25]; poly->b1 = p[26];
        poly->r2 = p[28]; poly->g2 = p[29]; poly->b2 = p[30];
        poly->r3 = p[32]; poly->g3 = p[33]; poly->b3 = p[34];
        poly->u0 = p[4];  poly->v0 = p[5];  poly->clut = *(const u16 *)(p + 6);
        poly->u1 = p[8];  poly->v1 = p[9];  poly->tpage = *(const u16 *)(p + 10);
        poly->u2 = p[12]; poly->v2 = p[13];
        poly->u3 = p[16]; poly->v3 = p[17];
        poly->x0 = sx[0]; poly->y0 = sy[0];
        poly->x1 = sx[1]; poly->y1 = sy[1];
        poly->x2 = sx[2]; poly->y2 = sy[2];
        poly->x3 = sx[3]; poly->y3 = sy[3];
        AddPrim(ot_slot(ot, z, shift), poly);
        poly++;
    }
    return (u_long *)poly;
}
