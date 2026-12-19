/* Original freestanding program. The 3 called functions come exclusively
 * from unmodified PSL1GHT import stubs; this file contains no syscall or
 * knowledge of descriptors, NIDs, module records or emulator trap values. */
extern int sysFsOpen(const char *,int,int *,void *,unsigned long);
extern int sysFsRead(int,void *,unsigned long,unsigned long *);
extern int sysFsClose(int);
unsigned long _initialize(void) {
    int fd;
    int status=sysFsOpen("/app_home/data.bin",0,&fd,(void *)0,0);
    if(status)return (unsigned long)(long)status;
    unsigned word=0;unsigned long n=0;
    status=sysFsRead(fd,&word,4,&n);
    if(status)return (unsigned long)(long)status;
    status=sysFsClose(fd);
    if(status)return (unsigned long)(long)status;
    if(n!=4)return ~0ul;
    return word;
}
