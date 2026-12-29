#include "gte.h"
#include <string.h>

PcGteState g_pc_gte;

void pc_gte_init(void) {
    memset(&g_pc_gte, 0, sizeof(g_pc_gte));
    g_pc_gte.h = 0x100;
    g_pc_gte.zsf3 = 0x155;
    g_pc_gte.zsf4 = 0x100;
}

void pc_gte_set_geom_screen(s32 h) {
    g_pc_gte.h = (u16)h;
}

void pc_gte_set_offset(s32 ofx, s32 ofy) {
    g_pc_gte.ofx = ofx;
    g_pc_gte.ofy = ofy;
}

void pc_gte_load_rot_trans(const void *m) {
    const MATRIX *mat = (const MATRIX *)m;
    memcpy(g_pc_gte.rt, mat->m, sizeof(g_pc_gte.rt));
    g_pc_gte.trx = mat->t[0];
    g_pc_gte.try_ = mat->t[1];
    g_pc_gte.trz = mat->t[2];
}

void pc_gte_load_rot(const void *m) {
    const MATRIX *mat = (const MATRIX *)m;
    memcpy(g_pc_gte.rt, mat->m, sizeof(g_pc_gte.rt));
}

void pc_gte_load_light_colors(const void *m) {
    const MATRIX *mat = (const MATRIX *)m;
    memcpy(g_pc_gte.lcm, mat->m, sizeof(g_pc_gte.lcm));
    g_pc_gte.rbk = mat->t[0] << 4;
    g_pc_gte.gbk = mat->t[1] << 4;
    g_pc_gte.bbk = mat->t[2] << 4;
    g_pc_gte.rfc = g_pc_gte.rbk;
    g_pc_gte.gfc = g_pc_gte.gbk;
    g_pc_gte.bfc = g_pc_gte.bbk;
}

static void mat_mul_3x3(const s16 a[3][3], const s16 b[3][3], s16 out[3][3]) {
    s16 tmp[3][3];
    int i, j;
    for (i = 0; i < 3; i++) {
        for (j = 0; j < 3; j++) {
            s64 sum = (s64)a[i][0] * b[0][j] + (s64)a[i][1] * b[1][j] + (s64)a[i][2] * b[2][j];
            tmp[i][j] = (s16)(sum >> 12);
        }
    }
    memcpy(out, tmp, sizeof(tmp));
}

void pc_gte_mul_matrix(MATRIX *m0, const MATRIX *m1) {
    mat_mul_3x3(m0->m, m1->m, m0->m);
}

void pc_gte_mul_light_matrix(const MATRIX *m0, const MATRIX *m1) {
    mat_mul_3x3(m0->m, m1->m, g_pc_gte.llm);
}

void pc_gte_comp_matrix(const MATRIX *a, const MATRIX *b, MATRIX *out) {
    s32 tx = (s32)((((s64)a->m[0][0] * b->t[0] + (s64)a->m[0][1] * b->t[1] + (s64)a->m[0][2] * b->t[2]) >> 12) + a->t[0]);
    s32 ty = (s32)((((s64)a->m[1][0] * b->t[0] + (s64)a->m[1][1] * b->t[1] + (s64)a->m[1][2] * b->t[2]) >> 12) + a->t[1]);
    s32 tz = (s32)((((s64)a->m[2][0] * b->t[0] + (s64)a->m[2][1] * b->t[1] + (s64)a->m[2][2] * b->t[2]) >> 12) + a->t[2]);
    mat_mul_3x3(a->m, b->m, out->m);
    out->t[0] = tx;
    out->t[1] = ty;
    out->t[2] = tz;
}

void pc_gte_ldv0(const void *v) {
    g_pc_gte.v[0] = *(const SVECTOR *)v;
}

void pc_gte_ldv3c(const void *v) {
    const SVECTOR *sv = (const SVECTOR *)v;
    g_pc_gte.v[0] = sv[0];
    g_pc_gte.v[1] = sv[1];
    g_pc_gte.v[2] = sv[2];
}

void pc_gte_load_v2_array(const void *c) {
    const SVECTOR *const *arr = (const SVECTOR *const *)c;
    g_pc_gte.v[0] = *arr[0];
    g_pc_gte.v[1] = *arr[1];
    memset(&g_pc_gte.v[2], 0, sizeof(SVECTOR));
}

void pc_gte_load_v3_array(const void *c) {
    const SVECTOR *const *arr = (const SVECTOR *const *)c;
    g_pc_gte.v[0] = *arr[0];
    g_pc_gte.v[1] = *arr[1];
    g_pc_gte.v[2] = *arr[2];
}

void pc_gte_load_v4_array(const void *c) {
    const SVECTOR *const *arr = (const SVECTOR *const *)c;
    g_pc_gte.v[0] = *arr[0];
    g_pc_gte.v[1] = *arr[1];
    g_pc_gte.v[2] = *arr[2];
    g_pc_gte.v4_last = arr[3];
}

void pc_gte_load_v4_last(void) {
    if (g_pc_gte.v4_last) {
        g_pc_gte.v[0] = *g_pc_gte.v4_last;
    }
}

static void gte_project_one(const SVECTOR *v) {
    s64 mx = ((s64)g_pc_gte.rt[0][0] * v->vx + (s64)g_pc_gte.rt[0][1] * v->vy + (s64)g_pc_gte.rt[0][2] * v->vz) + ((s64)g_pc_gte.trx << 12);
    s64 my = ((s64)g_pc_gte.rt[1][0] * v->vx + (s64)g_pc_gte.rt[1][1] * v->vy + (s64)g_pc_gte.rt[1][2] * v->vz) + ((s64)g_pc_gte.try_ << 12);
    s64 mz = ((s64)g_pc_gte.rt[2][0] * v->vx + (s64)g_pc_gte.rt[2][1] * v->vy + (s64)g_pc_gte.rt[2][2] * v->vz) + ((s64)g_pc_gte.trz << 12);

    s32 ir1 = (s32)(mx >> 12);
    s32 ir2 = (s32)(my >> 12);
    s32 ir3 = (s32)(mz >> 12);
    g_pc_gte.mac[1] = ir1;
    g_pc_gte.mac[2] = ir2;
    g_pc_gte.mac[3] = ir3;
    g_pc_gte.ir[1] = ir1;
    g_pc_gte.ir[2] = ir2;
    g_pc_gte.ir[3] = ir3;

    s32 sz3 = ir3;
    if (sz3 < 0) sz3 = 0;
    if (sz3 > 0xFFFF) sz3 = 0xFFFF;
    g_pc_gte.sz[0] = g_pc_gte.sz[1];
    g_pc_gte.sz[1] = g_pc_gte.sz[2];
    g_pc_gte.sz[2] = g_pc_gte.sz[3];
    g_pc_gte.sz[3] = (u16)sz3;

    s32 denom = sz3;
    s32 q;
    if (denom <= (s32)(g_pc_gte.h >> 1)) {
        q = 0x1FFFF;
        g_pc_gte.flag |= (1u << 17) | (1u << 31);
    } else {
        q = (s32)(((u64)g_pc_gte.h << 16) / (u32)denom);
        if (q > 0x1FFFF) q = 0x1FFFF;
    }

    s32 sx = (s32)(((s64)q * ir1 + g_pc_gte.ofx) >> 16);
    s32 sy = (s32)(((s64)q * ir2 + g_pc_gte.ofy) >> 16);
    if (sx < -1024) { sx = -1024; g_pc_gte.flag |= (1u << 14) | (1u << 31); }
    if (sx > 1023)  { sx = 1023;  g_pc_gte.flag |= (1u << 14) | (1u << 31); }
    if (sy < -1024) { sy = -1024; g_pc_gte.flag |= (1u << 13) | (1u << 31); }
    if (sy > 1023)  { sy = 1023;  g_pc_gte.flag |= (1u << 13) | (1u << 31); }

    g_pc_gte.sxy[0] = g_pc_gte.sxy[1];
    g_pc_gte.sxy[1] = g_pc_gte.sxy[2];
    g_pc_gte.sxy[2] = ((u32)(u16)(s16)sx) | (((u32)(u16)(s16)sy) << 16);
}

void pc_gte_rtps(void) {
    g_pc_gte.flag = 0;
    gte_project_one(&g_pc_gte.v[0]);
}

void pc_gte_rtpt(void) {
    g_pc_gte.flag = 0;
    gte_project_one(&g_pc_gte.v[0]);
    gte_project_one(&g_pc_gte.v[1]);
    gte_project_one(&g_pc_gte.v[2]);
}

void pc_gte_nclip(void) {
    s16 sx0 = (s16)(g_pc_gte.sxy[0] & 0xFFFF);
    s16 sy0 = (s16)(g_pc_gte.sxy[0] >> 16);
    s16 sx1 = (s16)(g_pc_gte.sxy[1] & 0xFFFF);
    s16 sy1 = (s16)(g_pc_gte.sxy[1] >> 16);
    s16 sx2 = (s16)(g_pc_gte.sxy[2] & 0xFFFF);
    s16 sy2 = (s16)(g_pc_gte.sxy[2] >> 16);
    g_pc_gte.mac[0] = (s32)sx0 * (sy1 - sy2) + (s32)sx1 * (sy2 - sy0) + (s32)sx2 * (sy0 - sy1);
}

void pc_gte_nclip_of(u32 sxy0, u32 sxy1) {
    g_pc_gte.sxy[0] = sxy0;
    g_pc_gte.sxy[1] = sxy1;
    g_pc_gte.sxy[2] = 0;
    pc_gte_nclip();
}

void pc_gte_avsz3(void) {
    s32 sum = (s32)g_pc_gte.zsf3 * (g_pc_gte.sz[1] + g_pc_gte.sz[2] + g_pc_gte.sz[3]);
    g_pc_gte.mac[0] = sum;
    s32 otz = sum >> 12;
    if (otz < 0) otz = 0;
    if (otz > 0xFFFF) otz = 0xFFFF;
    g_pc_gte.otz = (u16)otz;
}

void pc_gte_rtv0tr(void) {
    const SVECTOR *v = &g_pc_gte.v[0];
    g_pc_gte.mac[1] = (s32)((((s64)g_pc_gte.rt[0][0] * v->vx + (s64)g_pc_gte.rt[0][1] * v->vy + (s64)g_pc_gte.rt[0][2] * v->vz) >> 12) + g_pc_gte.trx);
    g_pc_gte.mac[2] = (s32)((((s64)g_pc_gte.rt[1][0] * v->vx + (s64)g_pc_gte.rt[1][1] * v->vy + (s64)g_pc_gte.rt[1][2] * v->vz) >> 12) + g_pc_gte.try_);
    g_pc_gte.mac[3] = (s32)((((s64)g_pc_gte.rt[2][0] * v->vx + (s64)g_pc_gte.rt[2][1] * v->vy + (s64)g_pc_gte.rt[2][2] * v->vz) >> 12) + g_pc_gte.trz);
    g_pc_gte.ir[1] = g_pc_gte.mac[1];
    g_pc_gte.ir[2] = g_pc_gte.mac[2];
    g_pc_gte.ir[3] = g_pc_gte.mac[3];
}

void pc_gte_sqr12(void) {
    g_pc_gte.mac[1] = (s32)(((s64)g_pc_gte.ir[1] * g_pc_gte.ir[1]) >> 12);
    g_pc_gte.mac[2] = (s32)(((s64)g_pc_gte.ir[2] * g_pc_gte.ir[2]) >> 12);
    g_pc_gte.mac[3] = (s32)(((s64)g_pc_gte.ir[3] * g_pc_gte.ir[3]) >> 12);
}

void pc_gte_gpf(s32 sf12) {
    int shift = sf12 ? 12 : 0;
    g_pc_gte.mac[1] = (s32)(((s64)g_pc_gte.ir[0] * g_pc_gte.ir[1]) >> shift);
    g_pc_gte.mac[2] = (s32)(((s64)g_pc_gte.ir[0] * g_pc_gte.ir[2]) >> shift);
    g_pc_gte.mac[3] = (s32)(((s64)g_pc_gte.ir[0] * g_pc_gte.ir[3]) >> shift);
    g_pc_gte.ir[1] = g_pc_gte.mac[1];
    g_pc_gte.ir[2] = g_pc_gte.mac[2];
    g_pc_gte.ir[3] = g_pc_gte.mac[3];
}

void pc_gte_gpl0(s32 t, s32 x, s32 y, s32 z, s32 *a, s32 *b, s32 *c) {
    g_pc_gte.mac[1] += t * x;
    g_pc_gte.mac[2] += t * y;
    g_pc_gte.mac[3] += t * z;
    *a = g_pc_gte.mac[1];
    *b = g_pc_gte.mac[2];
    *c = g_pc_gte.mac[3];
}

void pc_gte_outer_product(const VECTOR *a, const VECTOR *b, VECTOR *out, s32 sf12) {
    int shift = sf12 ? 12 : 0;
    s32 ox = (s32)(((s64)a->vy * b->vz - (s64)a->vz * b->vy) >> shift);
    s32 oy = (s32)(((s64)a->vz * b->vx - (s64)a->vx * b->vz) >> shift);
    s32 oz = (s32)(((s64)a->vx * b->vy - (s64)a->vy * b->vx) >> shift);
    out->vx = ox;
    out->vy = oy;
    out->vz = oz;
}

void pc_gte_transform_long_vec(const VECTOR *in, VECTOR *out, s32 with_trans) {
    s32 ox = (s32)(((s64)g_pc_gte.rt[0][0] * in->vx + (s64)g_pc_gte.rt[0][1] * in->vy + (s64)g_pc_gte.rt[0][2] * in->vz) >> 12);
    s32 oy = (s32)(((s64)g_pc_gte.rt[1][0] * in->vx + (s64)g_pc_gte.rt[1][1] * in->vy + (s64)g_pc_gte.rt[1][2] * in->vz) >> 12);
    s32 oz = (s32)(((s64)g_pc_gte.rt[2][0] * in->vx + (s64)g_pc_gte.rt[2][1] * in->vy + (s64)g_pc_gte.rt[2][2] * in->vz) >> 12);
    if (with_trans) {
        ox += g_pc_gte.trx;
        oy += g_pc_gte.try_;
        oz += g_pc_gte.trz;
    }
    out->vx = ox;
    out->vy = oy;
    out->vz = oz;
}

void pc_gte_transform_long_xyz(s32 x, s32 y, s32 z, s32 *t) {
    VECTOR in = { x, y, z, 0 };
    VECTOR out;
    pc_gte_transform_long_vec(&in, &out, 1);
    t[0] = out.vx;
    t[1] = out.vy;
    t[2] = out.vz;
}

void pc_gte_stlvnl(VECTOR *out) {
    out->vx = g_pc_gte.mac[1];
    out->vy = g_pc_gte.mac[2];
    out->vz = g_pc_gte.mac[3];
}

s32 pc_gte_leading_zeros(s32 in) {
    u32 val = (u32)in;
    u32 sign = val & 0x80000000u;
    s32 count = 0;
    for (int i = 0; i < 32; i++) {
        if ((val & 0x80000000u) == sign) {
            count++;
            val <<= 1;
        } else {
            break;
        }
    }
    return count;
}
