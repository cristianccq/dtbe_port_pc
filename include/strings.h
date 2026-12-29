#ifndef _PC_STRINGS_H
#define _PC_STRINGS_H

#include <string.h>

#ifdef __cplusplus
extern "C" {
#endif

static inline void bzero(void *s, unsigned int n) {
    memset(s, 0, n);
}

static inline void bcopy(const void *src, void *dst, unsigned int n) {
    memmove(dst, src, n);
}

#ifdef __cplusplus
}
#endif

#endif /* _PC_STRINGS_H */
