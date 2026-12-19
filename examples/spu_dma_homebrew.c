/* Public LV2 start/join fixture. Original test data and ELF inputs only. */
typedef unsigned u32;
typedef unsigned long u64;
typedef struct {u32 type,handle,segs,nsegs;} Image;
typedef struct {u64 arg[4];} Args;
#define TAG 0xdec0789au
#define E_STATE 0x8001000fu

static inline u32 sc(u64 op,u64 a,u64 b,u64 c,u64 d,u64 e,u64 f){
    register u64 r3 __asm__("r3")=a;
    register u64 r4 __asm__("r4")=b;
    register u64 r5 __asm__("r5")=c;
    register u64 r6 __asm__("r6")=d;
    register u64 r7 __asm__("r7")=e;
    register u64 r8 __asm__("r8")=f;
    register u64 r11 __asm__("r11")=op;
    __asm__ volatile("sc" : "+r"(r3),"+r"(r4),"+r"(r5),"+r"(r6),"+r"(r7),"+r"(r8),"+r"(r11) :
                     : "r0","r9","r10","r12","ctr","lr","cr0","memory");
    return (u32)r3;
}

static _Alignas(16) volatile struct {
    u32 before[4],data[4],after[4];
} block;
static _Alignas(16) const u32 read_only[4]={0xdeadbeefu,0xfffffffdu,0xabcdefabu,0x12345678u};
static const char whole[]="/app_home/whole.elf",narrow[]="/app_home/narrow.elf",
                  late[]="/app_home/late.elf",limit[]="/app_home/limit.elf",
                  insert[]="/app_home/insert.elf",insertlate[]="/app_home/insertlate.elf",
                  gather[]="/app_home/gather.elf",gatherbad[]="/app_home/gatherbad.elf",
                  scatter[]="/app_home/scatter.elf",scatterbad[]="/app_home/scatterbad.elf",
                  scatterlate[]="/app_home/scatterlate.elf",
                  paused[]="/app_home/paused.elf",pausedbad[]="/app_home/pausedbad.elf",
                  pausedstop[]="/app_home/pausedstop.elf",
                  scatterpause[]="/app_home/scatterpause.elf",
                  scatterpausebad[]="/app_home/scatterpausebad.elf";

static inline u32 reserve(volatile u32 *at){
    u32 value;
    __asm__ volatile("lwarx %0,0,%1" : "=&r"(value) : "r"(at) : "memory");
    return value;
}
static inline unsigned conditional_store(volatile u32 *at,u32 value){
    unsigned stored;
    __asm__ volatile("stwcx. %1,0,%2\n\tli %0,0\n\tbne 1f\n\tli %0,1\n\t1:"
                    : "=&r"(stored) : "r"(value),"r"(at) : "cr0","memory");
    return stored;
}

static void reset(void){
    for(unsigned n=0;n<4;n++){block.before[n]=0xa0a0a0a0u;block.after[n]=0xb0b0b0b0u;}
    block.data[0]=41;block.data[1]=100;block.data[2]=0xfffffffcu;block.data[3]=90000;
}

static u32 create(u32 *out,u32 n){return sc(170,(u64)out,n,120,0,0,0);}
static u32 destroy(u32 id){return sc(171,id,0,0,0,0,0);}
static u32 start(u32 g){return sc(173,g,0,0,0,0,0);}
static u32 join(u32 g,u32 *c,u32 *s){return sc(178,g,(u64)c,(u64)s,0,0,0);}
static u32 status(u32 thread,u32 *v){return sc(165,thread,(u64)v,0,0,0,0);}

static unsigned prep_flag(u32 *out,u32 g,u32 index,const char *path,u64 get,u64 put,u32 flag){
    Image im;
    const Args args={{(get&0xffffffffu)<<32,(put&0xffffffffu)<<32,(u64)flag<<32,0}};
    if(sc(156,(u64)&im,(u64)path,0,0,0,0))return 1;
    if(sc(172,(u64)out,g,index,(u64)&im,0,(u64)&args))return 2;
    return sc(158,(u64)&im,0,0,0,0,0)?3:0;
}
static unsigned prep(u32 *out,u32 g,u32 index,const char *path,u64 get,u64 put){
    return prep_flag(out,g,index,path,get,put,0);
}

static int guards(void){
    for(unsigned n=0;n<4;n++)if(block.before[n]!=0xa0a0a0a0u || block.after[n]!=0xb0b0b0b0u)return 0;
    return 1;
}

static int failed_flag(const char *path,u64 get,u64 put,u32 flag){
    u32 g,one,two,output=TAG,why=TAG;
    reset();
    u64 ea=(u64)&block.data[0];
    if(create(&g,2) || prep(&one,g,0,whole,ea,ea) || prep_flag(&two,g,1,path,get,put,flag))return 1;
    if(reserve(&block.data[0])!=41 || start(g)!=E_STATE)return 2;
    if(!conditional_store(&block.data[0],41))return 3; /* failed transaction must not invalidate */
    if(block.data[0]!=41 || block.data[1]!=100 || block.data[2]!=0xfffffffcu || block.data[3]!=90000 || !guards())return 4;
    if(join(g,&why,&output)!=E_STATE || status(one,&output)!=E_STATE || status(two,&output)!=E_STATE ||
       why!=TAG || output!=TAG)return 5;
    return destroy(g)?6:0;
}
static int failed(const char *path,u64 get,u64 put){return failed_flag(path,get,put,0);}

static unsigned insert_case(const char *path,u64 ea,u32 word_one){
    u32 g,one,two,out=TAG,cause=TAG;
    /* Insertion must preserve the bytes produced by the first (staged) SPU.
       Byte 1, halfword 6 and word 12 are replaced; all other bytes survive. */
    block.data[0]=0x11223344u; block.data[1]=0x55667788u;
    block.data[2]=0x99aabbccu; block.data[3]=0xddeeff00u;
    if(create(&g,2) || prep(&one,g,0,whole,ea,ea) || prep(&two,g,1,path,ea,ea) ||
       start(g) || !guards())return 24;
    if(block.data[0]!=0x11e9334bu || block.data[1]!=word_one ||
       block.data[2]!=0x99aabbd3u || block.data[3]!=0x89abcdefu)return 25;
    if(join(g,&cause,&out) || cause!=2 || out || status(one,&out) || out!=0x1122334bu ||
       status(two,&out) || out!=0x11e9334bu || destroy(g))return 26;
    return 0;
}

unsigned long guest_entry(void){
    const u64 ea=(u64)&block.data[0],ro=(u64)read_only;
    if(sc(169,2,0,0,0,0,0))return 10;
    if(failed(late,ea,ea))return 11;
    if(failed(whole,ea,ro))return 12;
    if(failed(whole,0xf1000000u,ea))return 13;
    if(failed(whole,ea+2,ea))return 14;
    if(failed(limit,ea,ea))return 15;
    if(failed(insertlate,ea,ea))return 23;
    if(failed(gatherbad,ea,ea))return 27;
    if(failed(scatterbad,ea,ea))return 28;
    if(failed(scatterlate,ea,ea))return 29;
    if(failed(pausedbad,ea,ea))return 40;
    if(failed(pausedstop,ea,ea))return 41;
    if(failed(scatterpausebad,ea,ea))return 47;
    if(failed_flag(scatterpausebad,ea,ea,1))return 48;
    u32 g,one,two,out=TAG,cause=TAG;
    reset();
    if(create(&g,2) || prep(&one,g,0,whole,ea,ea) || prep(&two,g,1,narrow,ea,ea+4))return 16;
    if(reserve(&block.data[0])!=41 || start(g))return 17;
    if(conditional_store(&block.data[0],TAG) || !guards())return 18;
    if(block.data[0]!=48 || block.data[1]!=207 || block.data[2]!=3 || block.data[3]!=90007)return 19;
    if(join(g,&cause,&out) || cause!=2 || out || status(one,&out) || out!=48 ||
       status(two,&out) || out!=148 || destroy(g))return 20;
    /* An ordinary read-only asset is readable by DMA even though PUT into
       that region is forbidden. We copy to a new writable guest target. */
    if(create(&g,1) || prep(&one,g,0,whole,ro,ea) || start(g) || join(g,&cause,&out) ||
       status(one,&out) || out!=0xdeadbef6u || destroy(g))return 21;
    if(block.data[0]!=0xdeadbef6u || block.data[1]!=4 || block.data[2]!=0xabcdefb2u ||
       block.data[3]!=0x1234567fu || !guards())return 22;
    const unsigned simple=insert_case(insert,ea,0x55660be9u);
    if(simple)return simple;
    const unsigned listed=insert_case(gather,ea,0x55660be9u);
    if(listed)return listed+5;
    const unsigned written=insert_case(scatter,ea,0xa1b2c3d4u);
    if(written)return written+10;
    const unsigned resumed=insert_case(paused,ea,0x55660be9u);
    if(resumed)return resumed+20;
    const unsigned resumed_put=insert_case(scatterpause,ea,0xa1b2c3d4u);
    if(resumed_put)return resumed_put+25;
    return 42;
}
