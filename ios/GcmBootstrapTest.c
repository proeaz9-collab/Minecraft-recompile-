#include "RSXQueue.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
enum { IO=0x100000, N=0x100000, OUT=0x12000, READONLY=0x13000 };
#define BAD UINT64_C(0xffffffff80210003)
#define ALIGN UINT64_C(0xffffffff80210004)
#define FAIL UINT64_C(0xffffffff802100ff)
#define TAG UINT32_C(0xb7f3abcd)
static uint32_t rd(PpuState *s,uint64_t a){uint64_t v=0;assert(ppu_read(s,a,4,&v)==PPU_OK);return (uint32_t)v;}
static uint64_t call(HBRSXQueue *q,PpuState *s,unsigned op,uint64_t a,uint64_t b,uint64_t c,uint64_t d){
    s->r[11]=op;s->r[3]=a;s->r[4]=b;s->r[5]=c;s->r[6]=d;
    assert(hb_gcm_call(q,s)==PPU_OK);return s->r[3];
}
static void seed(PpuState *s) {
    assert(ppu_map(s,IO,N,PPU_R|PPU_W,NULL,0)==PPU_OK);
    assert(ppu_map(s,OUT,16,PPU_R|PPU_W,NULL,0)==PPU_OK);
    assert(ppu_map(s,READONLY,4,PPU_R,NULL,0)==PPU_OK);
    assert(ppu_write(s,OUT,4,TAG)==PPU_OK);
}
static uint64_t display(HBRSXQueue *q,PpuState *s,HBScanout *f,unsigned op,uint64_t a,uint64_t b,uint64_t c,uint64_t d,uint64_t e,int rc){
    s->r[11]=op;s->r[3]=a;s->r[4]=b;s->r[5]=c;s->r[6]=d;s->r[7]=e;
    assert(hb_display_call(q,s,f)==rc);return s->r[3];
}
/* Independent addressing oracle: seed every word, including row padding.
 * A failed late draw must roll back its valid preceding clear and geometry. */
static const uint32_t clear_words[]={
    0x40194,0xfeed0000,0xc0208,0x03040128,128,0x800,0x40220,1,
    0x80200,16u<<16,9u<<16,0x808c0,0x000a0003,0x00050002,
    0x81d90,0xffae3906,0xf0,0x40100,0};
enum { HW_CLEAR_WORDS=sizeof clear_words/sizeof clear_words[0], GEOM=0x90000, INDX=0xa0000 };
static const uint32_t indexed_draw[]={
    0x41740,0xc22,0x41680,0x80000000|GEOM,0x4174c,0xc44,0x4168c,0x80000008|GEOM,
    0x8181c,INDX,0x11,0x41808,5,0x41824,0x05000000,0x41808,0};
static void wr(PpuState *s,uint64_t a,uint32_t v){assert(ppu_write(s,a,4,v)==PPU_OK);}
static uint32_t seedword(uint32_t off){return TAG^off;}
static void seed_vram(PpuState *s){for(uint32_t a=0;a<HB_LOCAL_BYTES;a+=4)wr(s,HB_LOCAL_BASE+a,seedword(a));}
static void publish(PpuState *s,HBRSXQueue *q,const uint32_t *words,unsigned n){
    for(unsigned i=0;i<n;i++)wr(s,q->mem_base+q->get+4*i,words[i]);
    wr(s,q->ctrl,q->get+4*n);
}
static void clear_tests(PpuState *s,HBRSXQueue *q){
    static const struct {unsigned i;uint32_t v;} bad[]={
        {1,0xfeed0001},{3,0x03040228},{4,32},{5,HB_LOCAL_BYTES-64},{7,2},{9,15u<<16},
        {12,0x000a000a},{13,0},{16,0xf1},{17,0x40194},{18,1},{4,UINT32_MAX}
    };
    seed_vram(s);const uint32_t initial=q->get;
    for(unsigned i=0;i<sizeof bad/sizeof bad[0];i++){
        uint32_t w[HW_CLEAR_WORDS];
        for(unsigned n=0;n<HW_CLEAR_WORDS;n++)w[n]=clear_words[n];
        w[bad[i].i]=bad[i].v;publish(s,q,w,HW_CLEAR_WORDS);
        HBQueueFrame f={.has_scene=true,.scene={.count=77}};
        assert(!hb_rsx_queue_drain(q,s,&f) && q->get==initial && rd(s,q->ctrl+4)==initial && !q->drains);
        assert(f.has_scene && f.scene.count==77 && !q->surface_clears && !q->surface_clear_pixels);
        for(uint32_t a=0;a<HB_LOCAL_BYTES;a+=4)assert(rd(s,HB_LOCAL_BASE+a)==seedword(a));
    }
    static const unsigned boxes[][4]={{0,0,1,1},{15,8,1,1},{0,8,16,1},{15,0,1,9},{0,0,16,9},{1,1,13,6}};
    uint64_t pixels=0;
    for(unsigned i=0;i<sizeof boxes/sizeof boxes[0];i++)for(unsigned j=0;j<3;j++){
        seed_vram(s);uint32_t pitch=(j+1)*64,base=HB_LOCAL_BYTES-(8*pitch+64);
        unsigned x=boxes[i][0],y=boxes[i][1],w=boxes[i][2],h=boxes[i][3];
        uint32_t color=0xff435174u+0x10327*i+0x13052*j;
        uint32_t cmd[HW_CLEAR_WORDS];
        for(unsigned n=0;n<HW_CLEAR_WORDS;n++)cmd[n]=clear_words[n];
        cmd[4]=pitch;cmd[5]=base;cmd[12]=w<<16|x;cmd[13]=h<<16|y;cmd[15]=color;
        publish(s,q,cmd,HW_CLEAR_WORDS);
        HBQueueFrame f={0};assert(hb_rsx_queue_drain(q,s,&f) && !f.has_clear && !f.has_scene);
        pixels+=w*h;assert(q->surface_clear_pixels==pixels && q->surface_clears==3*i+j+1);
        for(uint32_t a=0;a<HB_LOCAL_BYTES;a+=4){
            uint32_t want=seedword(a);
            if(a>=base){uint32_t row=(a-base)/pitch,col=((a-base)%pitch)/4;
                if(row>=y && row<y+h && col>=x && col<x+w)want=color;}
            assert(rd(s,HB_LOCAL_BASE+a)==want);
        }
    }
}
static void geometry_tests(PpuState *s,HBRSXQueue *q){
    const uint32_t green=0x4090c0ff,red=0xc04050ff;
    const uint32_t vertices[]={0x40800000,0x40400000,red,0x41000000,0x40400000,red,0x40800000,0x40e00000,red,
        0x41000000,0x40e00000,green,0x41000000,0x40400000,green,0x40800000,0x40e00000,green};
    const uint32_t indices[]={1,2,0,5,3,4}; /* indexed and not sequential */
    for(unsigned i=0;i<sizeof vertices/4;i++)wr(s,IO+GEOM+4*i,vertices[i]);
    for(unsigned i=0;i<6;i++)assert(ppu_write(s,IO+INDX+2*i,2,indices[i])==PPU_OK);
    uint32_t cmd[HW_CLEAR_WORDS+sizeof indexed_draw/4];
    for(unsigned i=0;i<HW_CLEAR_WORDS;i++)cmd[i]=clear_words[i];
    for(unsigned i=0;i<sizeof indexed_draw/4;i++)cmd[HW_CLEAR_WORDS+i]=indexed_draw[i];
    unsigned n=sizeof cmd/4;
    seed_vram(s);const uint32_t begin=q->get;
    uint64_t old_clears=q->surface_clears,old_pixels=q->surface_clear_pixels;
    for(unsigned fault=0;fault<7;fault++){
        unsigned len=n;
        if(fault==0)len--; /* final END header without data */
        if(fault==1)wr(s,IO+GEOM+4*16,0x40e80000); /* fractional y late in triangle 2 */
        if(fault==2)wr(s,IO+GEOM+4*17,red); /* non-flat late triangle color */
        if(fault==3)assert(ppu_write(s,IO+INDX+10,2,HB_SCENE_MAX_VERTICES)==PPU_OK);
        if(fault==4)cmd[HW_CLEAR_WORDS+9]=N-2; /* second index would escape main IO */
        if(fault==5)cmd[HW_CLEAR_WORDS+3]=0x80000000|N;
        if(fault==6)cmd[n-1]=5; /* surplus BEGIN instead of END */
        publish(s,q,cmd,len);
        HBQueueFrame f={.has_clear=true,.argb=TAG};
        assert(!hb_rsx_queue_drain(q,s,&f) && q->get==begin && rd(s,q->ctrl+4)==begin);
        assert(f.has_clear && f.argb==TAG && q->surface_clears==old_clears && q->surface_clear_pixels==old_pixels &&
               q->surface_triangles==0 && q->surface_fragments==0);
        for(uint32_t a=0;a<HB_LOCAL_BYTES;a+=4)assert(rd(s,HB_LOCAL_BASE+a)==seedword(a));
        wr(s,IO+GEOM+4*16,vertices[16]);wr(s,IO+GEOM+4*17,vertices[17]);
        assert(ppu_write(s,IO+INDX+10,2,indices[5])==PPU_OK);
        cmd[HW_CLEAR_WORDS+9]=indexed_draw[9];cmd[HW_CLEAR_WORDS+3]=indexed_draw[3];cmd[n-1]=0;
    }
    publish(s,q,cmd,n);
    HBQueueFrame f={.has_clear=true};assert(hb_rsx_queue_drain(q,s,&f) && !f.has_clear && !f.has_scene);
    assert(q->get==begin+4*n && q->surface_clears==old_clears+1);
    assert(q->surface_clear_pixels==old_pixels+50 && q->surface_triangles==2 && q->surface_fragments==16);
    for(uint32_t a=0;a<HB_LOCAL_BYTES;a+=4){
        uint32_t want=seedword(a);
        if(a>=0x800){
            unsigned row=(a-0x800)/128,col=((a-0x800)%128)/4;
            if(col>=3 && col<13 && row>=2 && row<7)want=0xffae3906;
            if(col>=4 && col<8 && row>=3 && row<7)want=col+row<10?0xffc04050:0xff4090c0;
        }
        assert(rd(s,HB_LOCAL_BASE+a)==want);
    }
    /* Exactly one half-open owner even when both triangles share the full
     * diagonal: total 16 passed fragments, no seam or double-count. */
}
enum { TX_PITCH=128,TX_OFFSET=N-TX_PITCH-64,TX_VERT=0x84000 };
static uint32_t texel(unsigned x,unsigned y){return 0xff000000u|((0x23+9*x)<<16)|((0x24+15*y)<<8)|(0x33+2*x+3*y);}
static void texture_tests(PpuState *s,HBRSXQueue *q){
    for(unsigned row=0;row<2;row++){
        for(unsigned x=0;x<16;x++)wr(s,IO+TX_OFFSET+TX_PITCH*row+4*x,texel(x,row));
        if(!row)for(unsigned x=16;x<32;x++)wr(s,IO+TX_OFFSET+4*x,0x0055ff00); /* ignored padding */
    }
    const uint32_t v[4][5]={
        {0x40800000,0x40400000,UINT32_MAX,0x3e800000,0},
        {0x41000000,0x40400000,UINT32_MAX,0x3f400000,0},
        {0x40800000,0x40e00000,UINT32_MAX,0x3e800000,0x3f800000},
        {0x41000000,0x40e00000,UINT32_MAX,0x3f400000,0x3f800000}
    };
    const unsigned indices[]={1,2,0,2,3,1};
    for(unsigned i=0;i<6;i++)assert(ppu_write(s,IO+INDX+2*i,2,indices[i])==PPU_OK);
    const uint32_t methods[]={
        0x81a00,TX_OFFSET,0x1a52a,0x41a18,0x00030002,0x41840,0x00100080,
        0x41a08,0x30303,0x41a0c,0x80000000,0x41a10,0xaae4,0x41a14,0x01012000
    };
    const uint32_t draw[]={
        0x41740,0x1422,0x41680,0x80000000|TX_VERT,0x4174c,0x1444,0x4168c,0x80000008|TX_VERT,
        0x41760,0x1422,0x416a0,0x8000000c|TX_VERT,0x8181c,INDX,0x11,0x41808,5,0x41824,0x05000000,0x41808,0
    };
    enum { prefix=14,cm=sizeof methods/4,cl=HW_CLEAR_WORDS-prefix,tc=prefix+cm+cl,words=tc+sizeof draw/4 };
    uint32_t cmd[words];
    const uint32_t begin=q->get;
    const uint64_t prior=q->surface_clears,triangles=q->surface_triangles,fragments=q->surface_fragments;
    const uint64_t drains=q->drains,clear_pixels=q->surface_clear_pixels;
    for(unsigned mode=0;mode<28;mode++){
        seed_vram(s);
        for(unsigned i=0;i<4;i++)for(unsigned j=0;j<5;j++)wr(s,IO+TX_VERT+20*i+4*j,v[i][j]);
        memcpy(cmd,clear_words,prefix*4);memcpy(cmd+prefix,methods,sizeof methods);
        memcpy(cmd+prefix+cm,clear_words+prefix,cl*4);memcpy(cmd+tc,draw,sizeof draw);
        unsigned n=words;
        bool local=mode>=19,good=(mode>=16 && mode<19) || mode>=25;
        uint32_t source=0,source_width=mode==26?16:3;
        if(local){
            switch(mode){
            case 19:source=0x800;break;            /* alias, even outside scissor */
            case 20:source=0x780;break;            /* only the last source row aliases */
            case 21:source=HB_LOCAL_BYTES-64;break;
            case 22:source=HB_LOCAL_BASE+0x4000;break; /* guest VA is not a DMA offset */
            case 26:source=HB_LOCAL_BYTES-192;break;
            case 27:source=0x840;break;            /* fits entirely in target pitch gaps */
            default:source=0x4000;break;
            }
            cmd[prefix+1]=source;cmd[prefix+2]=(mode==23)?0x1a52b:0x1a529;
            cmd[prefix+4]=source_width<<16|2;
            if(mode!=21 && mode!=22)
                for(unsigned y=0;y<2;y++)for(unsigned x=0;x<source_width;x++)
                    wr(s,HB_LOCAL_BASE+source+TX_PITCH*y+4*x,
                       (mode==24 && y==1 && x==2)?0x00112233:texel(x,y));
        }
        switch(mode){
        case 0:cmd[prefix+1]=TX_OFFSET+1;break;
        case 1:cmd[prefix+1]=N-64;break;
        case 2:cmd[prefix+2]=0x2a52a;break;
        case 3:cmd[prefix+4]=0x00110002;break;
        case 4:cmd[prefix+6]=0x00120080;break;
        case 5:cmd[prefix+8]=0x10101;break;
        case 6:cmd[prefix+12]=0xaaaa;break;
        case 7:cmd[prefix+14]=0x02022000;break;
        case 8:memmove(cmd+prefix+7,cmd+prefix+9,(words-prefix-9)*4);n-=2;break;
        case 9:cmd[tc+11]=0x80000000|N;break;
        case 10:wr(s,IO+TX_VERT+60+12,0x7fc00000);break;
        case 11:wr(s,IO+TX_VERT+60+12,0x3f400001);break;
        case 12:wr(s,IO+TX_VERT+60+12,0x3f800001);break;
        case 13:wr(s,IO+TX_VERT+60+8,0xeeeeeeff);break;
        case 14:wr(s,IO+TX_OFFSET+TX_PITCH+8,0x64112233);break;
        case 15:cmd[tc+11]=0x80000001|TX_VERT;break;
        case 17:cmd[prefix+4]=0x00100002;break;
        case 18:cmd[prefix+4]=0x00100002;
            for(unsigned i=0;i<4;i++){wr(s,IO+TX_VERT+20*i+12,0x3f800000);wr(s,IO+TX_VERT+20*i+16,0x3f800000);}
            break;
        }
        publish(s,q,cmd,n);HBQueueFrame f={.has_clear=true,.argb=TAG};
        assert(hb_rsx_queue_drain(q,s,&f)==good);
        unsigned frames=local?(mode>=25?mode-21:3):(good?mode-15:0);
        assert(q->get==begin+words*4*frames && rd(s,q->ctrl+4)==q->get && q->drains==drains+frames);
        assert(q->surface_clears==prior+frames && q->surface_clear_pixels==clear_pixels+50*frames &&
               q->surface_triangles==triangles+2*frames && q->surface_fragments==fragments+16*frames &&
               q->texture_draws==frames && q->texture_samples==16*frames &&
               q->local_texture_draws==(mode>=25?mode-24:0));
        assert(good ? !f.has_clear && !f.has_scene : f.has_clear && f.argb==TAG);
        for(uint32_t a=0;a<HB_LOCAL_BYTES;a+=4){
            uint32_t want=seedword(a);
            if(local && mode!=21 && mode!=22 && a>=source){
                unsigned y=(a-source)/TX_PITCH,x=((a-source)%TX_PITCH)/4;
                if(y<2 && x<source_width)want=(mode==24 && y==1 && x==2)?0x00112233:texel(x,y);
            }
            if(good && a>=0x800){
                unsigned y=(a-0x800)/128,x=((a-0x800)%128)/4;
                if(x>=3 && x<13 && y>=2 && y<7)want=0xffae3906;
                /* Analytic oracle: four columns of sample centers. */
                if(x>=4 && x<8 && y>=3 && y<7){
                    if(mode==18)want=texel(15,1);
                    else if(mode==17 || mode==26)want=texel(5+2*(x-4),(y-3)/2);
                    else want=texel(x==4?0:x==7?2:1,(y-3)/2);
                }
            }
            assert(rd(s,HB_LOCAL_BASE+a)==want);
        }
        wr(s,IO+TX_OFFSET+TX_PITCH+8,texel(2,1));
    }
    puts("Texture: 22 atomic rejections; main/local exact-end, disjoint pitched rows and clamp-at-one passed.");
}
int main(void){
    PpuState s={0},other={0};HBRSXQueue q={0},fresh={0};
    seed(&s);seed(&other);unsigned original=s.count;
    assert(!call(&q,&s,HB_GCM_CONTROL,0,0,0,0));
    assert(call(&q,&s,HB_GCM_TO_OFFSET,IO,OUT,0,0)==BAD);
    assert(call(&q,&s,HB_GCM_INIT,OUT,32768,N,IO+4)==ALIGN);
    assert(call(&q,&s,HB_GCM_INIT,OUT+1,32768,N,IO)==ALIGN);
    assert(call(&q,&s,HB_GCM_INIT,OUT,16384,N,IO)==BAD);
    assert(call(&q,&s,HB_GCM_INIT,OUT,32769,N,IO)==BAD);
    assert(call(&q,&s,HB_GCM_INIT,OUT,32768,N*2,IO)==BAD);
    assert(call(&q,&s,HB_GCM_INIT,READONLY,32768,N,IO)==BAD);
    assert(call(&q,&s,HB_GCM_INIT,IO+4,32768,N,IO)==BAD);
    assert(call(&q,&s,HB_GCM_INIT,OUT,32768,N,UINT64_C(0x100100000))==BAD);
    assert(!q.bound && s.count==original && rd(&s,OUT)==TAG && rd(&s,IO+4)==0);
    assert(!call(&q,&s,HB_GCM_INIT,OUT,262144,N,IO));
    uint32_t ctx=rd(&s,OUT),ctrl=(uint32_t)call(&q,&s,HB_GCM_CONTROL,0,0,0,0);
    assert(q.gcm && s.count==original+1 && ctx && ctrl && ctx!=ctrl);
    assert(rd(&s,ctx)==IO+4096 && rd(&s,ctx+4)==IO+32768-4 && rd(&s,ctx+8)==IO+4096 && !rd(&s,ctx+12));
    assert(rd(&s,ctrl)==4096 && rd(&s,ctrl+4)==4096 && rd(&s,ctrl+8)==UINT32_MAX);
    assert(q.mem_base==IO && q.mem_size==N && q.io==4096 && q.size==32768-4096);
    assert(!call(&q,&s,HB_GCM_TO_OFFSET,IO,OUT+4,0,0) && rd(&s,OUT+4)==0);
    assert(!call(&q,&s,HB_GCM_TO_OFFSET,IO+N-1,OUT+4,0,0) && rd(&s,OUT+4)==N-1);
    assert(call(&q,&s,HB_GCM_TO_OFFSET,IO+N,OUT+4,0,0)==BAD);
    assert(call(&q,&s,HB_GCM_TO_OFFSET,IO-1,OUT+4,0,0)==BAD);
    assert(call(&q,&s,HB_GCM_TO_OFFSET,UINT64_MAX,OUT+4,0,0)==BAD);
    assert(call(&q,&s,HB_GCM_TO_OFFSET,IO,OUT+5,0,0)==BAD);
    assert(call(&q,&s,HB_GCM_TO_OFFSET,IO,READONLY,0,0)==BAD);
    assert(call(&q,&s,HB_GCM_INIT,OUT+4,32768,N,IO)==FAIL && rd(&s,OUT+4)==N-1);
    assert(!call(&fresh,&other,HB_GCM_CONTROL,0,0,0,0));
    assert(ppu_map(&other,ctx,4,PPU_R,NULL,0)==PPU_OK);
    assert(call(&fresh,&other,HB_GCM_INIT,OUT,32768,N,IO)==FAIL);
    assert(!fresh.bound && other.count==original+1 && rd(&other,OUT)==TAG);
    /* Distinct local and main apertures; no layout guessing or host pointers. */
    HBScanout img={.valid=true,.id=7,.argb={TAG}};
    assert(display(&fresh,&other,&img,HB_GCM_FLIP_STATUS,0,0,0,0,0,PPU_OK)==BAD && !fresh.flip_status_reads);
    assert(!display(&q,&s,&img,HB_GCM_FLIP_STATUS,0,0,0,0,0,PPU_OK));
    assert(!display(&q,&s,&img,HB_GCM_RESET_FLIP_STATUS,0,0,0,0,0,PPU_OK) && q.flip_pending);
    assert(display(&q,&s,&img,HB_GCM_FLIP_STATUS,0,0,0,0,0,PPU_OK)==1 && q.flip_status_reads==2);
    const uint32_t cfg=0x14000;
    assert(ppu_map(&s,cfg,24,PPU_R|PPU_W,NULL,0)==PPU_OK);
    assert(display(&q,&s,&img,HB_GCM_CONFIG,READONLY,0,0,0,0,PPU_OK)==BAD && !q.local_mapped);
    assert(display(&q,&s,&img,HB_GCM_CONFIG,cfg+4,0,0,0,0,PPU_OK)==BAD && !q.local_mapped);
    assert(!display(&q,&s,&img,HB_GCM_CONFIG,cfg,0,0,0,0,PPU_OK) && q.local_mapped);
    assert(rd(&s,cfg)==HB_LOCAL_BASE && rd(&s,cfg+4)==IO && rd(&s,cfg+8)==HB_LOCAL_BYTES && rd(&s,cfg+12)==N);
    assert(!call(&q,&s,HB_GCM_TO_OFFSET,HB_LOCAL_BASE+HB_LOCAL_BYTES-1,OUT+4,0,0) && rd(&s,OUT+4)==HB_LOCAL_BYTES-1);
    assert(call(&q,&s,HB_GCM_TO_OFFSET,HB_LOCAL_BASE+HB_LOCAL_BYTES,OUT+4,0,0)==BAD);
    assert(display(&q,&s,&img,HB_GCM_ACTIVE,OUT+8,0,0,0,0,PPU_OK)==BAD);
    assert(!display(&q,&s,&img,HB_GCM_DISPLAY,2,64,128,16,9,PPU_OK));
    assert(display(&q,&s,&img,HB_GCM_DISPLAY,2,1,128,16,9,PPU_OK)==BAD);
    assert(display(&q,&s,&img,HB_GCM_DISPLAY,2,0,32,16,9,PPU_OK)==BAD);
    assert(display(&q,&s,&img,HB_GCM_DISPLAY,2,0,64,15,9,PPU_OK)==BAD);
    assert(display(&q,&s,&img,HB_GCM_DISPLAY,2,0,64,16,10,PPU_OK)==BAD);
    assert(display(&q,&s,&img,HB_GCM_DISPLAY,8,0,64,16,9,PPU_OK)==BAD);
    assert(display(&q,&s,&img,HB_GCM_DISPLAY,2,HB_LOCAL_BYTES-64,128,16,9,PPU_OK)==BAD);
    assert(display(&q,&s,&img,HB_GCM_DISPLAY,2,UINT64_MAX,UINT64_MAX,16,9,PPU_OK)==BAD);
    assert(q.slots[2].pitch==128 && q.slots[2].offset==64);
    assert(display(&q,&s,&img,HB_GCM_FLIP,ctx+4,2,0,0,0,PPU_OK)==BAD);
    assert(display(&q,&s,&img,HB_GCM_FLIP,ctx,6,0,0,0,PPU_OK)==BAD);
    assert(ppu_write(&s,ctrl,4,4100)==PPU_OK);
    assert(display(&q,&s,&img,HB_GCM_FLIP,ctx,2,0,0,0,PPU_OK)==BAD);
    assert(ppu_write(&s,ctrl,4,4096)==PPU_OK && ppu_write(&s,ctx+8,4,IO+4100)==PPU_OK);
    assert(display(&q,&s,&img,HB_GCM_FLIP,ctx,2,0,0,0,PPU_OK)==BAD);
    assert(img.id==7 && img.argb[0]==TAG && q.flips==0 && q.flip_pending);
    assert(ppu_write(&s,ctx+8,4,IO+4096)==PPU_OK);
    unsigned region=0;while(region<s.count && s.regions[region].base!=HB_LOCAL_BASE)region++;
    assert(region<s.count);s.regions[region].flags=PPU_W;
    assert(display(&q,&s,&img,HB_GCM_FLIP,ctx,2,0,0,0,PPU_OK)==BAD && q.flip_pending);
    assert(img.id==7 && img.argb[0]==TAG && q.flips==0);
    s.regions[region].flags=PPU_R|PPU_W;
    assert(ppu_write(&s,HB_LOCAL_BASE+64+128*8+4*15,4,TAG)==PPU_OK);
    assert(!display(&q,&s,&img,HB_GCM_FLIP,ctx,2,0,0,0,PPU_YIELD));
    assert(img.valid && img.id==2 && img.argb[16*9-1]==TAG && q.flips==1);
    assert(!display(&q,&s,&img,HB_GCM_ACTIVE,OUT+8,0,0,0,0,PPU_OK) && rd(&s,OUT+8)==0x02000000);
    assert(display(&q,&s,&img,HB_GCM_ACTIVE,READONLY,0,0,0,0,PPU_OK)==BAD);
    assert(!q.flip_pending && !display(&q,&s,&img,HB_GCM_FLIP_STATUS,0,0,0,0,0,PPU_OK));
    assert(!display(&q,&s,&img,HB_GCM_FLIP_STATUS,0,0,0,0,0,PPU_OK)); /* sticky read */
    assert(!display(&q,&s,&img,HB_GCM_RESET_FLIP_STATUS,0,0,0,0,0,PPU_OK));
    assert(q.flip_pending && q.flip_status_resets==2 && q.flip_status_reads==4 && q.flips==1);
    assert(!fresh.flip_pending && !fresh.flip_status_resets && !fresh.flip_status_reads);
    assert(display(&q,&s,&img,HB_GCM_FLIP_STATUS,0,0,0,0,0,PPU_OK)==1 && q.active_id==2 && img.valid);
    clear_tests(&s,&q);geometry_tests(&s,&q);texture_tests(&s,&q);
    ppu_drop(&other);ppu_drop(&s);
    puts("Flip status: pending reset, invalid and unreadable frame rollback, completed snapshot, sticky query and state isolation passed.");
    puts("GCM bootstrap: context/control layout, aperture endpoints, invalid sizes, alias/collision rollback and independent sessions passed.");
    puts("Local target: 12 clear/7 draw rollback cases, 18 VRAM endpoint clears, indexed coverage and pitch passed.");
}
