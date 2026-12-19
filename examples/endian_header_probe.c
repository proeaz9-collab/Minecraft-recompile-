#include "ppu_lv2.h"
#include "rofs.h"
#include <assert.h>
#include <stdio.h>

static void check(const uint8_t *bytes,size_t n,uint64_t want){
    CellFs fs={0};uint64_t actual=0;
    if(bytes)assert(cell_fs_mount(&fs,"/app_home/header.bin",bytes,n));
    assert(ppu_guest_run(6000,&actual,ppu_lv2_dispatch,&fs)==PPU_OK);
    assert(actual==want);
}

int main(void){
    static const uint8_t header[]={0x48,0x42,0x57,0x31,3,0,2,0,0x78,0x56,0x34,0x12};
    static const uint8_t wrong[]={0x48,0x42,0x57,0x31,0,3,2,0,0x78,0x56,0x34,0x12};
    check(header,sizeof header,42);
    check(wrong,sizeof wrong,11);
    check(header,sizeof header-1,14);
    check(NULL,0,13);
    check(header,sizeof header,42);
    assert(header[4]==3 && header[8]==0x78);
    puts("PSL1GHT binary header: valid, wrong byte order, short read and missing file verified. Read-only source unchanged.");
}
