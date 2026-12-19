/* Original PPU program driving the public SPU LV2 lifecycle. */
typedef unsigned u32;
typedef unsigned long u64;
typedef struct {u32 type,handle,segs,nsegs;} Image;
typedef struct {u64 arg[4];} Args;
#define TAG 0xdec0789au
#define E_INVALID 0x80010002u
#define E_NO_SUCH 0x80010005u
#define E_BUSY 0x8001000au
#define E_TIMEOUT 0x8001000bu
#define E_FAULT 0x8001000du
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
static const char normal[]="/app_home/normal.elf";
static const Args a={{0x0000000affee2211ul,0x0000001400120123ul,0x0000000811234455ul,0x0000000400000000ul}};
static const Args b={{0xfffffff000000050ul,0x0000000200000002ul,0x0000000100000000ul,0x0000000200000001ul}};
static u32 create(u32 *out,u32 n){return sc(170,(u64)out,n,120,0,0,0);}
static u32 destroy(u32 id){return sc(171,id,0,0,0,0,0);}
static u32 open(Image *im,const char *name){return sc(156,(u64)im,(u64)name,0,0,0,0);}
static u32 close(Image *im){return sc(158,(u64)im,0,0,0,0,0);}
static u32 prepare(u32 *out,u32 group,u32 index,Image *im,const Args *args){
    return sc(172,(u64)out,group,index,(u64)im,0,(u64)args);
}
static u32 start(u32 group){return sc(173,group,0,0,0,0,0);}
static u32 join(u32 group,u32 *cause,u32 *status){return sc(178,group,(u64)cause,(u64)status,0,0,0);}
static u32 thread_status(u32 id,u32 *out){return sc(165,id,(u64)out,0,0,0,0);}

static int rejected(const char *path,u32 expected){
    Image good,bad;u32 group,t1,t2,cause=TAG,status=TAG;
    if(create(&group,2) || open(&good,normal) || open(&bad,path))return 1;
    if(prepare(&t1,group,0,&good,&a) || prepare(&t2,group,1,&bad,&b))return 2;
    if(close(&good) || close(&bad) || start(group)!=expected)return 3;
    if(join(group,&cause,&status)!=E_STATE || thread_status(t1,&cause)!=E_STATE ||
       thread_status(t2,&status)!=E_STATE || cause!=TAG || status!=TAG)return 4;
    return destroy(group)?5:0;
}

unsigned long guest_entry(void){
    if(sc(169,2,0,0,0,0,0))return 10;
    if(rejected("/app_home/fault.elf",E_STATE))return 11;
    if(rejected("/app_home/budget.elf",E_TIMEOUT))return 12;
    if(rejected("/app_home/empty.elf",E_STATE))return 13;
    Image image;u32 group,t1,t2,cause=TAG,status=TAG,out=TAG;
    if(create(&group,2) || open(&image,normal) || prepare(&t1,group,0,&image,&a))return 14;
    if(join(group,&cause,&status)!=E_STATE || start(group)!=E_STATE ||
       thread_status(t1,&out)!=E_STATE || out!=TAG || cause!=TAG || status!=TAG)return 15;
    if(prepare(&t2,group,1,&image,&b) || close(&image) || t1==t2)return 16;
    if(start(group) || start(group)!=E_BUSY || destroy(group)!=E_BUSY)return 17;
    if(join(group,&cause,(u32 *)(u64)normal)!=E_FAULT || cause!=TAG ||
       join(group,&cause,&cause)!=E_INVALID || cause!=TAG)return 18;
    if(join(group,&cause,&status) || cause!=2 || status || join(group,&cause,&status)!=E_STATE)return 19;
    if(thread_status(t1,(u32 *)(u64)normal)!=E_FAULT || thread_status(t1,&out) || out!=42 ||
       thread_status(t1,&out)!=E_STATE || out!=42 || thread_status(t2,&out) || out!=0xfffffff5u)return 20;
    /* Reuse the same prepared group: reload fresh local stores and arguments. */
    if(start(group) || join(group,&cause,&status) || cause!=2 || status ||
       thread_status(t2,&out) || out!=0xfffffff5u || thread_status(t1,&out) || out!=42)return 21;
    if(destroy(group) || start(group)!=E_NO_SUCH || thread_status(t1,&out)!=E_NO_SUCH)return 22;
    return 42;
}
