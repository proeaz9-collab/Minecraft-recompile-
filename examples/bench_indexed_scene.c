#define _POSIX_C_SOURCE 200809L
#include "GuestBridge.h"
#include <assert.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static HBGuestMachine machine;
static HBGuestEffects effects;
static FILE *frame_dump;
static const unsigned warmup=256, verified=128;

static uint64_t time_ns(void){
    struct timespec t;
    assert(!clock_gettime(CLOCK_MONOTONIC,&t));
    return (uint64_t)t.tv_sec*1000000000u+(uint64_t)t.tv_nsec;
}
static void tick(unsigned frame){
    uint64_t result;
    assert(hb_machine_frame(&machine,10000,hb_guest_input(frame&1?.95f:.05f,.5f,false),
                            &result,&effects)==PPU_OK);
    assert(result==frame+1 && effects.has_scene && effects.has_clear && effects.scene.count==207);
}
static uint64_t digest_word(uint64_t hash,uint32_t word){
    for(unsigned i=0;i<4;i++,word>>=8){
        const int b=word&255;
        if(frame_dump)assert(fputc(b,frame_dump)!=EOF);
        hash^=(unsigned)b;hash*=UINT64_C(1099511628211);
    }
    return hash;
}
static uint64_t digest(uint64_t hash){
    hash=digest_word(hash,effects.argb);
    hash=digest_word(hash,effects.scene.depth_test|(effects.scene.depth_write<<1));
    for(unsigned i=0;i<effects.scene.count;i++){
        const HBSceneVertex *v=&effects.scene.v[i];
        uint32_t x,y,z;
        memcpy(&x,&v->x,sizeof x); memcpy(&y,&v->y,sizeof y); memcpy(&z,&v->z,sizeof z);
        hash=digest_word(hash,x); hash=digest_word(hash,y); hash=digest_word(hash,z);
        hash=digest_word(hash,v->argb);
    }
    return hash;
}
int main(int argc,char **argv){
    if(argc!=2 && argc!=3){fprintf(stderr,"usage: %s mesh [frames]\n",argv[0]);return 2;}
    unsigned long n=20000;
    if(argc==3){char *end;n=strtoul(argv[2],&end,10);if(end==argv[2] || *end || !n || n>1000000)return 2;}
    FILE *mesh=fopen(argv[1],"rb"); assert(mesh);
    uint8_t asset[8192];size_t size=fread(asset,1,sizeof asset,mesh);
    assert(size>64 && feof(mesh) && !fclose(mesh));
    assert(cell_fs_mount(&machine.files,"/app_home/cell-valley.mesh",asset,size));
    unsigned frame=0;
    for(;frame<warmup;frame++)tick(frame);
    const uint64_t first=time_ns();
    const unsigned stop=frame+(unsigned)n;
    for(;frame<stop;frame++)tick(frame);
    const uint64_t elapsed=time_ns()-first;
    const char *path=getenv("HB_BENCH_DUMP");
    if(path){frame_dump=fopen(path,"wb");assert(frame_dump);}
    uint64_t hash=UINT64_C(14695981039346656037);
    for(unsigned i=0;i<verified;i++,frame++){tick(frame);hash=digest(hash);}
    if(frame_dump)assert(!fclose(frame_dump));
    assert(machine.queue.drains==frame && machine.queue.wraps>0 &&
           machine.queue.array_frames==frame && machine.queue.indexed_frames==frame &&
           machine.queue.indices_fetched==(uint64_t)frame*207 && machine.queue.vertices_fetched==(uint64_t)frame*207);
    printf("frames=%lu ns_per_frame=%.1f digest=%016" PRIx64 " all_frames=%u indices=%" PRIu64 "\n",
           n,(double)elapsed/n,hash,frame,machine.queue.indices_fetched);
    hb_machine_reset(&machine);
}
