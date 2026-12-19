#include "SPUTextureHost.h"

bool hb_spu_texture_mount(HBGuestMachine *m,const void *palette,size_t palette_bytes,
                          const void *worker,size_t worker_bytes){
    if(!m || m->guest.opened || palette_bytes!=HB_SPU_TEXTURE_PALETTE_BYTES ||
       worker_bytes!=HB_SPU_TEXTURE_WORKER_BYTES)return false;
    CellFs fs=m->files;
    if(!cell_fs_mount(&fs,"/app_home/texture.argb",palette,palette_bytes) ||
       !cell_fs_mount(&fs,"/app_home/texture-worker.elf",worker,worker_bytes))return false;
    m->files=fs;
    return true;
}

bool hb_spu_texture_step(HBGuestMachine *m,unsigned step,uint64_t *result,HBScanout *scanout){
    if(!m || !result || !scanout || !step || step>HB_SPU_TEXTURE_STEPS+1 ||
       (m->guest.opened!=0)!=(step>1) || m->queue.flips!=step-1)return false;
    HBGuestEffects effects={0};
    const int rc=hb_machine_frame(m,15000,0,result,&effects);
    *scanout=effects.scanout;
    if(rc!=PPU_OK || effects.has_scene || effects.has_clear || effects.has_menu || effects.wants_tone)return false;
    if(step>HB_SPU_TEXTURE_STEPS)
        return *result==42 && !scanout->valid && !m->guest.opened && !m->queue.flips && !m->queue.texture_draws;
    return *result==0 && scanout->valid && scanout->id==4 && m->guest.opened && m->queue.flips==step &&
        m->queue.drains==step+1 && m->queue.texture_draws==step && m->queue.texture_samples==32u*step;
}
