#include "ppu_lv2.h"
#include "rofs.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static void run(const uint8_t *data,size_t size,uint64_t want) {
    CellFs files={0};uint64_t actual=0;
    if(data)assert(cell_fs_mount(&files,"/app_home/rgba-strips.bin",data,size));
    int rc=ppu_guest_run(20000,&actual,ppu_lv2_dispatch,&files);
    if(rc || actual!=want)fprintf(stderr,"VMX strip rc=%d result=%llu want=%llu\n",
        rc,(unsigned long long)actual,(unsigned long long)want);
    assert(rc==PPU_OK && actual==want);
    for(unsigned i=0;i<CELL_FS_FDS;i++)assert(!files.fd[i].asset);
}
int main(void) {
    unsigned char bytes[64]={
        250,12,220,71,5,255,33,119,90,24,166,240,245,95,7,192,
        75,18,61,44,98,120,64,71,114,42,39,66,77,83,55,91,
        38,72,80,33,2,45,200,13,90,65,95,21,27,200,97,127,
        20,8,11,4,22,17,3,15,25,16,33,55,28,45,3,39
    };
    run(bytes,sizeof bytes,0x14b2c);
    bytes[16]=93;bytes[19]=143; /* only one red and one alpha value change */
    run(bytes,sizeof bytes,0x15d8f);
    run(bytes,sizeof bytes-1,6);
    run(NULL,0,5);
    puts("Original PSL1GHT VMX resource: correct RGB/alpha, sticky saturation, safe unaligned vector addresses and malformed-input cleanup.");
    return 0;
}
