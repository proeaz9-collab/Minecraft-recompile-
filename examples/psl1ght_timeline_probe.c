#include "ppu_lv2.h"
#include "rofs.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static void write_be(uint8_t *out,uint64_t bits,unsigned count) {
    for(unsigned i=count;i;i--){out[i-1]=(uint8_t)bits;bits>>=8;}
}
static void write_double(uint8_t *out,double value) {
    uint64_t bits;
    _Static_assert(sizeof bits==sizeof value,"IEEE host double");
    memcpy(&bits,&value,sizeof bits);
    write_be(out,bits,8);
}
static void fixture(uint8_t *bytes,double begin,double when,unsigned count) {
    const uint32_t cues[]={0x14633,0x28070,0x526ba,0x18a0e,0x490ef,0xc32f};
    write_double(bytes,begin);write_double(bytes+8,when);
    write_be(bytes+16,1024,4);write_be(bytes+20,count,4);
    for(unsigned i=0;i<6;i++)write_be(bytes+24+4*i,cues[i],4);
}
static void run(const uint8_t *bytes,size_t size,uint64_t want){
    CellFs files={0};uint64_t actual=99;
    if(bytes)assert(cell_fs_mount(&files,"/app_home/timeline.bin",bytes,size));
    int rc=ppu_guest_run(3000,&actual,ppu_lv2_dispatch,&files);
    if(rc || actual!=want)fprintf(stderr,"timeline rc=%d result=%llu want=%llu\n",
                                   rc,(unsigned long long)actual,(unsigned long long)want);
    assert(rc==PPU_OK && actual==want);
    for(unsigned i=0;i<CELL_FS_FDS;i++)assert(!files.fd[i].asset);
}
int main(void) {
    uint8_t bytes[48];
    fixture(bytes,0x1p21-0x1.4p-10,0x1p21+0x1p-11,6);
    run(bytes,sizeof bytes,0x526ba);
    run(bytes,20,3);
    run(bytes,24+2*4+2,6);
    fixture(bytes,0x1p22-0x1.4p-10,0x1p22+0x1.8p-10,6);
    run(bytes,sizeof bytes,0x490ef);
    fixture(bytes,0x1p22-0x1.4p-10,0x1p22+0x1.8p-10,3);
    run(bytes,sizeof bytes,4);
    fixture(bytes,-0x1p22-0x1.8p-11,-0x1p22+0x1.4p-9,6);
    run(bytes,sizeof bytes,0x526ba);
    run(NULL,0,2);
    puts("Timeline sys_fs: selected three exact cues across signed 64-bit epochs; bad assets released their handles.");
    return 0;
}
