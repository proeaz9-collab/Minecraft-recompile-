#include "rofs.h"
#include <string.h>

#define E_ARG   UINT32_C(0x80010002)
#define E_NOENT UINT32_C(0x80010006)
#define E_FAULT UINT32_C(0x8001000d)
#define E_ROFS  UINT32_C(0x80010026)
#define E_BADFD UINT32_C(0x8001002a)
#define E_MFILE UINT32_C(0x8001002c)
#define E_LONG  UINT32_C(0x80010034)
#define PATH_CAP 128

static int asset_name(const char *name) {
    if(!name || strncmp(name,"/app_home/",10)) return 0;
    const char *part=name+10;
    if(!*part || !strcmp(part,".") || !strcmp(part,"..")) return 0;
    for(size_t i=0;part[i];i++) {
        unsigned char c=(unsigned char)part[i];
        if(i>=PATH_CAP-11 || !((c>='A'&&c<='Z')||(c>='a'&&c<='z')||
            (c>='0'&&c<='9')||c=='_'||c=='-'||c=='.')) return 0;
    }
    return 1;
}
int cell_fs_mount(CellFs *fs,const char *name,const void *bytes,size_t length) {
    if(!fs || !asset_name(name) || length>CELL_FS_FILE_MAX || (!bytes && length) ||
       fs->count>=CELL_FS_ASSETS) return 0;
    for(unsigned i=0;i<fs->count;i++) if(!strcmp(name,fs->assets[i].name))return 0;
    fs->assets[fs->count++]=(CellAsset){name,bytes,length};
    return 1;
}
void cell_fs_close_all(CellFs *fs) {
    if(fs) memset(fs->fd,0,sizeof fs->fd);
}

uint32_t cell_fs_view(PpuState *s,const CellFs *fs,uint64_t address,const CellAsset **result){
    char path[PATH_CAP];
    if(!address || address>UINT32_MAX || !result)return E_FAULT;
    for(size_t i=0;;i++){
        uint64_t ch;
        if(i==sizeof path)return E_LONG;
        if(ppu_read(s,address+i,1,&ch))return E_FAULT;
        path[i]=(char)ch;
        if(!ch)break;
    }
    /* Exact mounted names: the guest pathname is never sent to host I/O. */
    for(unsigned i=0;fs && i<fs->count;i++)if(!strcmp(path,fs->assets[i].name)){
        *result=&fs->assets[i];return 0;
    }
    return E_NOENT;
}

static uint32_t open_file(PpuState *s,CellFs *fs) {
    if(!s->r[3] || s->r[3]>UINT32_MAX || !s->r[5] || !ppu_writable(s,s->r[5],4))return E_FAULT;
    if(s->r[4])return E_ROFS;
    if(s->r[7] || s->r[8])return E_ARG;
    const CellAsset *a=NULL;
    const uint32_t err=cell_fs_view(s,fs,s->r[3],&a);
    if(err)return err;
    for(unsigned k=0;k<CELL_FS_FDS;k++)if(!fs->fd[k].asset){
        if(ppu_write(s,s->r[5],4,3+k))return E_FAULT;
        fs->fd[k].asset=(unsigned)(a-fs->assets)+1;fs->fd[k].offset=0;
        return 0;
    }
    return E_MFILE;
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

static uint32_t stat_file(PpuState *s,const CellAsset *a,uint64_t out) {
    /* sysFSStat is a 52-byte PPU record, not the host's struct stat.
       UID, GID and timestamps of immutable mounted assets are synthetic. */
    uint8_t stat[52]={0};
    stat_field(stat,4,0100444); /* regular file, readable, not writable */
    stat_field(stat+36,8,a->length);
    stat_field(stat+44,8,4096); /* virtual preferred block size */
    if(!out || ppu_store_bytes(s,out,stat,sizeof stat)!=PPU_OK)return E_FAULT;
    return 0;
}

uint32_t cell_fs_call(PpuState *s,CellFs *fs) {
    if(s->r[11]==801)return open_file(s,fs);
    if(s->r[11]==808) {
        const CellAsset *a=NULL;
        const uint32_t err=cell_fs_view(s,fs,s->r[3],&a);
        return err ? err : stat_file(s,a,s->r[4]);
    }
    if(s->r[11]!=802 && s->r[11]!=804 && s->r[11]!=809 && s->r[11]!=818)return E_ARG;
    uint64_t fd=s->r[3],buf=s->r[4],want=s->r[5],count_out=s->r[6];
    int good=fs && fd>=3 && fd<3+CELL_FS_FDS && fs->fd[fd-3].asset;
    if(s->r[11]==804) {
        if(!good)return E_BADFD;
        fs->fd[fd-3].asset=0;
        return 0;
    }
    if(s->r[11]==818)return good ? seek_file(s,fs,(size_t)(fd-3)) : E_BADFD;
    if(s->r[11]==809)return good ? stat_file(s,&fs->assets[fs->fd[fd-3].asset-1],buf) : E_BADFD;
    if(!count_out || !ppu_writable(s,count_out,8))return E_FAULT;
    if(!good || !buf || buf>UINT32_MAX) {
        (void)ppu_write(s,count_out,8,0);
        return good ? E_FAULT : E_BADFD;
    }
    size_t k=(size_t)(fd-3);
    const CellAsset *a=&fs->assets[fs->fd[k].asset-1];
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
