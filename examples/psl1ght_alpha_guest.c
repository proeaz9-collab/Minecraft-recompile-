/* Original public-GCM program: alpha comparisons on four ARGB texels. */
typedef unsigned u32;
typedef struct {u32 begin,end,current,callback;} Context;
typedef struct {volatile u32 put,get,ref;} Control;
extern int gcmInitBodyEx(u32 *,u32,u32,const void *);
extern int gcmGetConfiguration(u32 *);
extern int gcmAddressToOffset(const void *,u32 *);
extern int gcmSetDisplayBuffer(unsigned char,u32,u32,u32,u32);
extern int gcmSetFlip(void *,unsigned char);
extern Control *gcmGetControlRegister(void);
static _Alignas(1048576) u32 io[1048576/4];

static int draw(Context *c,Control *ctl,u32 out,u32 tex,u32 verts,u32 mode){
    volatile u32 *p=(volatile u32 *)(unsigned long)c->current;
    *p++=0x40194;*p++=0xfeed0000;                                /* color 0 DMA local */
    *p++=0x80200;*p++=16<<16;*p++=9<<16;
    *p++=0xc0208;*p++=0x03040128;*p++=128;*p++=out;
    *p++=0x40220;*p++=1;
    *p++=0x808c0;*p++=(8u<<16)|4;*p++=(4u<<16)|2;
    *p++=0x40304;*p++=mode<8;                                    /* alpha enable */
    *p++=0x80308;*p++=mode<8 ? 0x200u+mode : 0x200u;           /* alpha comparison */
#if defined(HB_BAD_ALPHA)
    *p++=256;                                                   /* out-of-range alpha ref */
#else
    *p++=128;                                                   /* edge 127, 128, 255 */
#endif
    *p++=0x81a00;*p++=tex;*p++=0x1a52a;
    *p++=0x41a10;*p++=0xaae4;
    *p++=0x41a18;*p++=0x00020002;
    *p++=0x41840;*p++=0x00100040;
    *p++=0x41a08;*p++=0x30303;
    *p++=0x41a0c;*p++=0x80000000;
    *p++=0x41a14;*p++=0x01012000;
    *p++=0x41740;*p++=0x1422;*p++=0x41680;*p++=0x80000000u|verts;
    *p++=0x4174c;*p++=0x1444;*p++=0x4168c;*p++=0x80000008u|verts;
    *p++=0x41760;*p++=0x1422;*p++=0x416a0;*p++=0x8000000cu|verts;
    *p++=0x41808;*p++=5;*p++=0x41814;*p++=0x05000000;
    *p++=0x41808;*p++=0;
    u32 put;c->current=(u32)(unsigned long)p;
    if(gcmAddressToOffset((const void *)p,&put))return 1;
    ctl->put=put;
    return gcmGetControlRegister()!=ctl || ctl->get!=put;
}

unsigned long _initialize(void){
    u32 ctx,cfg[6],out,tex,verts;
    if(gcmInitBodyEx(&ctx,32768,sizeof io,io) || gcmGetConfiguration(cfg))return 10;
    volatile u32 *fb=(volatile u32 *)(unsigned long)(cfg[0]+4096),*t=io+0x80000/4,*v=io+0x90000/4;
    if(gcmAddressToOffset((const void*)fb,&out) || gcmAddressToOffset((const void*)t,&tex) ||
       gcmAddressToOffset((const void*)v,&verts) || gcmSetDisplayBuffer(4,out,128,16,9))return 11;
    Control *ctl=gcmGetControlRegister();
    if(!ctl)return 12;
    t[0]=0x00b04315u;t[1]=0x7f237699u;t[16]=0x80dc8444u;t[17]=0xff40b985u;
    static const u32 geometry[][4]={
        {0x40800000,0x40000000,0,0}, {0x41400000,0x40000000,0x3f800000,0},
        {0x40800000,0x40c00000,0,0x3f800000}, {0x40800000,0x40c00000,0,0x3f800000},
        {0x41400000,0x40c00000,0x3f800000,0x3f800000}, {0x41400000,0x40000000,0x3f800000,0}
    };
    for(unsigned i=0;i<6;i++){
        v[5*i]=geometry[i][0];v[5*i+1]=geometry[i][1];v[5*i+2]=0xffffffffu;
        v[5*i+3]=geometry[i][2];v[5*i+4]=geometry[i][3];
    }
    for(unsigned mode=0;mode<9;mode++){
        for(unsigned y=0;y<9;y++){
            for(unsigned x=0;x<16;x++)fb[y*32+x]=0xff273a55u;
            fb[y*32+16]=0xffbe4ccd;
        }
        if(draw((Context *)(unsigned long)ctx,ctl,out,tex,verts,mode))return 13;
        if(fb[5*32+16]!=0xffbe4ccdu || gcmSetFlip((void *)(unsigned long)ctx,4))return 14;
    }
    return 42;
}
