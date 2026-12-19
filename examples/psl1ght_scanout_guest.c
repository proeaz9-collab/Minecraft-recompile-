/* Original guest: only public imported functions, no private presentation.
 * Pitches are different; padding is deliberately filled with unrelated data. */
typedef unsigned u32;
extern int gcmInitBodyEx(u32 *,u32,u32,const void *);
extern int gcmGetConfiguration(u32 *);
extern int gcmAddressToOffset(const void *,u32 *);
extern int gcmSetDisplayBuffer(unsigned char,u32,u32,u32,u32);
extern int gcmSetFlip(void *,unsigned char);
extern int gcmGetCurrentDisplayBufferId(unsigned char *);
static _Alignas(1048576) u32 io[1048576/4];
unsigned long _initialize(void){
    u32 ctx,cfg[6],oa,ob;unsigned char active=255;
    if(gcmInitBodyEx(&ctx,32768,sizeof io,io) || gcmGetConfiguration(cfg) || cfg[2]<8192 || cfg[3]!=sizeof io)return 1;
    volatile u32 *a=(volatile u32 *)(unsigned long)(cfg[0]+1024);
    volatile u32 *b=(volatile u32 *)(unsigned long)(cfg[0]+4096);
    if(gcmAddressToOffset((void*)a,&oa)||gcmAddressToOffset((void*)b,&ob)||oa!=1024||ob!=4096)return 2;
    if(gcmSetDisplayBuffer(2,oa,64,16,9)||gcmSetDisplayBuffer(5,ob,128,16,9))return 3;
    for(u32 y=0;y<9;y++)for(u32 x=0;x<16;x++){
        u32 border=(x==0 || x==15 || y==0 || y==8);
        a[y*16+x]=border ? 0xff1c3352 : ((x+y)&1) ? 0xffed6545 : 0xff5dddaa;
        b[y*32+x]=border ? 0xff1c3352 : (x<8) ? 0xff435ee5 : 0xfff9c649;
        b[y*32+x+16]=0xffff00ff;
    }
    if(gcmSetFlip((void*)(unsigned long)ctx,2))return 4;
    if(gcmGetCurrentDisplayBufferId(&active)||active!=2)return 5;
    if(gcmSetFlip((void*)(unsigned long)ctx,5))return 6;
    if(gcmGetCurrentDisplayBufferId(&active)||active!=5)return 7;
    return 42;
}
