/* Original freestanding PPE homebrew: clear two dirty cache lines, not
 * the surrounding data. No operating-system calls or host adapters. */
enum { CACHE_BLOCK = 128, BLOCKS = 5 };
_Alignas(CACHE_BLOCK) static volatile unsigned char buffer[CACHE_BLOCK * BLOCKS];

unsigned long guest_entry(void) {
    for (unsigned long i=0;i<sizeof buffer;i++)
        buffer[i]=(unsigned char)((i&63u)+1u);
    /* RA=0 means zero, even when GPR0 is nonzero. Both addresses are
     * intentionally not on a block boundary. */
    __asm__ volatile ("li 0,192\n\tdcbz 0,%0"
                      : : "r"(&buffer[CACHE_BLOCK+37]) : "r0","memory");
    __asm__ volatile ("dcbz %0,%1"
                      : : "b"(buffer),"r"(3ul*CACHE_BLOCK+127ul) : "memory");
    for (unsigned long i=0;i<sizeof buffer;i++) {
        unsigned long block=i/CACHE_BLOCK;
        unsigned char want=(block==1 || block==3) ? 0 : (unsigned char)((i&63u)+1u);
        if (buffer[i]!=want) return 7;
    }
    return 42;
}
