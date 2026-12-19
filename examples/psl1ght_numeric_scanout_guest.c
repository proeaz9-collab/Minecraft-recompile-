/* Original numeric scanout: no title data, SDK binaries or private service IDs.
 * The freestanding oracle below shares arithmetic, not PS3 imports or host I/O. */
typedef unsigned u32;
typedef struct {
    int bias;
    unsigned span;
    float f_a,f_c;
    double d_a,d_c;
} Controls;
_Static_assert(sizeof(Controls)==32,"binary layout");
enum { WIDTH=16, HEIGHT=9, PIXELS=WIDTH*HEIGHT, STAGED=160 };
static _Alignas(128) volatile u32 staged[STAGED];

static __attribute__((noinline)) float fused_float(float a,float c,float b) { return a*c-b; }
static __attribute__((noinline)) double fused_double(double a,double c,double b) { return a*c-b; }

static int render(const Controls *params,unsigned phase) {
    int bias=params->bias;
    unsigned span=params->span;
    if (bias< -63 || bias>63 || span<2 || span>15) return 1;
    int quotient=bias/(int)span;
    float small=-fused_float(params->f_a,params->f_c,1.0f)*0x1p26f;
    double wide=-fused_double(params->d_a,params->d_c,1.0)*0x1p54;
    if ((small!=0.0f && small!=1.0f) || (wide!=0.0 && wide!=1.0)) return 1;

    /* dcbz touches only normal PPE staging RAM, not the GCM local aperture. */
    for(unsigned i=0;i<STAGED;i++)staged[i]=0xfeedfaceu;
    for(unsigned i=0;i<STAGED;i+=32)
        __asm__ volatile ("dcbz 0,%0" : : "r"(&staged[i]) : "memory");
    for(unsigned y=1;y<HEIGHT-1;y++)for(unsigned x=1;x<WIDTH-1;x++){
        unsigned red=(unsigned)(72+quotient)+19u*(unsigned)(int)small+11u*phase;
        unsigned green=40u+(x+3u*phase)/span+23u*(unsigned)(int)wide;
        unsigned blue=48u+(x+y+phase)/span;
        staged[y*WIDTH+x]=0xff000000u|(red<<16)|(green<<8)|blue;
    }
    return 0;
}

#ifdef HB_NUMERIC_REFERENCE
extern long numeric_read(void *,unsigned long);
extern long numeric_write(const void *,unsigned long);
unsigned long guest_entry(void){
    Controls params;
    if(numeric_read(&params,sizeof params)!=(long)sizeof params)return 3;
    for(unsigned phase=0;phase<2;phase++){
        if(render(&params,phase))return 4;
        if(numeric_write((const void *)staged,PIXELS*4)!=PIXELS*4)return 11;
    }
    return 42;
}
#else
extern int sysFsOpen(const char *,int,int *,void *,unsigned long);
extern int sysFsRead(int,void *,unsigned long,unsigned long *);
extern int sysFsClose(int);
extern int gcmInitBodyEx(u32 *,u32,u32,const void *);
extern int gcmGetConfiguration(u32 *);
extern int gcmAddressToOffset(const void *,u32 *);
extern int gcmSetDisplayBuffer(unsigned char,u32,u32,u32,u32);
extern int gcmSetFlip(void *,unsigned char);
extern int gcmGetCurrentDisplayBufferId(unsigned char *);
static _Alignas(1048576) u32 io[1048576/4];

unsigned long _initialize(void){
    Controls params;
    unsigned long n=0;
    int fd;
    if(sysFsOpen("/app_home/numeric.bin",0,&fd,(void *)0,0))return 2;
    int status=sysFsRead(fd,&params,sizeof params,&n);
    int closed=sysFsClose(fd);
    if(status || closed || n!=sizeof params)return 3;
    if(render(&params,0))return 4;

    u32 ctx,cfg[6],oa,ob;
    if(gcmInitBodyEx(&ctx,32768,sizeof io,io) || gcmGetConfiguration(cfg) ||
       cfg[2]<8192 || cfg[3]!=sizeof io)return 5;
    volatile u32 *a=(volatile u32 *)(unsigned long)(cfg[0]+1024);
    volatile u32 *b=(volatile u32 *)(unsigned long)(cfg[0]+4096);
    if(gcmAddressToOffset((const void*)a,&oa)||gcmAddressToOffset((const void*)b,&ob))return 6;
    if(gcmSetDisplayBuffer(2,oa,64,WIDTH,HEIGHT)||gcmSetDisplayBuffer(5,ob,128,WIDTH,HEIGHT))return 7;
    unsigned char active=255;
    for(unsigned i=0;i<PIXELS;i++)a[i]=staged[i];
    if(gcmSetFlip((void*)(unsigned long)ctx,2)||gcmGetCurrentDisplayBufferId(&active)||active!=2)return 8;
    if(render(&params,1))return 4;
    for(unsigned y=0;y<HEIGHT;y++)for(unsigned x=0;x<WIDTH;x++)b[y*32+x]=staged[y*WIDTH+x];
    if(gcmSetFlip((void*)(unsigned long)ctx,5)||gcmGetCurrentDisplayBufferId(&active)||active!=5)return 9;
    return 42;
}
#endif
