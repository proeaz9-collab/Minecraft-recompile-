#include "rofs.h"
#include <stdbool.h>
#include <string.h>

#define E_ARG   UINT32_C(0x80010002)
#define E_NOENT UINT32_C(0x80010006)
#define E_FAULT UINT32_C(0x8001000d)
#define E_ROFS  UINT32_C(0x80010026)
#define E_BADFD UINT32_C(0x8001002a)
#define E_MFILE UINT32_C(0x8001002c)
#define E_NOTDIR UINT32_C(0x8001002e)
#define E_ISDIR  UINT32_C(0x80010012)
#define E_LONG  UINT32_C(0x80010034)
#define PATH_CAP 128
enum { DIR_HANDLE=CELL_FS_ASSETS+1, DIRENT_BYTES=258 };
static const char root[]="/app_home/";

static int asset_name(const char *name) {
    const size_t first=sizeof root-1;
    if(!name || strncmp(name,root,first))return 0;
    for(size_t i=first, begin=first;i<PATH_CAP;i++){
        const unsigned char c=(unsigned char)name[i];
        if(!c || c=='/'){
            const size_t n=i-begin;
            if(!n || (n==1 && name[begin]=='.') ||
               (n==2 && name[begin]=='.' && name[begin+1]=='.'))return 0;
            if(!c)return 1;
            begin=i+1;
        } else if(!((c>='A'&&c<='Z')||(c>='a'&&c<='z')||
                    (c>='0'&&c<='9')||c=='_'||c=='-'||c=='.'))return 0;
    }
    return 0;
}

/* Neither a duplicate file nor a file/directory name conflict is allowed. */
static bool conflicts(const char *a,const char *b){
    const size_t an=strlen(a), bn=strlen(b), n=an<bn ? an : bn;
    return !strncmp(a,b,n) && (an==bn || (an<bn ? b[n] : a[n])=='/');
}
int cell_fs_mount(CellFs *fs,const char *name,const void *bytes,size_t length) {
    if(!fs || !asset_name(name) || length>CELL_FS_FILE_MAX || (!bytes && length) ||
       fs->count>=CELL_FS_ASSETS) return 0;
    for(unsigned i=0;i<fs->count;i++)if(conflicts(name,fs->assets[i].name))return 0;
    fs->assets[fs->count++]=(CellAsset){name,bytes,length};
    return 1;
}
void cell_fs_close_all(CellFs *fs) {
    if(fs) memset(fs->fd,0,sizeof fs->fd);
}

static uint32_t guest_path(PpuState *s,uint64_t address,char path[PATH_CAP]){
    if(!address || address>UINT32_MAX)return E_FAULT;
    for(size_t i=0;;i++){
        uint64_t ch;
        if(i==PATH_CAP)return E_LONG;
        if(ppu_read(s,address+i,1,&ch))return E_FAULT;
        path[i]=(char)ch;
        if(!ch)return 0;
    }
}

static uint32_t lookup(const CellFs *fs,const char *path,CellFsHandle *out){
    if(!fs)return E_NOENT;
    size_t len=strlen(path);
    const bool slash=len && path[len-1]=='/';
    if(slash)len--;
    if(len==sizeof root-2 && !strncmp(path,root,len)){
        *out=(CellFsHandle){.asset=DIR_HANDLE,.prefix=(unsigned)len+1};
        return 0;
    }
    /* Compare only against complete mounted path components. No normalization
       or host filesystem resolution is used for guest strings. */
    for(unsigned i=0;i<fs->count;i++){
        const char *name=fs->assets[i].name;
        const size_t n=strlen(name);
        if(n<len){
            if(path[n]=='/' && !strncmp(path,name,n))return E_NOTDIR;
        } else if(len && !strncmp(path,name,len)){
            if(n==len){
                if(slash)return E_NOTDIR;
                *out=(CellFsHandle){.asset=i+1};
                return 0;
            }
            if(name[len]=='/'){
                *out=(CellFsHandle){.asset=DIR_HANDLE,.anchor=i+1,.prefix=(unsigned)len+1};
                return 0;
            }
        }
    }
    return E_NOENT;
}

static uint32_t guest_lookup(PpuState *s,const CellFs *fs,uint64_t address,CellFsHandle *out){
    char path[PATH_CAP];
    const uint32_t err=guest_path(s,address,path);
    return err ? err : lookup(fs,path,out);
}

uint32_t cell_fs_view(PpuState *s,const CellFs *fs,uint64_t address,const CellAsset **result){
    if(!result)return E_FAULT;
    CellFsHandle h;
    const uint32_t err=guest_lookup(s,fs,address,&h);
    if(err)return err;
    if(h.asset==DIR_HANDLE)return E_ISDIR;
    *result=&fs->assets[h.asset-1];
    return 0;
}

static uint32_t open_handle(PpuState *s,CellFs *fs,uint64_t out,CellFsHandle handle){
    for(unsigned k=0;k<CELL_FS_FDS;k++)if(!fs->fd[k].asset){
        if(ppu_write(s,out,4,3+k))return E_FAULT;
        fs->fd[k]=handle;
        return 0;
    }
    return E_MFILE;
}

static uint32_t open_file(PpuState *s,CellFs *fs) {
    if(!s->r[3] || s->r[3]>UINT32_MAX || !s->r[5] || !ppu_writable(s,s->r[5],4))return E_FAULT;
    if(s->r[4])return E_ROFS;
    if(s->r[7] || s->r[8])return E_ARG;
    const CellAsset *a=NULL;
    const uint32_t err=cell_fs_view(s,fs,s->r[3],&a);
    if(err)return err;
    return open_handle(s,fs,s->r[5],(CellFsHandle){.asset=(unsigned)(a-fs->assets)+1});
}

static uint32_t open_directory(PpuState *s,CellFs *fs){
    CellFsHandle h;
    const uint64_t out=s->r[4];
    if(!out || !ppu_writable(s,out,4))return E_FAULT;
    const uint32_t err=guest_lookup(s,fs,s->r[3],&h);
    if(err)return err;
    return h.asset==DIR_HANDLE ? open_handle(s,fs,out,h) : E_NOTDIR;
}

static const char *dir_child(const char *name,const char *prefix,size_t length){
    return !strncmp(name,prefix,length) ? name+length : NULL;
}

static uint32_t read_directory(PpuState *s,CellFs *fs,size_t k){
    const uint64_t out=s->r[4], count=s->r[5];
    uint8_t entry[DIRENT_BYTES]={0};
    if(!out || out>UINT32_MAX || !count || !ppu_writable(s,count,8) ||
       (out<count+8 && count<out+sizeof entry))return E_FAULT;
    CellFsHandle *h=&fs->fd[k];
    const char *prefix=h->anchor ? fs->assets[h->anchor-1].name : root;
    unsigned at=(unsigned)h->offset;
    for(;at<fs->count;at++){
        const char *child=dir_child(fs->assets[at].name,prefix,h->prefix);
        if(!child)continue;
        const size_t len=strcspn(child,"/");
        const bool directory=child[len]=='/';
        /* Every immediate directory appears only once, even if several
           non-adjacent mounted files share that prefix. */
        if(directory){
            bool seen=false;
            for(unsigned i=0;i<at;i++){
                const char *prior=dir_child(fs->assets[i].name,prefix,h->prefix);
                if(prior && !strncmp(prior,child,len) && prior[len]=='/'){seen=true;break;}
            }
            if(seen)continue;
        }
        entry[0]=directory ? 1 : 2;
        entry[1]=(uint8_t)len;
        memcpy(entry+2,child,len);
        break;
    }
    /* Preflight the count first, then perform one checked entry store. */
    if(ppu_store_bytes(s,out,entry,sizeof entry)!=PPU_OK)return E_FAULT;
    (void)ppu_write(s,count,8,at<fs->count ? sizeof entry : 0);
    h->offset=at<fs->count ? at+1 : at;
    return 0;
}

static uint32_t seek_file(PpuState *s,CellFs *fs,size_t k) {
    const uint64_t delta=s->r[4], whence=s->r[5], out=s->r[6];
    const CellAsset *a=&fs->assets[fs->fd[k].asset-1];
    uint64_t base, offset;
    switch(whence) {
        case 0: base=0; break;
        case 1: base=fs->fd[k].offset; break;
        case 2: base=a->length; break;
        default: return E_ARG;
    }
    /* r4 holds the two's-complement guest s64. Avoid host signed overflow
       and any pointer arithmetic, including for seeks beyond EOF. */
    if(delta>INT64_MAX) {
        const uint64_t magnitude=0-delta;
        if(magnitude>base)return E_ARG;
        offset=base-magnitude;
    } else {
        if(delta>INT64_MAX-base)return E_ARG;
        offset=base+delta;
    }
    if(!out || ppu_write(s,out,8,offset)!=PPU_OK)return E_FAULT;
    fs->fd[k].offset=offset;
    return 0;
}

static void stat_field(uint8_t *out,size_t width,uint64_t value) {
    while(width){out[--width]=(uint8_t)value;value>>=8;}
}

static uint32_t stat_entry(PpuState *s,const CellAsset *a,uint64_t out) {
    /* sysFSStat is a 52-byte PPU record, not the host's struct stat.
       UID, GID and timestamps of immutable mounted assets are synthetic. */
    uint8_t stat[52]={0};
    stat_field(stat,4,a ? 0100444 : 040555); /* immutable file or virtual directory */
    stat_field(stat+36,8,a ? a->length : 0);
    stat_field(stat+44,8,4096); /* virtual preferred block size */
    if(!out || ppu_store_bytes(s,out,stat,sizeof stat)!=PPU_OK)return E_FAULT;
    return 0;
}

uint32_t cell_fs_call(PpuState *s,CellFs *fs) {
    if(s->r[11]==801)return open_file(s,fs);
    if(s->r[11]==805)return open_directory(s,fs);
    if(s->r[11]==808) {
        CellFsHandle h;
        const uint32_t err=guest_lookup(s,fs,s->r[3],&h);
        if(err)return err;
        return stat_entry(s,h.asset==DIR_HANDLE ? NULL : &fs->assets[h.asset-1],s->r[4]);
    }
    uint64_t fd=s->r[3],buf=s->r[4],want=s->r[5],count_out=s->r[6];
    const bool in_table=fs && fd>=3 && fd<3+CELL_FS_FDS;
    const unsigned asset=in_table ? fs->fd[fd-3].asset : 0;
    const bool good=asset && asset<=fs->count;
    if(s->r[11]==806 || s->r[11]==807) {
        if(asset!=DIR_HANDLE)return E_BADFD;
        if(s->r[11]==806)return read_directory(s,fs,(size_t)(fd-3));
        fs->fd[fd-3].asset=0;
        return 0;
    }
    if(s->r[11]==804) {
        if(!good)return E_BADFD;
        fs->fd[fd-3].asset=0;
        return 0;
    }
    if(s->r[11]==818)return good ? seek_file(s,fs,(size_t)(fd-3)) : E_BADFD;
    if(s->r[11]==809)return good || asset==DIR_HANDLE ?
        stat_entry(s,good ? &fs->assets[asset-1] : NULL,buf) : E_BADFD;
    if(s->r[11]!=802)return E_ARG;
    if(!count_out || !ppu_writable(s,count_out,8))return E_FAULT;
    if(!good || !buf || buf>UINT32_MAX) {
        (void)ppu_write(s,count_out,8,0);
        return good ? E_FAULT : E_BADFD;
    }
    size_t k=(size_t)(fd-3);
    const CellAsset *a=&fs->assets[asset-1];
    const uint64_t offset=fs->fd[k].offset;
    size_t left=offset<a->length ? a->length-(size_t)offset : 0;
    size_t n=left<65536 ? left : 65536; /* bounded single call; short read is allowed */
    if(want<n)n=(size_t)want;
    if(n && ((buf<count_out+8 && count_out<buf+n) ||
             ppu_store_bytes(s,buf,a->bytes+(size_t)offset,n)!=PPU_OK)) {
        (void)ppu_write(s,count_out,8,0);
        return E_FAULT;
    }
    (void)ppu_write(s,count_out,8,n);
    fs->fd[k].offset+=n;
    return 0;
}
