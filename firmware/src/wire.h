#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>
enum { ECG=0, PPG=1, END=2, HEAD=10, PAYLOAD=244 };
static inline unsigned width(unsigned kind) { return kind==ECG ? 17 : 14; }
struct item { uint32_t seq; uint8_t kind, bytes[17]; };
struct batch { unsigned n; uint8_t buf[PAYLOAD]; };
static inline void le32(uint8_t *p, uint32_t v) {
    for (unsigned i=0; i<4; i++) p[i]=(uint8_t)(v>>(i*8));
}
static inline void make_item(struct item *p, unsigned kind, uint32_t seq,
                             uint64_t t, const uint8_t *raw) {
    p->seq=seq; p->kind=kind;
    le32(p->bytes, (uint32_t)t); le32(p->bytes+4,(uint32_t)(t>>32));
    memcpy(p->bytes+8,raw,width(kind)-8);
}
static inline unsigned capacity(unsigned mtu, unsigned kind) {
    unsigned cap=mtu>247 ? 247 : mtu;
    return cap>HEAD+3 ? (cap-HEAD-3)/width(kind) : 0;
}
static inline void append(struct batch *b, const struct item *p, uint32_t sid) {
    if (!b->n) {
        b->buf[0]=0x11+p->kind;
        le32(b->buf+2,sid); le32(b->buf+6,p->seq);
    }
    unsigned n=width(p->kind);
    memcpy(b->buf+HEAD+b->n*n,p->bytes,n);
    b->buf[1]=++b->n;
}
/* Reflected CRC32 over records, excluding notification headers. */
static inline uint32_t wire_crc(uint32_t state, const uint8_t *p, unsigned n) {
    while (n--) {
        state ^= *p++;
        for (unsigned i=0;i<8;i++)
            state=(state>>1)^((0u-(state&1u))&0xedb88320u);
    }
    return state;
}
