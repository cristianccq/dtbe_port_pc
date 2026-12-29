#ifndef DTBE_MATH_BLOCK_COPY_H
#define DTBE_MATH_BLOCK_COPY_H

/* Portable PC replacement for dtbe_decomp/include/engine/math/block_copy.h. */

#include "common.h"
#include <libgte.h>

EXTERN_C_BEGIN
void *memcpy(void *dst, const void *src, unsigned int n);
EXTERN_C_END

#define copy32Bytes(dst, src) memcpy((dst), (src), 32)
#define copy32BytesFixed(dst, src) memcpy((dst), (src), 32)
#define copy32BytesFixedLow(dst, src) memcpy((dst), (src), 32)
#define copy32BytesFixedV0(dst, src) memcpy((dst), (src), 32)
#define copy32BytesFixedV0SrcOut(dst, src) memcpy((dst), (src), 32)
#define copy32BytesScratch(dst, src) memcpy((dst), (src), 32)
#define copy32BytesLocal(dst, src) memcpy((dst), (src), 32)
#define copy32BytesLocalDstFirst(dst, src) memcpy((dst), (src), 32)
#define copy32BytesFixedLowDstFirst(dst, src) memcpy((dst), (src), 32)
#define copy32BytesFixedBarrier(dst, src) memcpy((dst), (src), 32)
#define copy32BytesFromResult(dst, result) memcpy((dst), (result), 32)

static inline MATRIX *copyMatrix(MATRIX *dst, MATRIX *src) {
    memcpy(dst, src, sizeof(MATRIX));
    return dst;
}

#endif /* DTBE_MATH_BLOCK_COPY_H */
