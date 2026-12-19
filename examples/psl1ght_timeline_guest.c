/* Original timeline lookup: select a read-only cue using absolute signed
 * 64-bit sample indices. Even short cue tables can have far-away epochs. */
typedef struct { double begin, when; unsigned rate, count; } Timeline;
_Static_assert(sizeof(Timeline)==24,"timeline wire layout");

static long nearest(double time) {
    union { double bits; long ticks; } result;
    __asm__ volatile ("fctid %0,%1" : "=f"(result.bits) : "f"(time));
    return result.ticks;
}

static __attribute__((noinline)) long cue_index(const Timeline *t) {
    if (!t->rate || t->rate>32768 || !t->count || t->count>8 ||
        !(t->begin>=-0x1p40 && t->begin<=0x1p40) ||
        !(t->when>=-0x1p40 && t->when<=0x1p40)) return -1;
    double rate=(double)t->rate;
    long first=(long)(t->begin*rate);
    long wanted=nearest(t->when*rate);
    long index=wanted-first;
    return index>=0 && (unsigned long)index<t->count ? index : -1;
}

#ifdef HB_TIMELINE_REFERENCE
static unsigned long truncated_bits(double time) {
    union { double bits; unsigned long ticks; } result;
    __asm__ volatile ("fctidz %0,%1" : "=f"(result.bits) : "f"(time));
    return result.ticks;
}
unsigned long guest_entry(void) {
    Timeline a={0x1p21-0x1.4p-10,0x1p21+0x1p-11,1024,6};
    Timeline b={0x1p22-0x1.4p-10,0x1p22+0x1.8p-10,1024,6};
    Timeline c={-0x1p22-0x1.8p-11,-0x1p22+0x1.4p-9,1024,6};
    if(cue_index(&a)!=2 || cue_index(&b)!=4 || cue_index(&c)!=2)return 1;
    b.count=3;
    if(cue_index(&b)!=-1)return 2;
    if(nearest(2.5)!=2 || nearest(3.5)!=4 || nearest(-3.5)!=-4)return 3;
    if(truncated_bits(0x1p63)!=0x7ffffffffffffffful ||
       truncated_bits(-0x1.0000000000001p63)!=0x8000000000000000ul ||
       truncated_bits(__builtin_nan(""))!=0x8000000000000000ul)return 4;
    return 42;
}
#else
extern int sysFsOpen(const char *,int,int *,void *,unsigned long);
extern int sysFsRead(int,void *,unsigned long,unsigned long *);
extern int sysFsLseek(int,long,int,unsigned long *);
extern int sysFsClose(int);
unsigned long _initialize(void) {
    Timeline header;
    int fd;
    if(sysFsOpen("/app_home/timeline.bin",0,&fd,(void *)0,0))return 2;
    unsigned long n=0,result=3;
    if(!sysFsRead(fd,&header,sizeof header,&n) && n==sizeof header) {
        long index=cue_index(&header);
        result=4;
        if(index>=0) {
            unsigned long pos=0, offset=sizeof header+(unsigned long)index*4;
            result=5;
            if(!sysFsLseek(fd,(long)offset,0,&pos) && pos==offset) {
                unsigned cue=0;
                result=6;
                if(!sysFsRead(fd,&cue,sizeof cue,&n) && n==sizeof cue)result=cue;
            }
        }
    }
    return sysFsClose(fd) ? 7 : result;
}
#endif
