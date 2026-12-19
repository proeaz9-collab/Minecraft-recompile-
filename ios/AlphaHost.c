#include "AlphaHost.h"
#include "HostSurface.h"

bool hb_alpha_step(HBGuestMachine *m,unsigned step,uint64_t *result,HBScanout *scanout){
    if(!m || !result || !scanout || !step || step>HB_ALPHA_FRAMES+1 ||
       (m->guest.opened!=0)!=(step>1) || m->queue.flips!=step-1)return false;
    HBGuestEffects effects={0};
    const int rc=hb_machine_frame(m,10000,0,result,&effects);
    *scanout=effects.scanout;
    if(rc!=PPU_OK || effects.has_scene || effects.has_clear || effects.has_menu || effects.wants_tone)return false;
    if(step>HB_ALPHA_FRAMES)
        return *result==42 && !scanout->valid && !m->guest.opened && !m->queue.flips;
    return *result==0 && scanout->valid && scanout->id==4 && m->guest.opened && m->queue.gcm &&
        m->queue.flips==step && m->queue.drains==step && m->queue.texture_draws==step &&
        m->queue.texture_samples==32u*step &&
        m->queue.surface_fragments+m->queue.alpha_rejected==m->queue.texture_samples;
}

bool hb_alpha_argb(const HBScanout *scanout,uint8_t *out,size_t bytes){
    if(!scanout || !scanout->valid || !out || bytes<HB_ALPHA_ARGB_BYTES)return false;
    for(unsigned i=0;i<HB_SCAN_W*HB_SCAN_H;i++){
        const uint32_t px=scanout->argb[i];
        for(unsigned k=0;k<4;k++)out[4*i+k]=(uint8_t)(px>>(24-8*k));
    }
    return true;
}

bool hb_alpha_preview(const HBScanout *scanout,uint8_t *out,size_t bytes){
    if(!scanout || !scanout->valid)return false;
    uint32_t preview[HB_SCAN_W*HB_SCAN_H];
    for(unsigned i=0;i<HB_SCAN_W*HB_SCAN_H;i++)preview[i]=scanout->argb[i]|UINT32_C(0xff000000);
    return hb_scanout_bgra(preview,HB_SCAN_W*HB_SCAN_H,out,bytes);
}
