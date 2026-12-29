#ifndef DTBE_MATH_DIVIDE_H
#define DTBE_MATH_DIVIDE_H

/* Portable PC replacement for dtbe_decomp/include/engine/math/divide.h. */

#include "common.h"
#include "gte.h"

EXTERN_C_BEGIN

s32 divide12(s32 numerator, s32 denominator);
s32 divide16(s32 numerator, s32 denominator);

static inline s32 divideFixed(s32 numerator, s32 denominator, s32 shift) {
    s32 leadingZeros;
    s32 up;

    if (numerator == 0) {
        return 0;
    }
    if (denominator == 0) {
        return numerator < 0 ? (s32)0x80000000 : 0x7FFFFFFF;
    }
    gte_leadingZeros(numerator, leadingZeros);
    up = leadingZeros - 1;
    if (up > shift) {
        up = shift;
    } else if (up < shift) {
        denominator >>= shift - up;
    }
    if (denominator == 0) {
        return numerator < 0 ? (s32)0x80000000 : 0x7FFFFFFF;
    }
    return (s32)((s32)((u32)numerator << up) / denominator);
}

static inline s32 mul12(s32 a, s32 b) {
    return (s32)(((s64)a * b) >> 12);
}

EXTERN_C_END

#endif /* DTBE_MATH_DIVIDE_H */
