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
typedef struct {u32 begin,end,current,callback;} Context;
typedef struct {volatile u32 put,get,ref;} Control;
extern Control *gcmGetControlRegister(void);
static volatile u32 *target(Context *c,u32 offset,u32 x,u32 y,u32 w,u32 h){
    volatile u32 *p=(volatile u32*)(unsigned long)c->current;
    *p++=0x40194;*p++=0xfeed0000;             /* local color0 DMA */
    *p++=0x80200;*p++=16<<16;*p++=9<<16;     /* surface extent */
    *p++=0xc0208;*p++=0x03040128;*p++=128;*p++=offset;
    *p++=0x40220;*p++=1;                      /* enabled color target 0 */
    *p++=0x808c0;*p++=(w<<16)|x;*p++=(h<<16)|y;
    return p;
}
static int flush(Context *c,Control *ctl,volatile u32 *p){
    u32 put;c->current=(u32)(unsigned long)p;
    if(gcmAddressToOffset((const void*)p,&put))return 1;
    ctl->put=put;
    return gcmGetControlRegister()!=ctl || ctl->get!=put;
}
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
    Context *c=(Context*)(unsigned long)ctx;Control *ctl=gcmGetControlRegister();
    if(!ctl)return 8;
    volatile u32 *p=target(c,ob,3,2,10,5);
    *p++=0x41d90;*p++=0xffb656db;*p++=0x41d94;*p++=0xf0;
    *p++=0x40100;*p++=0;                     /* ordinary trailing NOP */
    if(flush(c,ctl,p) || b[2*32+3]!=0xffb656db || b[6*32+12]!=0xffb656db ||
       b[2*32+2]!=0xff435ee5 || b[2*32+16]!=0xffff00ff)return 9;
    if(gcmSetFlip((void*)(unsigned long)ctx,5) || gcmGetCurrentDisplayBufferId(&active) || active!=5)return 10;

    /* Geometry in mapped main RAM; only the RSX consumer writes the final
     * orange and green target pixels. Opposite winding across a shared edge. */
    volatile u32 *v=io+0x90000/4;
    v[0]=0x40800000;v[1]=0x40400000;v[2]=0xf08030ff;
    v[3]=0x41000000;v[4]=0x40400000;v[5]=0xf08030ff;
    v[6]=0x40800000;v[7]=0x40e00000;v[8]=0xf08030ff;
    v[9]=0x41000000;v[10]=0x40e00000;v[11]=0x68d270ff;
    v[12]=0x41000000;v[13]=0x40400000;v[14]=0x68d270ff;
    v[15]=0x40800000;v[16]=0x40e00000;v[17]=0x68d270ff;
    u32 vert;if(gcmAddressToOffset((const void*)v,&vert))return 11;
    p=target(c,ob,5,3,3,4);
    *p++=0x41740;*p++=0xc22;*p++=0x41680;*p++=0x80000000u|vert;
    *p++=0x4174c;*p++=0xc44;*p++=0x4168c;*p++=0x80000000u|(vert+8);
    *p++=0x41808;*p++=5;*p++=0x41814;*p++=0x05000000;
    *p++=0x41808;*p++=0;
    if(flush(c,ctl,p) || b[3*32+5]!=0xfff08030 || b[6*32+7]!=0xff68d270 ||
       b[3*32+4]!=0xffb656db || b[3*32+16]!=0xffff00ff)return 12;
    if(gcmSetFlip((void*)(unsigned long)ctx,5) || gcmGetCurrentDisplayBufferId(&active) || active!=5)return 13;
    return 42;
}
