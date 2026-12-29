/* Small zlib/deflate decoder (RFC 1950/1951), enough for A.VFS: its table and its "ZP00" files are zlib streams. */

#include <string.h>
#include "inflate.h"

typedef struct {
    const unsigned char *in, *in_end;
    unsigned bits, count;
    unsigned char *out;
    size_t out_len, out_cap;
    int error;
} State;

typedef struct {
    unsigned short counts[16];
    unsigned short symbols[320];
} Huffman;

static unsigned get_bits(State *s, int n) {
    while (s->count < (unsigned)n) {
        if (s->in >= s->in_end) {
            s->error = 1;
            return 0;
        }
        s->bits |= (unsigned)*s->in++ << s->count;
        s->count += 8;
    }
    unsigned v = s->bits & ((1u << n) - 1);
    s->bits >>= n;
    s->count -= n;
    return v;
}

static int build(Huffman *h, const unsigned char *lengths, int n) {
    unsigned short offs[16];
    int i;
    memset(h->counts, 0, sizeof(h->counts));
    for (i = 0; i < n; i++) h->counts[lengths[i]]++;
    h->counts[0] = 0;
    offs[1] = 0;
    for (i = 1; i < 15; i++) offs[i + 1] = offs[i] + h->counts[i];
    for (i = 0; i < n; i++)
        if (lengths[i]) h->symbols[offs[lengths[i]]++] = (unsigned short)i;
    return 0;
}

static int decode(State *s, const Huffman *h) {
    int code = 0, first = 0, index = 0, len;
    for (len = 1; len < 16; len++) {
        code |= (int)get_bits(s, 1);
        int count = h->counts[len];
        if (code - count < first) return h->symbols[index + (code - first)];
        index += count;
        first += count;
        first <<= 1;
        code <<= 1;
        if (s->error) return -1;
    }
    s->error = 1;
    return -1;
}

static int put(State *s, unsigned char c) {
    if (s->out_len >= s->out_cap) {
        s->error = 2;
        return -1;
    }
    s->out[s->out_len++] = c;
    return 0;
}

static const unsigned short LEN_BASE[29] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31,
                                             35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
static const unsigned char LEN_EXTRA[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2,
                                            3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
static const unsigned short DIST_BASE[30] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129,
                                             193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097,
                                             6145, 8193, 12289, 16385, 24577};
static const unsigned char DIST_EXTRA[30] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6,
                                             6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};

static int codes(State *s, const Huffman *lit, const Huffman *dist) {
    for (;;) {
        int sym = decode(s, lit);
        if (s->error) return -1;
        if (sym < 256) {
            if (put(s, (unsigned char)sym)) return -1;
        } else if (sym == 256) {
            return 0;
        } else {
            sym -= 257;
            if (sym >= 29) return s->error = 1, -1;
            unsigned len = LEN_BASE[sym] + get_bits(s, LEN_EXTRA[sym]);
            int d = decode(s, dist);
            if (d < 0 || d >= 30) return s->error = 1, -1;
            size_t back = DIST_BASE[d] + get_bits(s, DIST_EXTRA[d]);
            if (s->error || back > s->out_len) return s->error = 1, -1;
            while (len--) {
                if (put(s, s->out[s->out_len - back])) return -1;
            }
        }
    }
}

static int fixed_block(State *s) {
    static Huffman lit, dist;
    static int ready;
    if (!ready) {
        unsigned char l[288];
        int i;
        for (i = 0; i < 144; i++) l[i] = 8;
        for (; i < 256; i++) l[i] = 9;
        for (; i < 280; i++) l[i] = 7;
        for (; i < 288; i++) l[i] = 8;
        build(&lit, l, 288);
        for (i = 0; i < 30; i++) l[i] = 5;
        build(&dist, l, 30);
        ready = 1;
    }
    return codes(s, &lit, &dist);
}

static int dynamic_block(State *s) {
    static const unsigned char ORDER[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
    unsigned char lengths[320];
    Huffman lencode, lit, dist;
    int nlen = (int)get_bits(s, 5) + 257;
    int ndist = (int)get_bits(s, 5) + 1;
    int ncode = (int)get_bits(s, 4) + 4;
    int i;
    if (s->error || nlen > 286 || ndist > 30) return s->error = 1, -1;
    memset(lengths, 0, sizeof(lengths));
    for (i = 0; i < ncode; i++) lengths[ORDER[i]] = (unsigned char)get_bits(s, 3);
    build(&lencode, lengths, 19);
    i = 0;
    while (i < nlen + ndist) {
        int sym = decode(s, &lencode);
        if (s->error) return -1;
        if (sym < 16) {
            lengths[i++] = (unsigned char)sym;
        } else {
            unsigned char v = 0;
            int rep;
            if (sym == 16) {
                if (i == 0) return s->error = 1, -1;
                v = lengths[i - 1];
                rep = 3 + (int)get_bits(s, 2);
            } else if (sym == 17) {
                rep = 3 + (int)get_bits(s, 3);
            } else {
                rep = 11 + (int)get_bits(s, 7);
            }
            if (i + rep > nlen + ndist) return s->error = 1, -1;
            while (rep--) lengths[i++] = v;
        }
    }
    build(&lit, lengths, nlen);
    build(&dist, lengths + nlen, ndist);
    return codes(s, &lit, &dist);
}

long zlib_inflate(const void *src, size_t src_len, void *dst, size_t dst_cap) {
    State s;
    int last;
    memset(&s, 0, sizeof(s));
    s.in = (const unsigned char *)src;
    s.in_end = s.in + src_len;
    s.out = (unsigned char *)dst;
    s.out_cap = dst_cap;
    if (src_len < 2 || (s.in[0] & 0x0F) != 8 || ((s.in[0] << 8) | s.in[1]) % 31 != 0) return -1;
    s.in += 2;
    do {
        last = (int)get_bits(&s, 1);
        int type = (int)get_bits(&s, 2);
        if (s.error) return -1;
        if (type == 0) {
            s.bits = 0;
            s.count = 0;
            if (s.in_end - s.in < 4) return -1;
            unsigned len = s.in[0] | (s.in[1] << 8);
            unsigned nlen = s.in[2] | (s.in[3] << 8);
            s.in += 4;
            if ((len ^ 0xFFFF) != nlen || (size_t)(s.in_end - s.in) < len) return -1;
            while (len--)
                if (put(&s, *s.in++)) return -1;
        } else if (type == 1) {
            if (fixed_block(&s)) return -1;
        } else if (type == 2) {
            if (dynamic_block(&s)) return -1;
        } else {
            return -1;
        }
    } while (!last);
    return (long)s.out_len;
}
