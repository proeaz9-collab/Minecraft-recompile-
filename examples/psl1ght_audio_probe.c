#include "GuestBridge.h"
#include <assert.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef HB_AUDIO_EXPECT_FAULT
static void capture(const float *left,const float *right){
    const char *path=getenv("HB_AUDIO_TEST_OUTPUT");
    if(!path || !*path)return;
    FILE *f=fopen(path,"wb");assert(f);
    for(unsigned i=0;i<HB_AUDIO_FRAMES;i++){
        uint32_t words[2];
        memcpy(&words[0],&left[i],4);memcpy(&words[1],&right[i],4);
        for(unsigned c=0;c<2;c++)for(unsigned b=0;b<4;b++)assert(fputc((words[c]>>(8*b))&255,f)!=EOF);
    }
    assert(fclose(f)==0);
}
#endif

int main(void){
    HBGuestMachine m={0};
    HBGuestEffects effects={0};
    uint64_t out=0;
#ifdef HB_AUDIO_EXPECT_FAULT
    effects.argb=0x55cc28u;effects.pcm.contributions=9;effects.pcm.stereo[7]=1.0f;
    HBGuestEffects before;
    memcpy(&before,&effects,sizeof before);
    out=77;
    for(unsigned i=0;i<2;i++){
        const int rc=hb_machine_frame(&m,20000,0,&out,&effects);
        if(rc!=PPU_MEMORY)fprintf(stderr,"late fault: rc=%d, out=%" PRIu64 "\n",rc,out);
        assert(rc==PPU_MEMORY && out==77 && !memcmp(&effects,&before,sizeof before));
        assert(!m.guest.opened && !m.audio.initialized && m.failure==PPU_MEMORY);
    }
    puts("Late guest memory fault publishes neither audio nor a result.");
#else
    float left[HB_AUDIO_FRAMES+1],right[HB_AUDIO_FRAMES+1];
    for(unsigned repeat=0;repeat<2;repeat++){
        const int rc=hb_machine_frame(&m,20000,0,&out,&effects);
        if(rc || out!=42)fprintf(stderr,"audio: rc=%d guest result=%" PRIu64 "\n",rc,out);
        assert(rc==PPU_OK && out==42 && !m.audio.initialized && !m.guest.opened);
        assert(effects.pcm.contributions==4 && !effects.wants_tone && !effects.scanout.valid);
        left[0]=right[0]=123.0f;
        assert(!hb_audio_planar(&effects.pcm,left,right,HB_AUDIO_FRAMES-1));
        assert(left[0]==123.0f && right[0]==123.0f);
        left[HB_AUDIO_FRAMES]=right[HB_AUDIO_FRAMES]=321.0f;
        assert(hb_audio_planar(&effects.pcm,left,right,HB_AUDIO_FRAMES));
        assert(left[HB_AUDIO_FRAMES]==321.0f && right[HB_AUDIO_FRAMES]==321.0f);
        for(unsigned i=0;i<HB_AUDIO_FRAMES;i++){
            /* Independent dyadic scalar model: volume 1/2 times gains 1+2. */
            const float l=(float)(3*((int)(i%16)-8))/16.0f;
            const float r=(float)(3*((int)(i%32)-16))/32.0f;
            assert(effects.pcm.stereo[2*i]==l && effects.pcm.stereo[2*i+1]==r);
            assert(left[i]==fmaxf(-1.0f,fminf(1.0f,l)) && right[i]==fmaxf(-1.0f,fminf(1.0f,r)));
        }
    }
    capture(left,right);
    puts("CellAudio: 256 stereo frames / 512 exact float samples, gain, planar order, clipping and port errors.");
#endif
    hb_machine_reset(&m);
}
