#include "GuestBridge.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(int argc,char **argv){
    assert(argc==2);
    const int disabled=!strcmp(argv[1],"disabled");
    const int success=!strcmp(argv[1],"normal") || !strcmp(argv[1],"duplicate");
    HBGuestMachine first={0},second={0};
    assert(!first.guest.opened && !second.guest.opened);
    for(unsigned repeat=0;repeat<4;repeat++){
        HBGuestMachine *m=(repeat&1)?&first:&second;
        uint64_t result=0;HBGuestEffects effects={0};
        int code=hb_machine_frame(m,12000,0,&result,&effects);
        if(disabled){
            assert(code==PPU_SYSCALL && result==0 && !m->guest.opened);
            assert(!effects.has_clear && !effects.has_scene && !effects.scanout.valid);
            continue;
        }
        if(code || result!=42)fprintf(stderr,"%s: bridge result %d, guest result %llu\n",
                                      argv[1],code,(unsigned long long)result);
        assert(code==PPU_OK && result==42 && !m->guest.opened);
        assert(!effects.has_scene && !effects.scanout.valid && !effects.wants_tone);
        if(success)assert(effects.has_clear && effects.argb==0xff20304c);
        else assert(!effects.has_clear);
    }
    hb_machine_reset(&first);hb_machine_reset(&second);
    if(disabled){puts("Original SPU bridge fixture is refused by default host builds.");return 0;}
    printf("PPU-to-SPU-to-PPU %s: 4 runs, exact lanes and expected frame effect.\n",argv[1]);
}
