#include "HomebrewMenu.h"
#include <string.h>

/* Small original raster alphabet. Rows are encoded in the low five bits. */
static const uint8_t alphabet[26][7]={
 {14,17,17,31,17,17,17},{30,17,17,30,17,17,30},{14,17,16,16,16,17,14},
 {30,17,17,17,17,17,30},{31,16,16,30,16,16,31},{31,16,16,30,16,16,16},
 {14,17,16,23,17,17,15},{17,17,17,31,17,17,17},{31,4,4,4,4,4,31},
 {7,2,2,2,18,18,12},{17,18,20,24,20,18,17},{16,16,16,16,16,16,31},
 {17,27,21,21,17,17,17},{17,25,21,19,17,17,17},{14,17,17,17,17,17,14},
 {30,17,17,30,16,16,16},{14,17,17,17,21,18,13},{30,17,17,30,20,18,17},
 {15,16,16,14,1,1,30},{31,4,4,4,4,4,4},{17,17,17,17,17,17,14},
 {17,17,17,17,17,10,4},{17,17,17,21,21,21,10},{17,17,10,4,10,17,17},
 {17,17,10,4,4,4,4},{31,1,2,4,8,16,31},
};
static const uint8_t two[7]={14,17,1,2,4,8,31}, four[7]={2,6,10,18,31,2,2},
 eight[7]={14,17,17,14,17,17,14}, six[7]={14,16,16,30,17,17,14};

static void rect(uint8_t *pixels,int x,int y,int w,int h,uint32_t c) {
    for(int row=y;row<y+h && row<HB_HEIGHT;row++) for(int col=x;col<x+w && col<HB_WIDTH;col++) {
        if(row<0||col<0) continue;
        uint8_t *p=pixels+((size_t)row*HB_WIDTH+col)*4;
        p[0]=(uint8_t)c; p[1]=(uint8_t)(c>>8); p[2]=(uint8_t)(c>>16); p[3]=255;
    }
}
static void text(uint8_t *pixels,int x,int y,const char *s,int scale,uint32_t color) {
    for(;*s;++s,x+=6*scale) {
        const uint8_t *glyph=NULL;
        if(*s>='A'&&*s<='Z')glyph=alphabet[*s-'A'];
        if(*s=='2')glyph=two;
        if(*s=='4')glyph=four;
        if(*s=='6')glyph=six;
        if(*s=='8')glyph=eight;
        if(glyph)for(int r=0;r<7;r++)for(int c=0;c<5;c++)
            if(glyph[r]&(16>>c))rect(pixels,x+c*scale,y+r*scale,scale,scale,color);
    }
}
void hb_menu_update(HBMenu *m,unsigned row,bool activated,bool passed) {
    if(!m||row>1)return;
    m->selected=(uint8_t)row;
    if(activated){m->has_press=true;m->last_press=(uint8_t)row;m->passed=passed;}
}
bool hb_menu_frame(const HBMenu *m,uint32_t argb,uint8_t *pixels,size_t n) {
    if(!m||!pixels||n<(size_t)HB_WIDTH*HB_HEIGHT*4||m->selected>1)return false;
    rect(pixels,0,0,HB_WIDTH,HB_MENU_TOP,argb);
    rect(pixels,0,HB_MENU_TOP,HB_WIDTH,HB_HEIGHT-HB_MENU_TOP,0x101927);
    rect(pixels,0,HB_MENU_TOP,HB_WIDTH,1,0x334669);
    text(pixels,14,23,"HOMEBREW AOT",2,0xf1f6ff);
    text(pixels,14,43,"PPC GUEST LAB",1,0x8caae0);
    for(unsigned row=0;row<2;row++){
        int y=55+(int)row*25;
        bool selected=m->selected==row;
        rect(pixels,14,y,228,21,selected?0x294472:0x202e45);
        rect(pixels,14,y,3,21,selected?0x90fbd4:0x5679ac);
        text(pixels,23,y+7,row?"AUDIO TEST":"RUN PROBE",1,0xf1f6ff);
        if(selected)text(pixels,192,y+7,"ACTIVE",1,0x90fbd4);
    }
    rect(pixels,14,108,228,1,0x334669);
    const char *status=m->has_press?(m->last_press?"TONE REQUESTED":(m->passed?"PROBE PASSED 42":"PROBE FAILED")):"SELECT THEN PRESS";
    text(pixels,14,118,status,1,0x90fbd4);
    text(pixels,176,118,"AOT BUILD",1,0x8caae0);
    return true;
}
