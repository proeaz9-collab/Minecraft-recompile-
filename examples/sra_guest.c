/* Ordinary original C; variable shift amounts are bounded for defined input. */
static volatile int a=-1003;
static volatile long b=-((long)385<<32)-71L;
static volatile unsigned amount=3;
unsigned long guest_entry(void){
    int w=a;long d=b;unsigned n=amount;
    unsigned long word=(unsigned long)((w>>(n&31))+(w>>4));
    unsigned long wide=(unsigned long)((d>>(n&63))+(d>>34));
    return word+wide+206695301457UL;
}
