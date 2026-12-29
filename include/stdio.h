#ifndef _PC_STDIO_H
#define _PC_STDIO_H

/* Minimal stdio.h for game sources so MinGW's vsprintf/rename don't collide
 * with dtbe_decomp/include/engine/lib/format.h and PsyQ's libapi.h. */

#ifdef __cplusplus
extern "C" {
#endif

int printf(const char *fmt, ...);
int sprintf(char *buf, const char *fmt, ...);

#ifdef __cplusplus
}
#endif

#endif /* _PC_STDIO_H */
