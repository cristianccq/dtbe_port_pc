#ifndef DRA_INFLATE_H
#define DRA_INFLATE_H

#include <stddef.h>

/* Inflates the zlib stream at src into dst; returns the inflated size, or -1 if the stream is bad or does not fit. */
long zlib_inflate(const void *src, size_t src_len, void *dst, size_t dst_cap);

#endif
