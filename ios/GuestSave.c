/* Darwin hides O_NOFOLLOW in its strict POSIX namespace. Request the
 * SDK extension before any system header; Linux keeps POSIX.1-2008. */
#define _POSIX_C_SOURCE 200809L
#if defined(__APPLE__) && !defined(_DARWIN_C_SOURCE)
#define _DARWIN_C_SOURCE 1
#endif
#include "GuestSave.h"
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>

_Static_assert(O_NOFOLLOW != 0 && AT_SYMLINK_NOFOLLOW != 0,
               "Save storage requires real no-follow flags");

struct HBSaveDirectory { CellSaveSlot slot; CellFs *owner; int fd; };
static const char final_name[]="state.bin";

static bool regular(int fd,struct stat *st){
    return fstat(fd,st)==0 && S_ISREG(st->st_mode) && st->st_nlink==1 &&
           st->st_size>=0 && st->st_size<=CELL_SAVE_CAP;
}
static bool unchanged_target(int dir){
    struct stat st;
    if(fstatat(dir,final_name,&st,AT_SYMLINK_NOFOLLOW)<0)return errno==ENOENT;
    return S_ISREG(st.st_mode) && st.st_nlink==1 && st.st_size>=0 && st.st_size<=CELL_SAVE_CAP;
}
static int flush_slot(void *context,const uint8_t *bytes,size_t length){
    HBSaveDirectory *save=context;
    const int dir=save->fd;
    char name[64];
    int fd=-1;
    if(length>CELL_SAVE_CAP || !unchanged_target(dir))return 0;
    for(unsigned i=0;i<16;i++){
        int n=snprintf(name,sizeof name,".stage-%ld-%u",(long)getpid(),i);
        if(n<0 || (size_t)n>=sizeof name)return 0;
        fd=openat(dir,name,O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW|O_CLOEXEC,0600);
        if(fd>=0)break;
        if(errno!=EEXIST)return 0;
    }
    if(fd<0)return 0;
    bool ok=true;
    for(size_t at=0;at<length;){
        const ssize_t n=write(fd,bytes+at,length-at);
        if(n<0 && errno==EINTR)continue;
        if(n<=0){ok=false;break;}
        at+=(size_t)n;
    }
    if(ok && fsync(fd)!=0)ok=false;
    if(close(fd)!=0)ok=false;
    if(!ok || !unchanged_target(dir) || renameat(dir,name,dir,final_name)!=0){
        (void)unlinkat(dir,name,0);
        return 0;
    }
    /* The rename is the commit point. Directory sync can be unsupported on
       Apple filesystems; do not claim power-loss guarantees or report rollback
       after the new bytes are already visible. */
    (void)fsync(dir);
    return 1;
}

HBSaveDirectory *hb_save_open(CellFs *fs,const char *directory){
    if(!fs || fs->save || !directory)return NULL;
    HBSaveDirectory *save=calloc(1,sizeof *save);
    if(!save)return NULL;
    save->fd=open(directory,O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);
    if(save->fd<0)goto fail;
    const int file=openat(save->fd,final_name,O_RDONLY|O_NONBLOCK|O_NOFOLLOW|O_CLOEXEC);
    if(file>=0){
        struct stat st;
        bool ok=regular(file,&st);
        const size_t length=ok ? (size_t)st.st_size : 0;
        for(size_t at=0;ok && at<length;){
            const ssize_t n=read(file,save->slot.stable+at,length-at);
            if(n<0 && errno==EINTR)continue;
            if(n<=0){ok=false;break;}
            at+=(size_t)n;
        }
        if(ok){
            uint8_t extra;
            ssize_t n;
            do{n=read(file,&extra,1);}while(n<0 && errno==EINTR);
            ok=n==0;
        }
        if(close(file)!=0)ok=false;
        if(!ok)goto fail;
        save->slot.length=length;
        save->slot.exists=true;
    }else if(errno!=ENOENT)goto fail;
    save->slot.context=save;
    save->slot.flush=flush_slot;
    save->owner=fs;
    fs->save=&save->slot;
    return save;
fail:
    if(save->fd>=0)(void)close(save->fd);
    free(save);
    return NULL;
}
void hb_save_close(HBSaveDirectory *save){
    if(!save)return;
    cell_fs_close_all(save->owner);
    save->owner->save=NULL;
    (void)close(save->fd);
    free(save);
}
