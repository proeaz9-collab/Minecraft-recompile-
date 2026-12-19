/* Original homebrew: render resource-driven VMX strips via public GCM I/O. */
#include "vmx_rgba_filter.h"

typedef unsigned int u32;
typedef unsigned char u8;
extern int sysFsOpen(const char *,int,int *,void *,unsigned long);
extern int sysFsRead(int,void *,unsigned long,unsigned long *);
extern int sysFsClose(int);
extern int gcmInitBodyEx(u32 *,u32,u32,const void *);
extern int gcmGetConfiguration(u32 *);
extern int gcmAddressToOffset(const void *,u32 *);
extern int gcmSetDisplayBuffer(unsigned char,u32,u32,u32,u32);
extern int gcmSetFlip(void *,unsigned char);
extern int gcmGetCurrentDisplayBufferId(unsigned char *);

static _Alignas(16) u8 strips[4][16], rgb[2][16];
static _Alignas(1048576) u32 io[1048576/4];

unsigned long _initialize(void){
    unsigned long read=0;
    int fd;
    if(sysFsOpen("/app_home/vmx-frame.rgba",0,&fd,(void *)0,0))return 2;
    int status=sysFsRead(fd,strips,sizeof strips,&read);
    int closed=sysFsClose(fd);
    if(status || closed || read!=sizeof strips)return 3;
    hb_vmx_filter(rgb[0],strips[0],strips[2]);
    hb_vmx_filter(rgb[1],strips[1],strips[3]);

    u32 ctx,cfg[6],offset;
    if(gcmInitBodyEx(&ctx,32768,sizeof io,io) || gcmGetConfiguration(cfg) ||
       cfg[2]<8192 || cfg[3]!=sizeof io)return 4;
    volatile u32 *target=(volatile u32 *)(unsigned long)(cfg[0]+1024);
    if(gcmAddressToOffset((const void *)target,&offset) ||
       gcmSetDisplayBuffer(3,offset,64,16,9))return 5;
    for(unsigned y=0;y<9;y++)for(unsigned x=0;x<16;x++){
        u32 word=0xff1c3352u;
        if(x>0 && x<15 && y>0 && y<8){
            const u8 *p=&rgb[((y>>1)+(x>>2))&1][(x&3)*4];
            word=((u32)p[3]<<24)|((u32)p[0]<<16)|((u32)p[1]<<8)|p[2];
        }
        target[y*16+x]=word;
    }
    u8 active=255;
    if(gcmSetFlip((void *)(unsigned long)ctx,3) ||
       gcmGetCurrentDisplayBufferId(&active) || active!=3)return 6;
    return 42;
}
