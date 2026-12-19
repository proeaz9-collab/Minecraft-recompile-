#include "GuestBridge.h"
#include "HomebrewMenu.h"
#include <assert.h>
#include <stdio.h>
static uint8_t frame[HB_WIDTH * HB_HEIGHT * 4];

static int capture(const char *path,int row,int activated,HBMenu *m) {
    uint64_t result=0;
    HBGuestEffects effects={0};
    const float y=row ? .68f : .43f;
    const uint32_t input=hb_guest_input(.50f,y,activated!=0);
    assert(hb_guest_tick(10000,input,&result,&effects)==PPU_OK);
    assert(effects.has_clear && effects.has_menu && effects.menu_row==row);
    assert(effects.menu_activated==(activated!=0) && result==42);
    assert(effects.wants_tone==(row==1 && activated));
    hb_menu_update(m,effects.menu_row,effects.menu_activated,result==42);
    assert(!hb_menu_frame(m,effects.argb,frame,sizeof frame-1));
    assert(hb_menu_frame(m,effects.argb,frame,sizeof frame));
    assert(frame[0]==(uint8_t)effects.argb);
    size_t selected_pixel=((55u+25u*(unsigned)row)*HB_WIDTH+14)*4;
    assert(frame[selected_pixel]==0xd4 && frame[selected_pixel+1]==0xfb);
    FILE *f=fopen(path,"wb");if(!f)return 1;
    if(fprintf(f,"P6\n%d %d\n255\n",HB_WIDTH,HB_HEIGHT)<0){fclose(f);return 1;}
    for(size_t off=0;off<sizeof frame;off+=4){
        uint8_t rgb[3]={frame[off+2],frame[off+1],frame[off]};
        if(fwrite(rgb,1,sizeof rgb,f)!=sizeof rgb){fclose(f);return 1;}
    }
    return fclose(f)!=0;
}
int main(int argc,char **argv) {
    if(argc!=4)return 2;
    HBMenu m={0};
    if(capture(argv[1],0,0,&m)||capture(argv[2],0,1,&m)||capture(argv[3],1,1,&m))return 1;
    assert(m.selected==1 && m.has_press && m.last_press==1 && m.passed);
    return 0;
}
