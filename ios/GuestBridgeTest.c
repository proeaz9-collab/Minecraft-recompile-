#include "GuestBridge.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>

int main(void) {
    uint64_t result=0;
    HBGuestEffects effects={0};
    uint32_t pressed=hb_guest_input(1,0,true);
    assert(pressed==0x010000ffu);
    assert(hb_guest_input(NAN,INFINITY,false)==0);
    assert(hb_guest_input(-2,3,false)==0x0000ff00u);
#ifdef EXPECT_GUEST_FAULT
    effects=(HBGuestEffects){.argb=1,.has_clear=true,.wants_tone=false};
    assert(hb_guest_tick(100,pressed,&result,&effects)==PPU_SYSCALL);
    assert(result==0 && effects.argb==1 && effects.has_clear && !effects.wants_tone);
#else
    assert(hb_guest_tick(100,pressed,&result,&effects)==PPU_OK);
    assert(result==42 && effects.argb==0xff2000ffu && effects.has_clear && effects.wants_tone);
    assert(hb_guest_tick(100,hb_guest_input(0,1,false),&result,&effects)==PPU_OK);
    assert(result==42 && effects.argb==0xff20ff00u && effects.has_clear && !effects.wants_tone);
    assert(hb_guest_tick(1,pressed,&result,&effects)==PPU_BUDGET);
    assert(result==42 && effects.argb==0xff20ff00u && !effects.wants_tone);
#endif
    return 0;
}
