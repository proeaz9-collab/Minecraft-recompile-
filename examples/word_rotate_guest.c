/* Original freestanding C. No assembly; these values are actually loaded. */
static volatile unsigned word=0x12345678u, count=13;
unsigned long guest_entry(void) {
    unsigned x=word, k=count&31u;
    unsigned rotated=(x<<k)|(x>>((0u-k)&31u));
    unsigned packed=(rotated&0xff00ff00u)|((x>>4)&0xf0u)|((x<<4)&0xf00u);
    return packed^0x8a00074au;
}
