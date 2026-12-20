#include "GuestBridge.h"
#include <assert.h>
#include <inttypes.h>
#include <math.h>
#include <stdio.h>

int main(void){
    HBGuestMachine m={0};HBGuestEffects effects={0};uint64_t value=0;
    const HbPadSample idle=hb_guest_gamepad(0,0,0,0,0,0);
    const HbPadSample down=hb_guest_gamepad(0x10,0x40,-.5f,.5f,.75f,-.75f);
    const HbPadSample up=hb_guest_gamepad(0,0,-.5f,.5f,.75f,-.75f);
    const HbPadSample held=hb_guest_gamepad(0x20,0x40,1,-1,-1,1);
    const HbPadSample repaired=hb_guest_gamepad(0,0,NAN,INFINITY,-INFINITY,NAN);
    const HbPadSample *samples[]={NULL,&idle,&down,&down,&up,&held,NULL,NULL,&repaired};
    /* Independently specified guest flags, len, buttons and four axis bytes. */
    const uint64_t expected[]={
        UINT64_C(0x0000000080808080), /* Initially absent. */
        UINT64_C(0x0308000080808080), /* Connected + assignment edge. */
        UINT64_C(0x01081040dfdf4040), /* D-pad up and Cross. */
        UINT64_C(0x01001040dfdf4040), /* Held: no fresh report, same state. */
        UINT64_C(0x01080000dfdf4040), /* Released without moving either stick. */
        UINT64_C(0x010820400000ffff), /* Press Cross again; both axes hit end stops. */
        UINT64_C(0x0200000080808080), /* Unplug while held: clear guest state. */
        UINT64_C(0x0000000080808080), /* Assignment edge consumed once. */
        UINT64_C(0x0308000080808080), /* Reconnect: full neutral report again. */
    };
    for(unsigned repeat=0;repeat<2;repeat++){
        /* The private pointer stays held at a very different value throughout.
         * It cannot substitute for the public port, even when disconnected. */
        const uint32_t legacy=hb_guest_input(1,0,true);
        for(unsigned i=0;i<sizeof samples/sizeof *samples;i++){
            const int rc=hb_machine_frame_with_pad(&m,20000,legacy,samples[i],&value,&effects);
            if(rc || value!=expected[i])fprintf(stderr,"step %u: rc=%d, result=%016" PRIx64
                      ", wanted=%016" PRIx64 "\n",i,rc,value,expected[i]);
            assert(rc==PPU_OK && value==expected[i] && m.guest.opened);
            assert(m.pad.connected==(samples[i]!=NULL) && !m.pad.assignment_changed);
            assert(!effects.has_menu && !effects.scanout.valid && !effects.pcm.contributions);
            if(!repeat)printf("%016" PRIx64 "\n",value);
        }
        assert(hb_machine_frame_with_pad(&m,20000,legacy,&idle,&value,&effects)==PPU_OK);
        assert(value==42 && !m.guest.opened && !m.pad.max_ports);
    }
    hb_machine_reset(&m);
}
