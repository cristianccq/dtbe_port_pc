#ifndef GTE_H
#define GTE_H

/* Portable PC implementation of the game's GTE macros (overrides dtbe_decomp/include/gte.h). */

#include "common.h"
#include "libgte.h"

EXTERN_C_BEGIN

typedef struct PcGteState {
    s16 rt[3][3];
    s32 trx, try_, trz;
    s16 llm[3][3];
    s32 rbk, gbk, bbk;
    s16 lcm[3][3];
    s32 rfc, gfc, bfc;
    s32 ofx, ofy;
    u16 h;
    s16 dqa;
    s32 dqb;
    s16 zsf3, zsf4;
    u32 flag;

    SVECTOR v[3];
    s32 ir[4];
    s32 mac[4];
    u32 sxy[3];
    u16 sz[4];
    u16 otz;
    const SVECTOR *v4_last;
    SVECTOR svec_next;
} PcGteState;

extern PcGteState g_pc_gte;

void pc_gte_init(void);
void pc_gte_set_geom_screen(s32 h);
void pc_gte_set_offset(s32 ofx, s32 ofy);
void pc_gte_load_rot_trans(const void *m);
void pc_gte_load_rot(const void *m);
void pc_gte_load_light_colors(const void *m);
void pc_gte_mul_matrix(MATRIX *m0, const MATRIX *m1);
void pc_gte_mul_light_matrix(const MATRIX *m0, const MATRIX *m1);
void pc_gte_comp_matrix(const MATRIX *a, const MATRIX *b, MATRIX *out);
void pc_gte_ldv0(const void *v);
void pc_gte_ldv3c(const void *v);
void pc_gte_load_v2_array(const void *c);
void pc_gte_load_v3_array(const void *c);
void pc_gte_load_v4_array(const void *c);
void pc_gte_load_v4_last(void);
void pc_gte_rtps(void);
void pc_gte_rtpt(void);
void pc_gte_nclip(void);
void pc_gte_nclip_of(u32 sxy0, u32 sxy1);
void pc_gte_avsz3(void);
void pc_gte_rtv0tr(void);
void pc_gte_sqr12(void);
void pc_gte_gpf(s32 sf12);
void pc_gte_gpl0(s32 t, s32 x, s32 y, s32 z, s32 *a, s32 *b, s32 *c);
void pc_gte_outer_product(const VECTOR *a, const VECTOR *b, VECTOR *out, s32 sf12);
void pc_gte_transform_long_vec(const VECTOR *in, VECTOR *out, s32 with_trans);
void pc_gte_transform_long_xyz(s32 x, s32 y, s32 z, s32 *t);
void pc_gte_stlvnl(VECTOR *out);
s32 pc_gte_leading_zeros(s32 in);

EXTERN_C_END

/* Leading zeros (LZCS/LZCR) */
#define gte_leadingZeros(in, out) ((out) = pc_gte_leading_zeros((s32)(in)))

/* Projection & clipping */
#define gte_rotTransPers() pc_gte_rtps()
#define gte_rotTransPers3() pc_gte_rtpt()
#define gte_normalClip() pc_gte_nclip()
#define gte_normalClipOf(sxy0, sxy1) pc_gte_nclip_of((u32)(sxy0), (u32)(sxy1))
#define gte_avsz3() pc_gte_avsz3()
#define gte_rotTransV0() pc_gte_rtv0tr()

#define gte_getMac0(out) ((out) = g_pc_gte.mac[0])
#define gte_getMac0Wait(out) ((out) = g_pc_gte.mac[0])
#define gte_getGeomScreen(out) ((out) = (s32)g_pc_gte.h)
#define gte_getFlag(out) ((out) = (s32)g_pc_gte.flag)
#define gte_getOtz(out) ((out) = (s32)g_pc_gte.otz)
#define gte_getSz12(sz2, sz1) do { (sz1) = g_pc_gte.sz[1]; (sz2) = g_pc_gte.sz[2]; } while (0)
#define gte_getSz3(out) ((out) = g_pc_gte.sz[3])

/* Matrix loads (all register-allocation variants map to the same operation) */
#define gte_loadRotTrans(m) pc_gte_load_rot_trans((m))
#define gte_loadRotTransSplit(m) pc_gte_load_rot_trans((m))
#define gte_loadRotTransSplitFirst(m) pc_gte_load_rot_trans((m))
#define gte_loadRotTransKeepArgs(m) pc_gte_load_rot_trans((m))
#define gte_loadRotTransKeepArgsT0(m) pc_gte_load_rot_trans((m))
#define gte_loadRotTransTempA2(m) pc_gte_load_rot_trans((m))
#define gte_loadRotTransKeepA1A3(m) pc_gte_load_rot_trans((m))
#define gte_loadRotTransA3A2A0V1(m) pc_gte_load_rot_trans((m))
#define gte_loadRotTransA2A1V1V0(m) pc_gte_load_rot_trans((m))
#define gte_loadRotTransTempA1(m) pc_gte_load_rot_trans((m))
#define gte_loadRotTransTempA1A0(m) pc_gte_load_rot_trans((m))
#define gte_loadRotTransFixed(m) pc_gte_load_rot_trans((m))
#define gte_loadRotTransScratch(m) pc_gte_load_rot_trans((m))
#define gte_setMatrix(m) pc_gte_load_rot_trans((m))
#define gte_setMatrixUnsafe(m) pc_gte_load_rot_trans((m))
#define gte_setMatrixA2A1A0V1(m) pc_gte_load_rot_trans((m))
#define gte_loadRotFixed(m) pc_gte_load_rot((m))
#define gte_loadLightColors(m) pc_gte_load_light_colors((m))

/* Matrix & vector math */
#define gte_mulMatrix(m0, m1) pc_gte_mul_matrix((MATRIX *)(m0), (const MATRIX *)(m1))
#define gte_compMatrix(a, b, out) pc_gte_comp_matrix((const MATRIX *)(a), (const MATRIX *)(b), (MATRIX *)(out))

#define gte_loadIR(x, y, z) do { g_pc_gte.ir[1] = (s32)(x); g_pc_gte.ir[2] = (s32)(y); g_pc_gte.ir[3] = (s32)(z); } while (0)
#define gte_square12() pc_gte_sqr12()
#define gte_sumMac(out) ((out) = g_pc_gte.mac[1] + g_pc_gte.mac[2] + g_pc_gte.mac[3])
#define gte_sumSquares4(x, y, z, w, sum) \
    ((sum) = (s32)((((s64)(x)*(x)) >> 12) + (((s64)(y)*(y)) >> 12) + (((s64)(z)*(z)) >> 12) + (((s64)(w)*(w)) >> 12)))

#define gte_ldIr0SVector(t, v, x, y, z) \
    do { \
        const SVECTOR *_sv = (const SVECTOR *)(v); \
        (x) = _sv->vx; (y) = _sv->vy; (z) = _sv->vz; \
        g_pc_gte.ir[0] = (s32)(t); \
        g_pc_gte.ir[1] = (s32)(x); g_pc_gte.ir[2] = (s32)(y); g_pc_gte.ir[3] = (s32)(z); \
    } while (0)

#define gte_scaleByIr0_12() pc_gte_gpf(1)
#define gte_scaleByIr0() pc_gte_gpf(0)
#define gte_scale0(t, x, y, z) \
    do { \
        g_pc_gte.ir[0] = (s32)(t); \
        g_pc_gte.ir[1] = (s32)(x); g_pc_gte.ir[2] = (s32)(y); g_pc_gte.ir[3] = (s32)(z); \
        pc_gte_gpf(0); \
    } while (0)
#define gte_scaleAdd0(t, x, y, z, a, b, c) \
    do { \
        s32 _a, _b, _c; \
        pc_gte_gpl0((s32)(t), (s32)(x), (s32)(y), (s32)(z), &_a, &_b, &_c); \
        (a) = _a; (b) = _b; (c) = _c; \
    } while (0)

#define gte_stIrSVectorSwapped(v, x, y, z) \
    do { \
        SVECTOR *_sv = (SVECTOR *)(v); \
        _sv->vx = (s16)(x); _sv->vy = (s16)(y); _sv->vz = (s16)(z); \
    } while (0)

#define gte_outerProduct0(a, b, out) pc_gte_outer_product((const VECTOR *)(a), (const VECTOR *)(b), (VECTOR *)(out), 0)
#define gte_outerProduct12(a, b, out) pc_gte_outer_product((const VECTOR *)(a), (const VECTOR *)(b), (VECTOR *)(out), 1)
#define gte_outerProductSteps12(a, b, out) pc_gte_outer_product((const VECTOR *)(a), (const VECTOR *)(b), (VECTOR *)(out), 1)

#define gte_transformLongVec(in, out) pc_gte_transform_long_vec((const VECTOR *)(in), (VECTOR *)(out), 1)
#define gte_rotateLongVec(in, out) pc_gte_transform_long_vec((const VECTOR *)(in), (VECTOR *)(out), 0)
#define gte_transformLongXYZ(x, y, z, t) pc_gte_transform_long_xyz((s32)(x), (s32)(y), (s32)(z), (s32 *)(t))

#define gte_loadSVecNext(in) do { g_pc_gte.svec_next = *(const SVECTOR *)(in); } while (0)
#define gte_transformSVecNext(in, out) \
    do { \
        g_pc_gte.v[0] = g_pc_gte.svec_next; \
        pc_gte_rtv0tr(); \
        (in)++; \
        g_pc_gte.svec_next = *(const SVECTOR *)(in); \
        (out)->vx = g_pc_gte.mac[1]; \
        (out)->vy = g_pc_gte.mac[2]; \
        (out)->vz = g_pc_gte.mac[3]; \
        (out)++; \
    } while (0)

/* Scratchpad stack switch: no-op on PC */
#define scratchStackEnterAt(top) ((void)(top))
#define scratchStackRestore() ((void)0)

/* Vertex array loads */
#define gte_loadV2Array(c) pc_gte_load_v2_array((c))
#define gte_loadV3Array(c) pc_gte_load_v3_array((c))
#define gte_loadV4Array(c) pc_gte_load_v4_array((c))
#define gte_loadV4Last() pc_gte_load_v4_last()
#define gte_loadV0(p) pc_gte_ldv0((p))

/* Screen coordinate stores into GPU packets */
#define _PC_ST_U32(p, off, val) (*(u32 *)((u8 *)(p) + (off)) = (val))

#define gte_stsxy2_f2(p) do { _PC_ST_U32(p, 8, g_pc_gte.sxy[0]); _PC_ST_U32(p, 12, g_pc_gte.sxy[1]); } while (0)
#define gte_stsxy2_g2(p) do { _PC_ST_U32(p, 8, g_pc_gte.sxy[0]); _PC_ST_U32(p, 16, g_pc_gte.sxy[1]); } while (0)
#define gte_stsxy3_f3(p) do { _PC_ST_U32(p, 8, g_pc_gte.sxy[0]); _PC_ST_U32(p, 12, g_pc_gte.sxy[1]); _PC_ST_U32(p, 16, g_pc_gte.sxy[2]); } while (0)
#define gte_stsxy3_g3(p) do { _PC_ST_U32(p, 8, g_pc_gte.sxy[0]); _PC_ST_U32(p, 16, g_pc_gte.sxy[1]); _PC_ST_U32(p, 24, g_pc_gte.sxy[2]); } while (0)
#define gte_stsxy3_ft3(p) do { _PC_ST_U32(p, 8, g_pc_gte.sxy[0]); _PC_ST_U32(p, 16, g_pc_gte.sxy[1]); _PC_ST_U32(p, 24, g_pc_gte.sxy[2]); } while (0)
#define gte_stsxy3_g4a(p) do { _PC_ST_U32(p, 8, g_pc_gte.sxy[0]); _PC_ST_U32(p, 16, g_pc_gte.sxy[1]); _PC_ST_U32(p, 24, g_pc_gte.sxy[2]); } while (0)
#define gte_stsxy1_g4b(p) do { _PC_ST_U32(p, 32, g_pc_gte.sxy[2]); } while (0)
#define gte_stsxy3_f4a(p) do { _PC_ST_U32(p, 8, g_pc_gte.sxy[0]); _PC_ST_U32(p, 12, g_pc_gte.sxy[1]); _PC_ST_U32(p, 16, g_pc_gte.sxy[2]); } while (0)
#define gte_stsxy1_f4b(p) do { _PC_ST_U32(p, 20, g_pc_gte.sxy[2]); } while (0)
#define gte_stsxy3_ft4a(p) do { _PC_ST_U32(p, 8, g_pc_gte.sxy[0]); _PC_ST_U32(p, 16, g_pc_gte.sxy[1]); _PC_ST_U32(p, 24, g_pc_gte.sxy[2]); } while (0)
#define gte_stsxy1_ft4b(p) do { _PC_ST_U32(p, 32, g_pc_gte.sxy[2]); } while (0)
#define gte_stsxy3_gt4a(p) do { _PC_ST_U32(p, 8, g_pc_gte.sxy[0]); _PC_ST_U32(p, 0x14, g_pc_gte.sxy[1]); _PC_ST_U32(p, 0x20, g_pc_gte.sxy[2]); } while (0)
#define gte_stsxy1_gt4b(p) do { _PC_ST_U32(p, 0x2C, g_pc_gte.sxy[2]); } while (0)
#define gte_stsxy3_gt3(p) do { _PC_ST_U32(p, 8, g_pc_gte.sxy[0]); _PC_ST_U32(p, 20, g_pc_gte.sxy[1]); _PC_ST_U32(p, 32, g_pc_gte.sxy[2]); } while (0)
#define gte_stsxy4_f4a(p) do { _PC_ST_U32(p, 8, g_pc_gte.sxy[0]); _PC_ST_U32(p, 12, g_pc_gte.sxy[1]); _PC_ST_U32(p, 16, g_pc_gte.sxy[2]); } while (0)
#define gte_stsxy4_f4b(p) do { _PC_ST_U32(p, 20, g_pc_gte.sxy[2]); } while (0)
#define gte_stsxy1_tile(p) do { _PC_ST_U32(p, 8, g_pc_gte.sxy[2]); } while (0)

#endif /* GTE_H */
