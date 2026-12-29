#ifndef PC_INLINE_C_H
#define PC_INLINE_C_H

/* Portable PC replacement for PsyQ's inline_c.h (MIPS COP2 macros). */

#include "gte.h"

#define gte_SetGeomScreen(h) pc_gte_set_geom_screen((s32)(h))
#define gte_ldv0(r0) pc_gte_ldv0((r0))
#define gte_ldv3c(r0) pc_gte_ldv3c((r0))
#define gte_stlvnl(r0) pc_gte_stlvnl((VECTOR *)(r0))

#endif /* PC_INLINE_C_H */
