/* Original VMX strip filter. Four RGBA pixels per vector; the alpha lane
 * is kept from the first strip. No game data, OS services or VSX. */
#include <altivec.h>
typedef unsigned char u8;
typedef vector unsigned char Strip;
#ifdef HB_VMX_RESOURCE
extern int sysFsOpen(const char *,int,int *,void *,unsigned long);
extern int sysFsRead(int,void *,unsigned long,unsigned long *);
extern int sysFsClose(int);
static _Alignas(16) u8 first[2][16],second[2][16];
static int load_strip(void){
    int fd;
    unsigned long n=0;
    if(sysFsOpen("/app_home/rgba-strips.bin",0,&fd,(void *)0,0))return 5;
    int status=sysFsRead(fd,first,sizeof first,&n);
    if(status || n!=sizeof first){(void)sysFsClose(fd);return 6;}
    status=sysFsRead(fd,second,sizeof second,&n);
    int closed=sysFsClose(fd);
    return status || closed || n!=sizeof second ? 6 : 0;
}
#else
static _Alignas(16) const u8 first[2][16]={
    {250,12,220,71,5,255,33,119,90,24,166,240,245,95,7,192},
    {75,18,61,44,98,120,64,71,114,42,39,66,77,83,55,91}
};
static _Alignas(16) const u8 second[2][16]={
    {38,72,80,33,2,45,200,13,90,65,95,21,27,200,97,127},
    {20,8,11,4,22,17,3,15,25,16,33,55,28,45,3,39}
};
#endif
static _Alignas(16) const u8 alpha[16]=
    {0,0,0,255,0,0,0,255,0,0,0,255,0,0,0,255};
static _Alignas(16) const u8 brush[16]=
    {0xff,0x07,0x33,0x00,0x0f,0x81,0x40,0xfa,0x88,0x11,0xcc,0xf0,0x69,0xe3,0x52,0xaa};
static _Alignas(16) volatile u8 dest[48],status_bytes[16],blend_out[16];

static __attribute__((noinline)) void filter(u8 *out,const u8 *a,const u8 *b){
    /* Unaligned effective addresses must select their containing 16-byte blocks. */
    Strip va=vec_ld(5,a),vb=vec_ld(11,b);
    Strip high=vec_adds(va,vb),low=vec_subs(va,vb);
    Strip color=vec_avg(high,low);
    vec_st(vec_sel(color,va,vec_ld(3,alpha)),7,out);
}
static int paint_mask(void){
    const Strip a=vec_ld(0,first[0]),b=vec_ld(0,second[0]),mask=vec_ld(0,brush);
    Strip result;
    __asm__ volatile ("vsel %0,%1,%2,%3" : "=v"(result) : "v"(a),"v"(b),"v"(mask));
    vec_st(result,0,(u8 *)blend_out);
    for(unsigned i=0;i<16;i++){
        unsigned m=brush[i];
        if(blend_out[i]!=(u8)((first[0][i]&~m)|(second[0][i]&m)))return 0;
    }
    return 1;
}
static int saturated(void){
    vec_st((Strip)vec_mfvscr(),0,(u8 *)status_bytes);
    return (status_bytes[15]&1)!=0;
}
static int compare(unsigned row){
    for(unsigned i=0;i<16;i++){
        unsigned a=first[row][i],b=second[row][i];
        unsigned sum=a+b,diff=a>b ? a-b : 0;
        if(sum>255)sum=255;
        unsigned want=(i%4==3) ? a : ((sum+diff+1)>>1);
        if(dest[16+i]!=want || dest[i]!=0xa5 || dest[32+i]!=0xa5)return 0;
    }
    return 1;
}
unsigned long guest_entry(void){
#ifdef HB_VMX_RESOURCE
    int status=load_strip();
    if(status)return (unsigned)status;
#endif
    for(unsigned i=0;i<48;i++)dest[i]=0xa5;
    const Strip zero={0};
    vec_mtvscr(zero);
    if(saturated())return 1;
    filter((u8 *)dest+16,first[0],second[0]);
    if(!saturated() || !compare(0))return 2;
    filter((u8 *)dest+16,first[1],second[1]);
    if(!saturated() || !compare(1))return 3; /* SAT is sticky */
    vec_mtvscr(zero);
    filter((u8 *)dest+16,first[1],second[1]);
    if(saturated() || !compare(1))return 4;
    if(!paint_mask() || saturated())return 7;
#ifdef HB_VMX_RESOURCE
    return 0x10000u|((unsigned)dest[16]<<8)|dest[19];
#else
    return 42;
#endif
}
