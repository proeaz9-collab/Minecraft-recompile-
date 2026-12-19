#include "GuestBridge.h"
#include <assert.h>
#include <stdio.h>
static void run(unsigned char red,unsigned char green,unsigned char blue){
    HBGuestMachine m={0};HBGuestEffects effects={0};uint64_t result=0;
    unsigned char color[]={red,green,blue,255};
    assert(cell_fs_mount(&m.files,"/app_home/color",color,4));
    int rc=hb_machine_frame(&m,5000,0,&result,&effects);
    if(rc||result!=42)fprintf(stderr,"GCM guest rc=%d result=%llu\n",rc,(unsigned long long)result);
    assert(rc==PPU_OK && result==42 && effects.has_scene && effects.has_clear && effects.scene.count==3);
    uint32_t argb=UINT32_C(0xff000000)|(uint32_t)red<<16|(uint32_t)green<<8|blue;
    assert(effects.argb==0xff1c3352 && effects.scene.v[1].x==96.f && effects.scene.v[2].y==64.f);
    for(unsigned i=0;i<3;i++)assert(effects.scene.v[i].argb==argb);
    hb_machine_reset(&m);
}
int main(void){run(19,90,221);run(250,66,14);puts("Upstream cellGcmSys + sys_fs: guest init/context, addr->offset, PUT and observed GET, changed asset -> changed decoded vertex colors.");}
