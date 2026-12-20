#include "rofs.h"
#include <stdbool.h>
#include <string.h>

#define E_ARG   UINT32_C(0x80010002)
#define E_BUSY  UINT32_C(0x8001000a)
#define E_EXIST UINT32_C(0x80010014)
#define E_FBIG  UINT32_C(0x80010020)
#define E_NOENT UINT32_C(0x80010006)
#define E_FAULT UINT32_C(0x8001000d)
#define E_ROFS  UINT32_C(0x80010026)
#define E_BADFD UINT32_C(0x8001002a)
#define E_MFILE UINT32_C(0x8001002c)
#define E_NOTDIR UINT32_C(0x8001002e)
#define E_ISDIR  UINT32_C(0x80010012)
#define E_LONG  UINT32_C(0x80010034)
#define PATH_CAP 128
enum { DIR_HANDLE=CELL_FS_ASSETS+1, SAVE_HANDLE, DIRENT_BYTES=258 };
enum { FS_ACCMODE=3, FS_CREAT=0100, FS_EXCL=0200, FS_TRUNC=01000 };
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
    if(fs){
        memset(fs->fd,0,sizeof fs->fd);
        if(fs->save)fs->save->pending=false;
    }
}
bool cell_fs_finish_step(CellFs *fs,bool success){
    CellSaveSlot *slot=fs ? fs->save : NULL;
    if(!slot || !slot->pending)return true;
    if(!success){slot->pending=false;return true;}
    for(unsigned i=0;i<CELL_FS_FDS;i++)
        if(fs->fd[i].asset==SAVE_HANDLE && fs->fd[i].access)return true;
    slot->pending=false;
    if(!slot->flush || !slot->flush(slot->context,slot->staged,slot->pending_length))return false;
    memcpy(slot->stable,slot->staged,slot->pending_length);
    slot->length=slot->pending_length;
    slot->exists=true;
    return true;
}
static size_t save_length(const CellSaveSlot *slot){
    return slot->pending ? slot->pending_length : slot->length;
}
static void begin_save(CellSaveSlot *slot){
    if(slot->pending)return;
    memcpy(slot->staged,slot->stable,slot->length);
    slot->pending_length=slot->length;
    slot->pending=true;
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

static uint32_t open_save(PpuState *s,CellFs *fs){
    CellSaveSlot *slot=fs->save;
    const uint64_t flags=s->r[4];
    const unsigned mode=(unsigned)flags&FS_ACCMODE;
    const bool exists=slot->exists || slot->pending;
    if(s->r[7] || s->r[8] || (flags&~(uint64_t)(FS_ACCMODE|FS_CREAT|FS_EXCL|FS_TRUNC)) ||
       mode==FS_ACCMODE || (!mode && flags) || ((flags&FS_EXCL) && !(flags&FS_CREAT)))return E_ARG;
    if(exists && (flags&FS_EXCL))return E_EXIST;
    if(!exists && !(flags&FS_CREAT))return E_NOENT;
    for(unsigned i=0;i<CELL_FS_FDS;i++)
        if(fs->fd[i].asset==SAVE_HANDLE)return E_BUSY;
    const uint32_t err=open_handle(s,fs,s->r[5],(CellFsHandle){.asset=SAVE_HANDLE,.access=mode});
    if(!err && (!exists || (flags&FS_TRUNC))){
        begin_save(slot);
        slot->pending_length=0;
    }
    return err;
}
static uint32_t open_file(PpuState *s,CellFs *fs) {
    if(!s->r[3] || s->r[3]>UINT32_MAX || !s->r[5] || !ppu_writable(s,s->r[5],4))return E_FAULT;
    if(fs && fs->save){
        char path[PATH_CAP];
        const uint32_t path_err=guest_path(s,s->r[3],path);
        if(path_err)return path_err;
        if(!strcmp(path,CELL_SAVE_PATH))return open_save(s,fs);
    }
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
    const unsigned asset=fs->fd[k].asset;
    uint64_t base, offset;
    switch(whence) {
        case 0: base=0; break;
        case 1: base=fs->fd[k].offset; break;
        case 2: base=asset==SAVE_HANDLE ? save_length(fs->save) : fs->assets[asset-1].length; break;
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

static uint32_t stat_entry(PpuState *s,uint32_t mode,size_t length,uint64_t out) {
    /* sysFSStat is a 52-byte PPU record, not the host's struct stat.
       UID, GID and timestamps of mounted files are synthetic. */
    uint8_t stat[52]={0};
    stat_field(stat,4,mode);
    stat_field(stat+36,8,length);
    stat_field(stat+44,8,4096); /* virtual preferred block size */
    if(!out || ppu_store_bytes(s,out,stat,sizeof stat)!=PPU_OK)return E_FAULT;
    return 0;
}

static uint32_t write_save(PpuState *s,CellFs *fs,CellFsHandle *h){
    const uint64_t buf=s->r[4],want=s->r[5],count=s->r[6],off=h->offset;
    if(!count || !ppu_writable(s,count,8))return E_FAULT;
    uint32_t error=0;
    if(!h->access)error=E_BADFD;
    else if(want && (off>CELL_SAVE_CAP || want>CELL_SAVE_CAP-off))error=E_FBIG;
    else if(want && (!buf || buf>UINT32_MAX || (buf<count+8 && count<buf+want)))error=E_FAULT;
    else if(want){
        CellSaveSlot *slot=fs->save;
        const bool was_pending=slot->pending;
        begin_save(slot);
        if(ppu_load_bytes(s,buf,slot->staged+(size_t)off,(size_t)want)!=PPU_OK){
            slot->pending=was_pending;
            error=E_FAULT;
        }else{
            if(off>slot->pending_length)
                memset(slot->staged+slot->pending_length,0,(size_t)off-slot->pending_length);
            h->offset+=want;
            if(h->offset>slot->pending_length)slot->pending_length=(size_t)h->offset;
        }
    }
    (void)ppu_write(s,count,8,error ? 0 : want);
    return error;
}
uint32_t cell_fs_call(PpuState *s,CellFs *fs) {
    if(s->r[11]==801)return open_file(s,fs);
    if(s->r[11]==805)return open_directory(s,fs);
    if(s->r[11]==808) {
        char path[PATH_CAP];
        const uint32_t path_err=guest_path(s,s->r[3],path);
        if(path_err)return path_err;
        if(fs && fs->save && !strcmp(path,CELL_SAVE_PATH)){
            if(!fs->save->exists && !fs->save->pending)return E_NOENT;
            return stat_entry(s,0100600,save_length(fs->save),s->r[4]);
        }
        CellFsHandle h;
        const uint32_t err=lookup(fs,path,&h);
        if(err)return err;
        return h.asset==DIR_HANDLE ? stat_entry(s,040555,0,s->r[4])
            : stat_entry(s,0100444,fs->assets[h.asset-1].length,s->r[4]);
    }
    uint64_t fd=s->r[3],buf=s->r[4],want=s->r[5],count_out=s->r[6];
    const bool in_table=fs && fd>=3 && fd<3+CELL_FS_FDS;
    const unsigned asset=in_table ? fs->fd[fd-3].asset : 0;
    const bool good=asset && asset<=fs->count;
    const bool save=asset==SAVE_HANDLE && fs->save;
    if(s->r[11]==803){
        if(save)return write_save(s,fs,&fs->fd[fd-3]);
        if(!count_out || !ppu_writable(s,count_out,8))return E_FAULT;
        (void)ppu_write(s,count_out,8,0);
        return good ? E_ROFS : E_BADFD;
    }
    if(s->r[11]==806 || s->r[11]==807) {
        if(asset!=DIR_HANDLE)return E_BADFD;
        if(s->r[11]==806)return read_directory(s,fs,(size_t)(fd-3));
        fs->fd[fd-3].asset=0;
        return 0;
    }
    if(s->r[11]==804) {
        if(!good && !save)return E_BADFD;
        fs->fd[fd-3]=(CellFsHandle){0};
        return 0;
    }
    if(s->r[11]==818)return (good || save) ? seek_file(s,fs,(size_t)(fd-3)) : E_BADFD;
    if(s->r[11]==809){
        if(good)return stat_entry(s,0100444,fs->assets[asset-1].length,buf);
        if(save)return stat_entry(s,0100600,save_length(fs->save),buf);
        return asset==DIR_HANDLE ? stat_entry(s,040555,0,buf) : E_BADFD;
    }
    if(s->r[11]!=802)return E_ARG;
    if(!count_out || !ppu_writable(s,count_out,8))return E_FAULT;
    if((!good && !save) || (save && fs->fd[fd-3].access==1)){
        (void)ppu_write(s,count_out,8,0);
        return E_BADFD;
    }
    if(!buf || buf>UINT32_MAX){
        (void)ppu_write(s,count_out,8,0);
        return E_FAULT;
    }
    size_t k=(size_t)(fd-3);
    const CellSaveSlot *slot=fs->save;
    const uint8_t *bytes=save ? (slot->pending ? slot->staged : slot->stable) : fs->assets[asset-1].bytes;
    const size_t length=save ? save_length(slot) : fs->assets[asset-1].length;
    const uint64_t offset=fs->fd[k].offset;
    size_t left=offset<length ? length-(size_t)offset : 0;
    size_t n=left<65536 ? left : 65536; /* bounded single call; short read is allowed */
    if(want<n)n=(size_t)want;
    if(n && ((buf<count_out+8 && count_out<buf+n) ||
             ppu_store_bytes(s,buf,bytes+(size_t)offset,n)!=PPU_OK)) {
        (void)ppu_write(s,count_out,8,0);
        return E_FAULT;
    }
    (void)ppu_write(s,count_out,8,n);
    fs->fd[k].offset+=n;
    return 0;
}
