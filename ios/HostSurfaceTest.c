#include "HostSurface.h"
#include "RSXClear.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

int main(void) {
    HBPointer p={.5f,.5f,false};
    hb_touch(&p,2,-7);
    assert(p.x==1 && p.y==0);
    hb_touch(&p,.5f,.5f);
    assert(!hb_pad(&p,.1f,0,false,1)); assert(p.x==.5f);
    assert(hb_pad(&p,1,1,true,5)); assert(fabsf(p.x-.6f)<.001f && fabsf(p.y-.4f)<.001f);
    assert(!hb_pad(&p,0,0,true,0)); assert(!hb_pad(&p,0,0,false,0)); assert(hb_pad(&p,0,0,true,0));
    uint8_t image[HB_WIDTH*HB_HEIGHT*4 + 1];
    image[sizeof(image)-1]=99;
    hb_touch(&p,1,1);
    assert(!hb_frame(&p,42,image,sizeof(image)-2)); assert(hb_frame(&p,42,image,sizeof(image)-1));
    assert(image[sizeof(image)-2]==255 && image[sizeof(image)-3]==82 && image[sizeof(image)-1]==99);
    assert(image[2] == 23 && image[3] == 255);
    float a[HB_TONE_SAMPLES]; assert(!hb_tone(a,HB_TONE_SAMPLES-1)); assert(hb_tone(a,HB_TONE_SAMPLES));
    float rms=0; for (int i=0;i<HB_TONE_SAMPLES;i++) { assert(fabsf(a[i])<=.161f); rms+=a[i]*a[i]; }
    assert(rms/HB_TONE_SAMPLES>.002f && fabsf(a[0])<.00001f && fabsf(a[HB_TONE_SAMPLES-1])<.00001f);
    const uint8_t fifo[]={0,8,0x1d,0x90,0x80,0xff,0x26,0x04,0,0,0,0xf0};
    uint32_t argb=0; assert(hb_rsx_clear(fifo,sizeof(fifo),&argb) && argb==0x80ff2604u);
    uint8_t alt[]={0,4,0x1d,0x90,0xff,1,2,3,0,4,0x1d,0x94,0,0,0,0xf0};
    assert(hb_rsx_clear(alt,sizeof(alt),&argb) && argb==0xff010203u);
    alt[15]=0x70; assert(!hb_rsx_clear(alt,sizeof(alt),&argb) && argb==0xff010203u);
    alt[15]=0xf0; alt[2]=0x3d; assert(!hb_rsx_clear(alt,sizeof(alt),&argb));
    assert(!hb_rsx_clear(fifo,sizeof(fifo)-4,&argb)); assert(!hb_rsx_clear(fifo,11,&argb));
    puts("Host diagnostics: input, BGRA surface, RSX clear and PCM passed.");
}
