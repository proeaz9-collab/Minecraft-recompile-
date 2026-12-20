/* An original PPU/GCM program: indexed data feeds a genuine guest texture.
 * The PPU selects two originals and the public SPU group's DMA edits texels.
 * No private presentation, host-provided output, or commercial file is used. */
typedef unsigned u32;
typedef unsigned long u64;
typedef struct {u32 type,handle,segs,nsegs;} Image;
typedef struct {u64 arg[4];} Args;
typedef struct {u32 begin,end,current,callback;} Context;
typedef struct {volatile u32 put,get,ref;} Control;
extern int sysFsOpen(const char *,int,int *,void *,unsigned long);
extern int sysFsRead(int,void *,unsigned long,unsigned long *);
extern int sysFsClose(int);
extern int sysFsLseek(int,long,int,unsigned long *);
extern int gcmInitBodyEx(u32 *,u32,u32,const void *);
extern int gcmGetConfiguration(u32 *);
extern int gcmAddressToOffset(const void *,u32 *);
extern int gcmSetDisplayBuffer(unsigned char,u32,u32,u32,u32);
extern int gcmSetFlip(void *,unsigned char);
extern int gcmGetCurrentDisplayBufferId(unsigned char *);
extern u32 gcmGetFlipStatus(void);
extern void gcmResetFlipStatus(void);
extern Control *gcmGetControlRegister(void);
static _Alignas(1048576) u32 io[1048576/4];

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

static int setup_spu(volatile u32 *texture,u32 *group,u32 *row0,u32 *row1){
    Image im;
    const u32 red_green=0x00100400u,green_blue=0x00000826u;
#ifdef HB_TEXTURE_MAILBOX
    /* The workers must receive their row addresses from the live mailbox. */
    (void)texture;
    const Args a={{0,((u64)red_green<<32)|red_green,0,0}};
    const Args b={{0,((u64)green_blue<<32)|green_blue,0,0}};
#else
    const Args a={{(u64)(u32)(u64)texture<<32,((u64)red_green<<32)|red_green,0,0}};
    const Args b={{(u64)(u32)(u64)(texture+16)<<32,((u64)green_blue<<32)|green_blue,0,0}};
#endif
    if(sc(169,2,0,0,0,0,0) || sc(170,(u64)group,2,120,0,0,0) ||
       sc(156,(u64)&im,(u64)"/app_home/texture-worker.elf",0,0,0,0))return 1;
    if(sc(172,(u64)row0,*group,0,(u64)&im,0,(u64)&a) || sc(172,(u64)row1,*group,1,(u64)&im,0,(u64)&b) ||
       sc(158,(u64)&im,0,0,0,0,0))return 2;
    return 0;
}

#ifdef HB_TEXTURE_MAILBOX
static int matches(const volatile u32 *texture,const u32 *expected){
    return texture[0]==expected[0] && texture[1]==expected[1] &&
           texture[16]==expected[2] && texture[17]==expected[3];
}

static int run_mailbox(u32 g,u32 row0,u32 row1,const volatile u32 *texture,
                       const u32 *palette,unsigned reject){
    enum { RELEASE=73 };
    const u32 bad_state=0x8001000fu,busy=0x8001000au,sentinel=~0u;
    u32 cause=sentinel,status=sentinel;
    if(sc(173,g,0,0,0,0,0) ||
       sc(190,row1,(u32)(u64)(texture+16),0,0,0,0) ||
       sc(190,row1,reject?RELEASE+1:RELEASE,0,0,0,0) ||
       sc(190,row0,(u32)(u64)texture,0,0,0,0) ||
       !matches(texture,palette) ||
       sc(178,g,(u64)&cause,(u64)&status,0,0,0)!=busy ||
       cause!=sentinel || status!=sentinel)return 1;
    const u32 rc=sc(190,row0,RELEASE,0,0,0,0);
    if(reject){
        /* The second worker has staged its first texel before rejecting the
         * word. The entire transaction must be gone, including row 0. */
        if(rc!=bad_state || !matches(texture,palette) ||
           sc(178,g,(u64)&cause,(u64)&status,0,0,0)!=bad_state ||
           sc(165,row0,(u64)&cause,0,0,0,0)!=bad_state ||
           sc(165,row1,(u64)&status,0,0,0,0)!=bad_state)return 2;
        return cause!=sentinel || status!=sentinel;
    }
    const u32 updated[4]={palette[0]+0x00100400u,palette[1]+0x00100400u,
                          palette[2]+0x00000826u,palette[3]+0x00000826u};
    if(rc || !matches(texture,updated) || sc(178,g,(u64)&cause,(u64)&status,0,0,0) ||
       cause!=2 || status)return 3;
    if(sc(165,row0,(u64)&cause,0,0,0,0) || sc(165,row1,(u64)&status,0,0,0,0))return 4;
    return cause!=updated[0] || status!=updated[2];
}
#else
static int run_spu(u32 g,u32 row0,u32 row1,const volatile u32 *texture){
    u32 cause=0,status=~0u,first=0,second=0;
    if(sc(173,g,0,0,0,0,0) || sc(178,g,(u64)&cause,(u64)&status,0,0,0) || cause!=2 || status)return 1;
    if(sc(165,row0,(u64)&first,0,0,0,0) || sc(165,row1,(u64)&second,0,0,0,0))return 2;
    return first!=texture[0] || second!=texture[16];
}
#endif

static volatile u32 *target(Context *c,u32 out,u32 x,u32 y,u32 w,u32 h){
    volatile u32 *p=(volatile u32 *)(u64)c->current;
    *p++=0x40194;*p++=0xfeed0000;
    *p++=0x80200;*p++=16<<16;*p++=9<<16;
    *p++=0xc0208;*p++=0x03040128;*p++=128;*p++=out;
    *p++=0x40220;*p++=1;
    *p++=0x808c0;*p++=(w<<16)|x;*p++=(h<<16)|y;
    return p;
}
static int flush(Context *c,Control *ctl,volatile u32 *p){
    u32 put;c->current=(u32)(u64)p;
    if(gcmAddressToOffset((const void *)p,&put))return 1;
    ctl->put=put;
    return gcmGetControlRegister()!=ctl || ctl->get!=put;
}

static int draw_texture(Context *c,Control *ctl,u32 out,u32 tex,u32 v){
    volatile u32 *p=target(c,out,4,2,8,4);
    *p++=0x81a00;*p++=tex;*p++=0x1a52a;
    *p++=0x41a10;*p++=0xaae4;
    *p++=0x41a18;*p++=0x00020002;      /* two by two */
    *p++=0x41840;*p++=0x00100040;      /* depth 1 and pitch 64 */
    *p++=0x41a08;*p++=0x30303;
    *p++=0x41a0c;*p++=0x80000000;
    *p++=0x41a14;*p++=0x01012000;
    *p++=0x41740;*p++=0x1422;*p++=0x41680;*p++=0x80000000u|v;
    *p++=0x4174c;*p++=0x1444;*p++=0x4168c;*p++=0x80000008u|v;
    *p++=0x41760;*p++=0x1422;*p++=0x416a0;*p++=0x8000000cu|v;
    *p++=0x41808;*p++=5;*p++=0x41814;*p++=0x05000000;
    *p++=0x41808;*p++=0;
    return flush(c,ctl,p);
}

static unsigned read_pack(int fd,u32 palette[2][4]){
    u32 table[4];
    u64 length=0,pos=0,size=0;
    if(sysFsLseek(fd,0,2,&length) || sysFsLseek(fd,0,0,&pos) ||
       sysFsRead(fd,table,sizeof table,&size) || size!=sizeof table)return 11;
    if(table[0]!=0x54585031u || table[1]!=2)return 12; /* TXP1, two records */
    for(unsigned j=0;j<2;j++){
        const u32 offset=table[2+j];
        if(offset<sizeof table || (offset&3) || (u64)offset+16>length)return 12;
    }
    if((u64)table[2]+16>table[3] && (u64)table[3]+16>table[2])return 12;
    for(unsigned j=0;j<2;j++){
        const u32 offset=table[2+j];
        if(sysFsLseek(fd,(long)offset,0,&pos) || pos!=offset ||
           sysFsRead(fd,palette[j],16,&size) || size!=16)return 11;
        for(unsigned k=0;k<4;k++)if((palette[j][k]>>24)!=255)return 12;
    }
    return 0;
}

unsigned long _initialize(void){
    int fd;u32 palette[2][4];
    if(sysFsOpen("/app_home/packs/texture.hbpack",0,&fd,(void*)0,0))return 10;
    unsigned asset_status=read_pack(fd,palette);
    if(sysFsClose(fd) && !asset_status)asset_status=11;
    if(asset_status)return asset_status;
    u32 ctx,cfg[6],out,to,vo;
    if(gcmInitBodyEx(&ctx,32768,sizeof io,io) || gcmGetConfiguration(cfg) || cfg[2]<8192 || cfg[3]!=sizeof io)return 13;
    volatile u32 *fb=(volatile u32 *)(u64)(cfg[0]+4096),*tex=io+0x80000/4,*v=io+0x90000/4;
    if(gcmAddressToOffset((const void*)fb,&out)||gcmAddressToOffset((const void*)tex,&to)||
       gcmAddressToOffset((const void*)v,&vo)||out!=4096||to!=0x80000||vo!=0x90000)return 14;
    if(gcmSetDisplayBuffer(4,out,128,16,9))return 15;
    Context *c=(Context *)(u64)ctx;Control *ctl=gcmGetControlRegister();
    if(!ctl)return 16;
    static const u32 geometry[][4]={
        {0x40800000,0x40000000,0,0}, {0x41400000,0x40000000,0x3f800000,0},
        {0x40800000,0x40c00000,0,0x3f800000}, {0x40800000,0x40c00000,0,0x3f800000},
        {0x41400000,0x40c00000,0x3f800000,0x3f800000}, {0x41400000,0x40000000,0x3f800000,0}
    };
    for(unsigned k=0;k<6;k++){
        v[5*k]=geometry[k][0];v[5*k+1]=geometry[k][1];v[5*k+2]=0xffffffffu;
        v[5*k+3]=geometry[k][2];v[5*k+4]=geometry[k][3];
    }
    for(unsigned k=0;k<9;k++)fb[32*k+16]=0xffd137b1u;
    for(unsigned y=0;y<2;y++)for(unsigned x=0;x<16;x++)
        tex[y*16+x]=x<2?palette[0][y*2+x]:0x0055ff00u;

    u32 group=0,row0=0,row1=0;
    if(setup_spu(tex,&group,&row0,&row1))return 17;
    volatile u32 *p=target(c,out,0,0,16,9);
    *p++=0x41d90;*p++=0xff152237;*p++=0x41d94;*p++=0xf0;
    if(flush(c,ctl,p))return 18;
    for(unsigned frame=0;frame<3;frame++){
#ifdef HB_TEXTURE_MAILBOX
        if(frame && run_mailbox(group,row0,row1,tex,palette[0],frame==1))return 19;
#else
        if(frame==2)for(unsigned y=0;y<2;y++)for(unsigned x=0;x<2;x++)
            tex[y*16+x]=palette[1][y*2+x];
        if(frame && run_spu(group,row0,row1,tex))return 19;
#endif
        if(draw_texture(c,ctl,out,to,vo))return 20;
        if(fb[2*32+4]!=tex[0] || fb[3*32+11]!=tex[1] ||
           fb[4*32+4]!=tex[16] || fb[5*32+11]!=tex[17] ||
           fb[5*32+16]!=0xffd137b1u || tex[2]!=0x0055ff00u || tex[18]!=0x0055ff00u)return 21;
        gcmResetFlipStatus();
        if(gcmGetFlipStatus()==0 || gcmSetFlip((void *)(u64)ctx,4))return 22;
        unsigned char active=255;
        if(gcmGetFlipStatus()!=0 || gcmGetCurrentDisplayBufferId(&active) || active!=4)return 23;
    }
    return sc(171,group,0,0,0,0,0)?24:42;
}
