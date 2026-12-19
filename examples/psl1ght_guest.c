/* Original freestanding program. The four called functions come exclusively
 * from unmodified PSL1GHT import stubs; this file contains no syscall or
 * knowledge of descriptors, NIDs, module records or emulator trap values. */
extern int sysFsOpen(const char *,int,int *,void *,unsigned long);
extern int sysFsRead(int,void *,unsigned long,unsigned long *);
extern int sysFsClose(int);
extern int sysFsLseek(int,long,int,unsigned long *);
unsigned long _initialize(void) {
    int fd;
    int status=sysFsOpen("/app_home/data.bin",0,&fd,(void *)0,0);
    if(status)return (unsigned long)(long)status;
    unsigned word=0;unsigned long n=0,pos=0,len=0;
    status=sysFsLseek(fd,0,2,&len);
    if(!status)status=sysFsLseek(fd,5,0,&pos);
    if(!status && pos==5)status=sysFsLseek(fd,-1,1,&pos);
    if(!status && pos==4 && len>=4)status=sysFsRead(fd,&word,4,&n);
    int closed=sysFsClose(fd);
    if(status)return (unsigned long)(long)status;
    if(closed)return (unsigned long)(long)closed;
    if(n!=4)return ~0ul;
    return word;
}
