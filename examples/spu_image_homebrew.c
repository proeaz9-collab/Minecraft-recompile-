/* Original PPC64 prep program. Public LV2 syscall IDs and compact names.
 * It prepares real SPU image/thread metadata without calling group start. */
typedef unsigned u32;
typedef unsigned long u64;
typedef struct {u32 type,handle,segs,nsegs;} Image;
typedef struct {u32 size,name,type;} Group;
typedef struct {u32 name,size,option;} Thread;
typedef struct {u64 arg[4];} Args;
#define TAG 0xdec0789au
#define E_INVALID 0x80010002u
#define E_NO_SUCH 0x80010005u
#define E_MISSING 0x80010006u
#define E_NO_EXEC 0x80010007u
#define E_BUSY 0x8001000au
#define E_FAULT 0x8001000du
#define E_AGAIN 0x80010001u

static inline u32 sc6(u64 op,u64 a,u64 b,u64 c,u64 d,u64 e,u64 f){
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
static u32 open(Image *img,const char *name){return sc6(156,(u64)img,(u64)name,0,0,0,0);}
static u32 info(Image *img,u32 *entry,u32 *count){return sc6(155,(u64)img,(u64)entry,(u64)count,0,0,0);}
static u32 close(Image *img){return sc6(158,(u64)img,0,0,0,0,0);}
static u32 create(u32 *id,unsigned n){return sc6(170,(u64)id,n,120,0,0,0);}
static u32 prepare(u32 *id,u32 group,u32 slot,Image *img,Thread *thread,Args *args){
    return sc6(172,(u64)id,group,slot,(u64)img,(u64)thread,(u64)args);
}
static const char path[]="/app_home/worker.elf",label[]="worker";

unsigned long guest_entry(void){
    Image image={TAG,TAG,TAG,TAG};
    if(open(&image,"/app_home/missing.elf")!=E_MISSING || open(&image,"/app_home/damaged.elf")!=E_NO_EXEC ||
       open(&image,"/app_home/short.elf")!=E_NO_EXEC || image.type!=TAG || image.handle!=TAG ||
       image.segs!=TAG || image.nsegs!=TAG)return 10;
    if(open((Image *)(u64)path,path)!=E_FAULT || open(&image,path))return 11;
    if(image.type!=1 || !image.handle || image.segs || image.nsegs)return 12;
    u32 e=TAG,n=TAG;
    if(info(&image,&e,&e)!=E_INVALID || info(&image,&e,(u32 *)(u64)path)!=E_FAULT || e!=TAG)return 13;
    if(info(&image,&e,&n) || e!=0x200 || n!=2)return 14;
    Image bad=image;
    bad.type=0;
    if(info(&bad,&e,&n)!=E_INVALID)return 15;
    if(sc6(169,2,0,0,0,0,0))return 16;
    u32 g=0,tid=TAG,second=TAG;
    Thread desc={(u32)(u64)label,sizeof label,0};
    Args args={{0x1122334455667788ul,27ul,0x89abcdef01234567ul,42ul}};
    if(create(&g,2) || !g || prepare(&tid,g,2,&image,&desc,&args)!=E_INVALID ||
       prepare(&tid,g,0,&image,&desc,(Args *)0)!=E_FAULT || tid!=TAG)return 17;
    if(prepare(&tid,g,0,&image,&desc,&args) || tid==TAG || !tid)return 18;
    if(prepare(&second,g,0,&image,&desc,&args)!=E_BUSY || second!=TAG)return 19;
    if(close(&image) || close(&image)!=E_NO_SUCH || info(&image,&e,&n)!=E_NO_SUCH ||
       prepare(&second,g,1,&image,&desc,&args)!=E_NO_SUCH || second!=TAG)return 20;
    /* The prepared thread retains its snapshot after the public handle closes.
     * A separate group can reserve another bounded image without seeing it. */
    Image other[4];
    for(unsigned i=0;i<3;i++)if(open(&other[i],path))return 21;
    if(open(&other[3],path)!=E_AGAIN)return 22;
    if(sc6(171,g,0,0,0,0,0) || open(&other[3],path))return 23;
    for(unsigned i=0;i<4;i++)if(close(&other[i]))return 24;
    if(create(&g,1) || open(&image,path) || prepare(&tid,g,0,&image,&desc,&args) || close(&image))return 25;
    /* No thread start call here; native validation inspects prepared metadata. */
    return 42;
}
