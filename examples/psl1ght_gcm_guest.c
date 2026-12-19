/* Original PPC program; all file and graphics calls are linked to unmodified
 * upstream stubs. No private queue bootstrap, present, syscall or host ABI. */
typedef unsigned u32;
typedef struct { u32 begin,end,current,callback; } Context;
typedef struct { volatile u32 put,get,ref; } Control;
extern int gcmInitBodyEx(u32 *,u32,u32,const void *);
extern Control *gcmGetControlRegister(void);
extern int gcmAddressToOffset(const void *,u32 *);
extern int sysFsOpen(const char *,int,int *,void *,unsigned long);
extern int sysFsRead(int,void *,unsigned long,unsigned long *);
extern int sysFsClose(int);
static _Alignas(1048576) u32 io[1048576/4];
unsigned long _initialize(void){
    u32 ctx,offset,vertex,color=0;
    unsigned long n=0;int fd;
    if(sysFsOpen("/app_home/color",0,&fd,(void*)0,0) || sysFsRead(fd,&color,4,&n) || sysFsClose(fd) || n!=4)return 1;
    if(gcmInitBodyEx(&ctx,262144,sizeof io,io))return 2;
    Context *c=(Context*)(unsigned long)ctx;
    Control *ctl=gcmGetControlRegister();
    if(!ctl || c->current!=c->begin || c->end<=c->begin || ctl->ref!=0xffffffff)return 3;
    u32 *v=io+0x90000/4;
    if(gcmAddressToOffset(v,&vertex) || vertex!=0x90000)return 4;
    /* The packed BE positions + RGBA bytes live outside the command fragment. */
    v[0]=0x41000000;v[1]=0x41800000;v[2]=color;
    v[3]=0x42c00000;v[4]=0x41800000;v[5]=color;
    v[6]=0x41000000;v[7]=0x42800000;v[8]=color;
    volatile u32 *p=(volatile u32*)(unsigned long)c->current;
    *p++=0x81d90;*p++=0xff1c3352;*p++=0xf0;
    *p++=0x41740;*p++=0xc22;*p++=0x41680;*p++=0x80000000u|vertex;
    *p++=0x4174c;*p++=0xc44;*p++=0x4168c;*p++=0x80000000u|(vertex+8);
    *p++=0x41808;*p++=5;*p++=0x41814;*p++=0x02000000;*p++=0x41808;*p++=0;
    c->current=(u32)(unsigned long)p;
    if(gcmAddressToOffset((const void*)p,&offset))return 5;
    ctl->put=offset;
    /* Bounded cooperative polling: a public call, not a private submission. */
    if(gcmGetControlRegister()!=ctl || ctl->get!=offset)return 6;
    return 42;
}
