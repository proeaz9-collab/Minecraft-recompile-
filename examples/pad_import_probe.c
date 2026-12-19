#include "GuestBridge.h"
#include <assert.h>
#include <stdio.h>

static void check(uint8_t byte,uint32_t input,uint64_t expected){
    HBGuestMachine machine={0};
    assert(cell_fs_mount(&machine.files,"/app_home/byte",&byte,1));
    uint64_t actual=0;
    int rc=hb_machine_frame(&machine,1200,input,&actual,NULL);
    if(rc!=PPU_OK || actual!=expected) fprintf(stderr,"rc=%d actual=%llx expected=%llx\n",rc,(unsigned long long)actual,(unsigned long long)expected);
    assert(rc==PPU_OK && actual==expected);
    assert(!machine.guest.opened && machine.pad.max_ports==0);
    hb_machine_reset(&machine);
}
int main(void){
    check(0x12,0x01003456,UINT32_C(0x12405634));
    check(0x67,0x0000ff00,UINT32_C(0x670000ff));
    puts("Two module records in reversed order: file byte, cross and guest stick axes verified.");
}
