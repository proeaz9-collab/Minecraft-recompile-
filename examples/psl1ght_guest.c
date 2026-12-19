/* Original freestanding program. The six called functions come exclusively
 * from unmodified PSL1GHT import stubs; this file contains no syscall or
 * knowledge of descriptors, NIDs, module records or emulator trap values. */
extern int sysFsOpen(const char *,int,int *,void *,unsigned long);
extern int sysFsRead(int,void *,unsigned long,unsigned long *);
extern int sysFsClose(int);
extern int sysFsLseek(int,long,int,unsigned long *);
/* The public PSL1GHT sysFSStat layout, declared here without a host libc. */
typedef struct __attribute__((packed)) {
    int mode,uid,gid;
    long atime,mtime,ctime;
    unsigned long size,blksize;
} FsStat;
_Static_assert(sizeof(FsStat)==52 && __builtin_offsetof(FsStat,size)==36,"PPU sysFSStat layout");
extern int sysFsFstat(int,FsStat *);
extern int sysFsStat(const char *,FsStat *);
unsigned long _initialize(void) {
    static const char path[]="/app_home/data.bin";
    FsStat by_path,by_fd;
    int status=sysFsStat(path,&by_path);
    if(status)return (unsigned long)(long)status;
    int fd;
    status=sysFsOpen(path,0,&fd,(void *)0,0);
    if(status)return (unsigned long)(long)status;
    unsigned word=0;unsigned long n=0,pos=0,len=0;
    status=sysFsLseek(fd,0,2,&len);
    if(!status)status=sysFsLseek(fd,5,0,&pos);
    if(!status && pos==5)status=sysFsLseek(fd,-1,1,&pos);
    if(!status)status=sysFsFstat(fd,&by_fd);
    if(!status && pos==4 && by_path.size==len && by_fd.size==len &&
       by_path.mode==0100444 && by_path.mode==by_fd.mode && len>=4)
        status=sysFsRead(fd,&word,4,&n);
    int closed=sysFsClose(fd);
    if(status)return (unsigned long)(long)status;
    if(closed)return (unsigned long)(long)closed;
    if(n!=4)return ~0ul;
    return word;
}
