/* Original restart probe using the pinned upstream public sys_fs import stubs. */
typedef unsigned u32;
typedef unsigned long u64;
typedef signed long s64;
extern int sysFsOpen(const char *,int,int *,const void *,u64);
extern int sysFsClose(int);
extern int sysFsRead(int,void *,u64,u64 *);
extern int sysFsWrite(int,const void *,u64,u64 *);
extern int sysFsLseek(int,s64,int,u64 *);

#define MISSING 0x80010006u
#define EXIST 0x80010014u
#define BADFD 0x8001002au
#define ROFS 0x80010026u
#define TOO_BIG 0x80010020u
#define BAD_ADDRESS 0x8001000du
#define MAGIC 0x48534231u
enum { WRITE=1, READWRITE=2, CREAT=0100, EXCL=0200, TRUNC=01000 };
static const char slot[]="/dev_hdd0/home/00000001/savedata/HOMEBREWAOT/state.bin";
static const char other[]="/dev_hdd0/home/00000001/savedata/HOMEBREWAOT/other.bin";
static const char bundled[]="/app_home/probe.txt";

static u32 input(void){
    register u64 value __asm__("r3");
    register u64 op __asm__("r11")=0x4840;
    __asm__ volatile("sc":"=r"(value):"r"(op):"memory");
    return (u32)value;
}
static void present(void){
    register u64 op __asm__("r11")=0x4845;
    __asm__ volatile("sc"::"r"(op):"r3","memory");
}
static int read_count(u32 *count){
    int fd=-1;
    const u32 rc=(u32)sysFsOpen(slot,0,&fd,(void *)0,0);
    if(rc==MISSING){*count=0;return fd!=-1 ? 1 : 0;}
    if(rc || fd<3)return 2;
    u32 words[4]={0};
    u64 n=99,pos=99;
    if(sysFsRead(fd,words,sizeof words,&n) || n!=sizeof words ||
       words[0]!=MAGIC || words[1]>99999 || words[2] || words[3]!=~words[1])return 3;
    if(sysFsRead(fd,words,1,&n) || n || sysFsLseek(fd,-4,2,&pos) || pos!=12 ||
       sysFsRead(fd,words,4,&n) || n!=4 || words[0]!=words[3])return 4;
    if((u32)sysFsWrite(fd,words,4,&n)!=BADFD || n || sysFsClose(fd))return 5;
    *count=words[1];
    return 0;
}
u64 _initialize(void){
    const u32 intent=input();
    u32 count;
    int rc=read_count(&count);
    if(rc)return 100010u+(u32)rc;
    if(!(intent&0x01000000))return count;
    if(count==99999)return 100006;
    int fd=-1;
    if((u32)sysFsOpen(other,CREAT|WRITE,&fd,(void *)0,0)!=ROFS || fd!=-1 ||
       (u32)sysFsOpen(bundled,CREAT|WRITE,&fd,(void *)0,0)!=ROFS || fd!=-1)return 100020;
    if(count && ((u32)sysFsOpen(slot,CREAT|EXCL|WRITE,&fd,(void *)0,0)!=EXIST || fd!=-1))return 100021;
    if(sysFsOpen(slot,CREAT|TRUNC|READWRITE,&fd,(void *)0,0) || fd<3)return 100022;
    const u32 data[3]={MAGIC,count+1,~(count+1)};
    u64 n=99,pos=99;
    if((u32)sysFsWrite(fd,data,65537,&n)!=TOO_BIG || n ||
       (u32)sysFsWrite(fd,(void *)(u64)0xf1230000,1,&n)!=BAD_ADDRESS || n ||
       sysFsLseek(fd,0,1,&pos) || pos)return 100023;
    if(sysFsWrite(fd,data,8,&n) || n!=8 ||
       sysFsLseek(fd,4,1,&pos) || pos!=12 ||
       sysFsWrite(fd,data+2,4,&n) || n!=4)return 100024;
    /* Scripted fault case crosses one frame while the writer remains open. */
    if(intent==0x0100ff00u)present();
    if(sysFsClose(fd))return 100025;
    if(intent==0x0100fe00u)present();
    if(intent==0x0100ff00u)return *(volatile const u32 *)(u64)0xf1230000u;
    return count+1;
}
