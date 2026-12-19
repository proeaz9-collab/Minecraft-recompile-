/* Original interactive fixture. All imports use public PSL1GHT stubs;
 * no private present syscall, host screenshot callback, or retail input. */
typedef unsigned u32;
typedef struct {u32 begin,end,current,callback;} Context;
typedef struct {volatile u32 put,get,ref;} Control;
typedef struct {int len;unsigned short button[64];} PadData;
_Static_assert(sizeof(PadData)==132,"unexpected pad ABI");

extern int ioPadInit(u32);
extern int ioPadGetData(u32,PadData *);
extern int ioPadEnd(void);
extern int sysFsOpen(const char *,int,int *,void *,unsigned long);
extern int sysFsRead(int,void *,unsigned long,unsigned long *);
extern int sysFsClose(int);
extern int gcmInitBodyEx(u32 *,u32,u32,const void *);
extern int gcmGetConfiguration(u32 *);
extern Control *gcmGetControlRegister(void);
extern int gcmAddressToOffset(const void *,u32 *);
extern int gcmSetDisplayBuffer(unsigned char,u32,u32,u32,u32);
extern int gcmSetFlip(void *,unsigned char);
extern u32 gcmGetFlipStatus(void);
extern void gcmResetFlipStatus(void);
extern int gcmGetCurrentDisplayBufferId(unsigned char *);

static _Alignas(1048576) u32 io[1048576/4];
static int rectangle(Context *c,Control *ctl,u32 out,u32 x,u32 y,u32 w,u32 h,u32 color){
    volatile u32 *p=(volatile u32 *)(unsigned long)c->current;
    *p++=0x40194;*p++=0xfeed0000;
    *p++=0x80200;*p++=16<<16;*p++=9<<16;
    *p++=0xc0208;*p++=0x03040128;*p++=128;*p++=out;
    *p++=0x40220;*p++=1;
    *p++=0x808c0;*p++=(w<<16)|x;*p++=(h<<16)|y;
    *p++=0x41d90;*p++=color;*p++=0x41d94;*p++=0xf0;
    u32 end;
    c->current=(u32)(unsigned long)p;
    if(gcmAddressToOffset((void*)p,&end))return 1;
    ctl->put=end;
    return gcmGetControlRegister()!=ctl || ctl->get!=end;
}
unsigned long _initialize(void){
    int fd;u32 palette[3];unsigned long size=0;
    if(sysFsOpen("/app_home/marker.rgb",0,&fd,(void*)0,0))return 11;
    int reading=sysFsRead(fd,palette,sizeof palette,&size);
    if(sysFsClose(fd) || reading || size!=sizeof palette)return 12;
    u32 bg=__builtin_bswap32(palette[0]),idle=__builtin_bswap32(palette[1]),down=__builtin_bswap32(palette[2]);
    if((bg&idle&down)>>24!=255 || bg==idle || bg==down || idle==down)return 13;
    u32 ctx,cfg[6],out;
    if(gcmInitBodyEx(&ctx,32768,sizeof io,io) || gcmGetConfiguration(cfg) || cfg[2]<8192 || sizeof io!=cfg[3])return 14;
    volatile u32 *fb=(volatile u32 *)(unsigned long)(cfg[0]+4096);
    if(gcmAddressToOffset((const void*)fb,&out) || out!=4096 || gcmSetDisplayBuffer(3,out,128,16,9))return 15;
    Context *c=(Context *)(unsigned long)ctx;
    Control *ctl=gcmGetControlRegister();
    if(!ctl || ioPadInit(1))return 16;
    for(u32 j=0;j<9;j++)fb[32*j+16]=0xffb037df; /* guard just outside image width */
    u32 lx=128,ly=128,held=0;
    for(u32 step=0;step<6;step++){
        PadData report;
        if(ioPadGetData(0,&report))return 17;
        if(report.len!=0){
            if(report.len!=8 || report.button[6]>255 || report.button[7]>255)return 18;
            lx=report.button[6];ly=report.button[7];held=report.button[3]&0x40;
        }
        u32 x=(15*lx)>>8,y=(8*ly)>>8,color=held?down:idle;
        if(rectangle(c,ctl,out,0,0,16,9,bg) || rectangle(c,ctl,out,x,y,2,2,color))return 19;
        if(fb[32*y+x]!=color || fb[32*(y+1)+x+1]!=color || fb[32*y+16]!=0xffb037df)return 20;
        unsigned char slot=255;
        gcmResetFlipStatus();
        if(gcmGetFlipStatus()==0)return 23;
        if(gcmSetFlip((void *)(unsigned long)ctx,3))return 21;
        /* This runs on the next host tick, after the guest yielded a frame. */
        if(gcmGetFlipStatus()!=0 || gcmGetCurrentDisplayBufferId(&slot) || slot!=3)return 24;
    }
    return ioPadEnd()?22:42;
}
