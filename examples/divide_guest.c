/* Original freestanding PPE homebrew. Volatile inputs make Clang emit the
 * division instructions rather than folding the quotient at compile time. */
static volatile int word_a=5967,word_b=-143;
static volatile unsigned word_u=0xf0000037u,word_v=16;
static volatile long wide_a=-47000000019l,wide_b=1000000000l;
static volatile unsigned long wide_u=0xf200000000000007ul,wide_v=16;

unsigned long guest_entry(void) {
    int a=word_a,b=word_b;
    unsigned u=word_u,v=word_v;
    long x=wide_a,y=wide_b;
    unsigned long p=wide_u,q=wide_v;
    if (a/b!=-41 || a%b!=104) return 1;
    if (u/v!=0x0f000003u || u%v!=7) return 2;
    if (x/y!=-47 || x%y!=-19) return 3;
    if (p/q!=0x0f20000000000000ul || p%q!=7) return 4;

    /* Read only architecturally defined flags after the zero divisor.
     * A valid subsequent calculation clears OV but not sticky SO or CA. */
    unsigned long err,ok,cr;
    long quotient;
    __asm__ volatile (
        "mtxer %[carry]\n\t"
        "divdo. %[quot],%[small],%[zero]\n\t"
        "mfxer %[err]\n\t"
        "divdo. %[quot],%[small],%[ten]\n\t"
        "mfxer %[ok]\n\t"
        "mfcr %[cr]"
        : [quot] "=&r"(quotient), [err] "=&r"(err), [ok] "=r"(ok), [cr] "=r"(cr)
        : [carry] "r"(0x20000000ul), [small] "r"(-93l), [zero] "r"(0ul), [ten] "r"(10ul)
        : "xer","cr0");
    if (quotient!=-9 || (err&0xe0000000ul)!=0xe0000000ul ||
        (ok&0xe0000000ul)!=0xa0000000ul || ((cr>>28)&15ul)!=9) return 5;
    return 42;
}
