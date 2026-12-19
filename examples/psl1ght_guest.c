/* Original freestanding program. All nine file calls come exclusively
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

typedef struct { unsigned char type,len; char name[256]; } Dirent;
_Static_assert(sizeof(Dirent)==258 && __builtin_offsetof(Dirent,name)==2,"PPU directory-entry layout");
extern int sysFsOpendir(const char *,int *);
extern int sysFsReaddir(int,Dirent *,unsigned long *);
extern int sysFsClosedir(int);

static int named(const Dirent *entry,const char *name,unsigned len){
    if(entry->len!=len || entry->name[len])return 0;
    for(unsigned k=0;k<len;k++)if(entry->name[k]!=name[k])return 0;
    return 1;
}

static unsigned list_assets(void){
    int dir;
    if(sysFsOpendir("/app_home/packs/ui/",&dir))return 0;
    unsigned seen=0;
    for(unsigned i=0;i<4;i++){
        Dirent entry;
        unsigned long n=0;
        if(sysFsReaddir(dir,&entry,&n))break;
        if(!n){
            return sysFsClosedir(dir) ? 0 : seen;
        }
        if(n!=sizeof entry || entry.type!=2)break;
        unsigned bit=named(&entry,"index.bin",9) ? 1u :
                     named(&entry,"empty.dat",9) ? 2u :
                     named(&entry,"data.bin",8) ? 4u : 0u;
        if(!bit || (seen&bit))break;
        seen|=bit;
    }
    (void)sysFsClosedir(dir);
    return 0;
}

static int load_index(unsigned *offset){
    int fd;
    int status=sysFsOpen("/app_home/packs/ui/index.bin",0,&fd,(void *)0,0);
    if(status)return status;
    unsigned long n=0;
    status=sysFsRead(fd,offset,4,&n);
    const int closed=sysFsClose(fd);
    return status ? status : closed ? closed : n==4 && *offset<=64 ? 0 : -1;
}

unsigned long _initialize(void) {
    static const char path[]="/app_home/packs/ui/data.bin";
    FsStat by_path,by_fd;
    if(sysFsStat("/app_home/packs/ui",&by_path) || by_path.mode!=040555)return 0xdecadu;
    const unsigned seen=list_assets();
    int status=sysFsStat(path,&by_path);
    if(seen!=(status ? 3u : 7u))return 0xdecafu;
    if(status)return (unsigned long)(long)status;
    unsigned offset=0;
    if(load_index(&offset))return ~0ul;
    int fd;
    status=sysFsOpen(path,0,&fd,(void *)0,0);
    if(status)return (unsigned long)(long)status;
    unsigned word=0;unsigned long n=0,pos=0,len=0;
    status=sysFsLseek(fd,0,2,&len);
    if(!status)status=sysFsLseek(fd,(long)offset+1,0,&pos);
    if(!status && pos==offset+1)status=sysFsLseek(fd,-1,1,&pos);
    if(!status)status=sysFsFstat(fd,&by_fd);
    if(!status && pos==offset && by_path.size==len && by_fd.size==len &&
       by_path.mode==0100444 && by_path.mode==by_fd.mode)
        status=sysFsRead(fd,&word,4,&n);
    int closed=sysFsClose(fd);
    if(status)return (unsigned long)(long)status;
    if(closed)return (unsigned long)(long)closed;
    if(n!=4)return ~0ul;
    return word;
}
