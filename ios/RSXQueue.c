#include "RSXQueue.h"
#include "RSXClear.h"
#include "RSXArrays.h"

static bool span(const PpuState *s,uint64_t addr,uint64_t size) {
    if(!s || addr>UINT32_MAX || !size || size>UINT64_C(0x100000000)-addr)return false;
    for(unsigned i=0;i<s->count;i++){
        const PpuRegion *r=&s->regions[i];
        if((r->flags&(PPU_R|PPU_W))==(PPU_R|PPU_W) && addr>=r->base &&
           addr+size<=(uint64_t)r->base+r->size)return true;
    }
    return false;
}
static void be(uint8_t *p,uint32_t x){
    p[0]=(uint8_t)(x>>24); p[1]=(uint8_t)(x>>16); p[2]=(uint8_t)(x>>8); p[3]=(uint8_t)x;
}
bool hb_rsx_queue_bind(HBRSXQueue *q,PpuState *s,uint64_t ctrl,uint64_t base,uint64_t size,uint64_t io) {
    if(!q || q->bound || ((ctrl|base|size|io)&3) || size<HB_QUEUE_MIN || size>HB_QUEUE_MAX ||
       io>UINT32_C(0x1ffffffc) || io+size>UINT32_C(0x20000000) ||
       !span(s,ctrl,12) || !span(s,base,size) || (base<ctrl+12 && ctrl<base+size))return false;
    uint8_t regs[12]; be(regs,(uint32_t)io); be(regs+4,(uint32_t)io); be(regs+8,UINT32_MAX);
    if(ppu_store_bytes(s,ctrl,regs,sizeof regs)!=PPU_OK)return false;
    *q=(HBRSXQueue){.bound=true,.ctrl=(uint32_t)ctrl,.base=(uint32_t)base,.size=(uint32_t)size,
                    .io=(uint32_t)io,.get=(uint32_t)io,.mem_base=(uint32_t)base,.mem_io=(uint32_t)io,.mem_size=(uint32_t)size};
    return true;
}
/* Bounded public GCM ABI: one aligned 1 MiB IO aperture, first 32 KiB
 * command fragment only, 4 KiB initial reservation, no refill callback. */
#define GCM_STATE UINT32_C(0xdfd00000)
#define GCM_MIB UINT32_C(0x100000)
#define GCM_INVALID UINT32_C(0x80210003)
#define GCM_ALIGN UINT32_C(0x80210004)
#define GCM_FAIL UINT32_C(0x802100ff)
int hb_gcm_call(HBRSXQueue *q,PpuState *s){
    if(!q || !s)return PPU_STATE;
    uint32_t status=0;
    switch(s->r[11]){
    case HB_GCM_INIT:{
        uint64_t out=s->r[3],cmd=s->r[4],size=s->r[5],base=s->r[6];
        if(q->bound){status=GCM_FAIL;break;}
        if((base&(GCM_MIB-1)) || (out&3)){status=GCM_ALIGN;break;}
        if(size!=GCM_MIB || cmd<32768 || cmd>size || cmd%32768 ||
           !base || !out || !ppu_writable(s,out,4) || !span(s,base,size) ||
           (out<base+size && base<out+4)){status=GCM_INVALID;break;}
        /* Separate guest-visible context and controls. Mapping can fail on
         * a collision; in that case no caller bytes or queue state change. */
        uint8_t image[76]={0};
        be(image,(uint32_t)base+4096);be(image+4,(uint32_t)base+32768-4);
        be(image+8,(uint32_t)base+4096); /* callback remains null */
        be(image+64,4096);be(image+68,4096);be(image+72,UINT32_MAX);
        if(ppu_map(s,GCM_STATE,4096,PPU_R|PPU_W,image,sizeof image)!=PPU_OK){status=GCM_FAIL;break;}
        (void)ppu_write(s,out,4,GCM_STATE);
        *q=(HBRSXQueue){.bound=true,.gcm=true,.ctrl=GCM_STATE+64,
            .base=(uint32_t)base+4096,.size=32768-4096,.io=4096,.get=4096,
            .mem_base=(uint32_t)base,.mem_io=0,.mem_size=GCM_MIB};
        break;
    }
    case HB_GCM_CONTROL:s->r[3]=q->gcm ? q->ctrl : 0;return PPU_OK;
    case HB_GCM_TO_OFFSET:{
        uint64_t ea=s->r[3],out=s->r[4];
        uint64_t start=q->local_mapped && ea>=HB_LOCAL_BASE && ea-HB_LOCAL_BASE<HB_LOCAL_BYTES ? HB_LOCAL_BASE : q->mem_base;
        uint32_t limit=start==HB_LOCAL_BASE && q->local_mapped ? HB_LOCAL_BYTES : q->mem_size;
        if(!q->gcm || ea<start || ea-start>=limit || !out ||
           (out&3) || !ppu_writable(s,out,4)){status=GCM_INVALID;break;}
        (void)ppu_write(s,out,4,ea-start);break;
    }
    default:return PPU_SYSCALL;
    }
    s->r[3]=status ? UINT64_C(0xffffffff00000000)|status : 0;
    return PPU_OK;
}
/* Synchronous HLE scanout, not FIFO flip-command emulation. Local memory is
 * a separate guest region (not the main IO aperture) allocated on config. */
int hb_display_call(HBRSXQueue *q,PpuState *s,HBScanout *image){
    if(!q || !s || !image)return PPU_STATE;
    uint32_t status=GCM_INVALID;
    if(q->gcm)switch(s->r[11]){
    case HB_GCM_CONFIG:{
        uint64_t out=s->r[3];uint8_t cfg[24]={0};
        if(!out || (out&3) || !span(s,out,sizeof cfg))break;
        if(!q->local_mapped && ppu_map(s,HB_LOCAL_BASE,HB_LOCAL_BYTES,PPU_R|PPU_W,NULL,0)!=PPU_OK)break;
        q->local_mapped=true;be(cfg,HB_LOCAL_BASE);be(cfg+4,q->mem_base);
        be(cfg+8,HB_LOCAL_BYTES);be(cfg+12,q->mem_size);
        /* Nominal values only. No GPU clock or vblank timing is modeled. */
        be(cfg+16,650000000u);be(cfg+20,500000000u);
        if(ppu_store_bytes(s,out,cfg,sizeof cfg)!=PPU_OK)return PPU_MEMORY;
        status=0;break;
    }
    case HB_GCM_DISPLAY:{
        uint64_t id=s->r[3],off=s->r[4],pitch=s->r[5],w=s->r[6],h=s->r[7];
        if(!q->local_mapped || id>=8 || w!=HB_SCAN_W || h!=HB_SCAN_H || (off&63) ||
           off>=HB_LOCAL_BYTES || pitch<w*4 || (pitch&63) || pitch>HB_LOCAL_BYTES ||
           (h-1)*pitch+w*4>HB_LOCAL_BYTES-off)break;
        q->slots[id]=(HBDisplaySlot){true,(uint32_t)off,(uint32_t)pitch};status=0;break;
    }
    case HB_GCM_ACTIVE:{
        uint64_t out=s->r[3];
        if(!out || !ppu_writable(s,out,1) || !q->flips)break;
        if(ppu_write(s,out,1,q->active_id)!=PPU_OK)return PPU_MEMORY;
        status=0;break;
    }
    case HB_GCM_FLIP_STATUS:
        /* Match normal SDK sample use: a pending flip is nonzero, a
         * completed software publication is zero. Not a display fence. */
        q->flip_status_reads++;s->r[3]=q->flip_pending ? 1u : 0u;return PPU_OK;
    case HB_GCM_RESET_FLIP_STATUS:
        q->flip_status_resets++;q->flip_pending=true;status=0;break;
    case HB_GCM_FLIP:{
        uint64_t ctx=s->r[3],id=s->r[4],put=0,get=0,current=0;
        if(ctx!=GCM_STATE || id>=8 || !q->slots[id].valid || !q->local_mapped ||
           ppu_read(s,q->ctrl,4,&put)!=PPU_OK || ppu_read(s,q->ctrl+4,4,&get)!=PPU_OK ||
           ppu_read(s,ctx+8,4,&current)!=PPU_OK || current!=(uint64_t)q->mem_base+put ||
           put!=q->get || get!=put)break;
        HBDisplaySlot slot=q->slots[id];HBScanout frame={.valid=true,.id=(uint8_t)id};
        for(unsigned y=0;y<HB_SCAN_H;y++)for(unsigned x=0;x<HB_SCAN_W;x++){
            uint64_t px;
            if(ppu_read(s,(uint64_t)HB_LOCAL_BASE+slot.offset+y*slot.pitch+4*x,4,&px)!=PPU_OK)goto done;
            frame.argb[y*HB_SCAN_W+x]=(uint32_t)px;
        }
        *image=frame;q->active_id=(unsigned)id;q->flips++;q->flip_pending=false;s->r[3]=0;return PPU_YIELD;
    }
    default:return PPU_SYSCALL;
    }
done:
    s->r[3]=status ? UINT64_C(0xffffffff00000000)|status : 0;
    return PPU_OK;
}
typedef struct {const HBRSXQueue *q; PpuState *s; uint32_t pos,put; unsigned spent;} Reader;
static bool word(Reader *r,uint32_t *v){
    uint64_t data;
    if(r->spent>=HB_QUEUE_WORD_BUDGET || r->pos==r->put ||
       r->pos<r->q->io || r->pos-r->q->io>=r->q->size ||
       ppu_read(r->s,(uint64_t)r->q->base+(r->pos-r->q->io),4,&data)!=PPU_OK)return false;
    r->spent++;r->pos+=4;*v=(uint32_t)data;return true;
}
/* Narrow NV4097 target-0 profile: pretransformed triangles and/or
 * a color clear. Target setup and all commands must fit in the same drain.
 * All parsing, validation and rasterization precede any guest-memory write. */
enum { TEX_MAX=16 };
typedef struct {uint32_t offset,pitch,w,h;bool local;} TextureSetup;
typedef struct {uint32_t texel[TEX_MAX*TEX_MAX];unsigned w,h;} TextureImage;
typedef struct {
    uint32_t pitch,offset,x,y,w,h,color;
    TextureSetup texture;
    uint32_t alpha_func,alpha_ref;
    bool textured,alpha_configured,alpha_test;
    bool clear;
    size_t draw_at;
} LocalTarget;
typedef struct {
    uint16_t dirty[HB_SCAN_H];
    uint8_t rows[HB_SCAN_H][4*HB_SCAN_W];
} TargetWrites;
static uint32_t from_be(const uint8_t *p){
    return (uint32_t)p[0]<<24|(uint32_t)p[1]<<16|(uint32_t)p[2]<<8|p[3];
}
static bool target_plan(const uint8_t *p,size_t len,LocalTarget *v){
    const unsigned setup=511,color=512,texture_mask=0x3fc00,alpha_mask=0x1c0000;
    unsigned seen=0;size_t at=0;v->draw_at=len;
    while(at<len){
        uint32_t h=from_be(p+at);
        unsigned count=(h>>18)&0x7ff,method=h&0x1ffc;
        if(!count || count>(len-at-4)/4 || (h&~UINT32_C(0x5ffc1ffc)))return false;
        if(method==0x1680 || method==0x168c || method==0x1740 || method==0x174c || method==0x1714 ||
           method==0x181c || method==0x1820 || method==0x16a0 || method==0x1760){
            v->draw_at=at;break; /* the remaining words are validated as a complete draw */
        }
        at+=4;
        for(unsigned i=0;i<count;i++,at+=4){
            uint32_t arg=from_be(p+at);unsigned bit=0;
            if(v->clear){
                if(method!=0x100 || arg)return false; /* only ordinary trailing NOP before a draw */
            }else{
                switch(method){
                case 0x194:bit=1;if(arg!=0xfeed0000)return false;break; /* color0 DMA: local */
                case 0x200:bit=2;if(arg!=((uint32_t)HB_SCAN_W<<16))return false;break;
                case 0x204:bit=4;if(arg!=((uint32_t)HB_SCAN_H<<16))return false;break;
                case 0x208:bit=8;if(arg!=0x03040128)return false;break; /* linear A8R8G8B8 */
                case 0x20c:bit=16;v->pitch=arg;break;
                case 0x210:bit=32;v->offset=arg;break;
                case 0x220:bit=64;if(arg!=1)return false;break;
                case 0x304:bit=1u<<18;if(arg>1)return false;v->alpha_test=arg!=0;break;
                case 0x308:bit=1u<<19;if(arg<0x200 || arg>0x207)return false;v->alpha_func=arg;break;
                case 0x30c:bit=1u<<20;if(arg>255)return false;v->alpha_ref=arg;break;
                case 0x8c0:bit=128;v->x=arg&65535;v->w=arg>>16;break;
                case 0x8c4:bit=256;v->y=arg&65535;v->h=arg>>16;break;
                case 0x1a00:bit=1u<<10;v->texture.offset=arg;break;/* slot 0 */
                case 0x1a04:
                    bit=1u<<11;
                    /* 2D, linear A8R8G8B8, normalized, one level. PSL1GHT
                     * LoadTexture encodes the location as 1 (local) or 2 (main). */
                    if(arg!=0x0001a529 && arg!=0x0001a52a)return false;
                    v->texture.local=arg==0x0001a529;
                    break;
                case 0x1a08:bit=1u<<12;if(arg!=0x00030303)return false;break;/* clamp to edge */
                case 0x1a0c:bit=1u<<13;if(arg!=0x80000000)return false;break;/* enabled, mip 0 */
                case 0x1a10:bit=1u<<14;if(arg!=0x0000aae4)return false;break;/* identity ARGB remap */
                case 0x1a14:bit=1u<<15;if(arg!=0x01012000)return false;break;/* point min/mag, neutral bias */
                case 0x1a18:bit=1u<<16;v->texture.w=arg>>16;v->texture.h=arg&65535;break;
                case 0x1840:bit=1u<<17;if(arg>>16!=0x10)return false;v->texture.pitch=arg&65535;break;/* depth 1 */
                case 0x1d90:bit=color;v->color=arg;break;
                case 0x1d94:if((seen&(setup|color))!=(setup|color) || arg!=0xf0)return false;v->clear=true;break;
                default:return false;
                }
            }
            if(seen&bit)return false;
            seen|=bit;
            if(!(h&0x40000000))method+=4;
        }
    }
    v->textured=(seen&texture_mask)!=0;
    if(v->textured && ((seen&texture_mask)!=texture_mask || v->draw_at==len))return false;
    v->alpha_configured=(seen&alpha_mask)!=0;
    if(v->alpha_configured && (!v->textured || (seen&alpha_mask)!=alpha_mask))return false;
    return (seen&setup)==setup && (v->clear || (v->draw_at<len && !(seen&color))) &&
           !(v->offset&63) && v->offset<HB_LOCAL_BYTES && !(v->pitch&63) &&
           v->pitch>=HB_SCAN_W*4 && v->pitch<=HB_LOCAL_BYTES &&
           (uint64_t)v->pitch*(HB_SCAN_H-1)+HB_SCAN_W*4<=HB_LOCAL_BYTES-v->offset &&
           v->w && v->h && v->x+v->w<=HB_SCAN_W && v->y+v->h<=HB_SCAN_H;
}
static bool read_texture(const LocalTarget *dst,const HBRSXQueue *q,PpuState *s,TextureImage *tex){
    const TextureSetup *t=&dst->texture;
    if(!t->w || t->w>TEX_MAX || !t->h || t->h>TEX_MAX ||
       (t->offset&63) || (t->pitch&63) || t->pitch<4*t->w || t->pitch>4096)return false;
    const uint32_t io=t->local?0:q->mem_io;
    const uint32_t limit=t->local?HB_LOCAL_BYTES:q->mem_size;
    const uint32_t base=t->local?HB_LOCAL_BASE:q->mem_base;
    const uint32_t rowbytes=4*t->w;
    if(t->offset<io)return false;
    const uint32_t off=t->offset-io;
    const uint64_t bytes=(uint64_t)(t->h-1)*t->pitch+rowbytes;
    if(off>=limit || bytes>limit-off || !span(s,(uint64_t)base+off,bytes))return false;
    if(t->local){
        /* A finished pass is readable in the next drain. Feedback into
         * any texel of the currently bound target is unsupported, even
         * outside the scissor. Pitch padding is not part of either image. */
        for(unsigned y=0;y<t->h;y++)for(unsigned dy=0;dy<HB_SCAN_H;dy++){
            uint32_t src_row=off+y*t->pitch,dst_row=dst->offset+dy*dst->pitch;
            if(src_row<dst_row+HB_SCAN_W*4 && dst_row<src_row+rowbytes)return false;
        }
    }
    tex->w=t->w;tex->h=t->h;
    /* Reload visible texels each drain, ignoring padding. */
    for(unsigned y=0;y<t->h;y++)for(unsigned x=0;x<t->w;x++){
        uint64_t argb;
        if(ppu_read(s,(uint64_t)base+off+y*t->pitch+4*x,4,&argb)!=PPU_OK ||
           (!dst->alpha_configured && (argb>>24)!=255))return false;
        tex->texel[y*t->w+x]=(uint32_t)argb;
    }
    return true;
}
typedef struct {int32_t x,y;} Point;
static int32_t edge(Point a,Point b,Point p){
    return (b.x-a.x)*(p.y-a.y)-(b.y-a.y)*(p.x-a.x);
}
static bool covered(Point a,Point b,int32_t e){
    return e>0 || (e==0 && (b.y<a.y || (b.y==a.y && b.x>a.x))); /* top-left, y down */
}
static void pixel(TargetWrites *out,unsigned x,unsigned y,uint32_t argb){
    out->dirty[y]|=(uint16_t)(1u<<x);be(out->rows[y]+4*x,argb);
}
static uint32_t sample(const TextureImage *tex,const HBTextureUV *v,const int32_t w[3],int32_t area){
    uint64_t u=0,vcoord=0;
    for(unsigned i=0;i<3;i++){u+=(uint64_t)w[i]*v[i].u;vcoord+=(uint64_t)w[i]*v[i].v;}
    unsigned x=(unsigned)(u*tex->w/((uint64_t)area*256)),y=(unsigned)(vcoord*tex->h/((uint64_t)area*256));
    if(x>=tex->w)x=tex->w-1;
    if(y>=tex->h)y=tex->h-1;
    return tex->texel[y*tex->w+x];
}
static bool alpha_pass(uint32_t func,uint32_t src,uint32_t ref){
    switch(func){
        case 0x200:return false;
        case 0x201:return src<ref;
        case 0x202:return src==ref;
        case 0x203:return src<=ref;
        case 0x204:return src>ref;
        case 0x205:return src!=ref;
        case 0x206:return src>=ref;
        case 0x207:return true;
        default:return false;
    }
}
static bool target_draw(const LocalTarget *t,const HBScene *s,TargetWrites *out,unsigned *fragments,
                        const TextureImage *tex,const HBTextureUV *uv,unsigned *samples,unsigned *rejected){
    /* The shared array decoder already checked finite coordinates, opacity
     * and vertex count. This profile further requires whole-pixel XY, Z=0,
     * uniform color per triangle and no depth state. Coordinates are doubled
     * to test centers exactly. Decoder bounds (256x144) fit int32 products. */
    if(s->depth_test || s->depth_write)return false;
    for(unsigned i=0;i<s->count;i+=3){
        Point p[3];HBTextureUV v[3];const uint32_t color=s->v[i].argb;
        for(unsigned j=0;j<3;j++){
            HBSceneVertex a=s->v[i+j];int32_t x=(int32_t)a.x,y=(int32_t)a.y;
            if(a.argb!=color || a.z!=0 || a.x!=(float)x || a.y!=(float)y)return false;
            p[j]=(Point){2*x,2*y};
            if(tex)v[j]=uv[i+j];
        }
        int32_t area=edge(p[0],p[1],p[2]);
        if(!area)continue;
        if(area<0){
            Point swap=p[1];p[1]=p[2];p[2]=swap;area=-area;
            if(tex){HBTextureUV other=v[1];v[1]=v[2];v[2]=other;}
        }
        for(unsigned y=t->y;y<t->y+t->h;y++)for(unsigned x=t->x;x<t->x+t->w;x++){
            Point c={(int32_t)(2*x+1),(int32_t)(2*y+1)};
            int32_t w[3]={edge(p[1],p[2],c),edge(p[2],p[0],c),edge(p[0],p[1],c)};
            if(covered(p[1],p[2],w[0]) && covered(p[2],p[0],w[1]) && covered(p[0],p[1],w[2])){
                uint32_t argb=color;
                if(tex){
                    argb=sample(tex,v,w,area);(*samples)++;
                    if(t->alpha_test && !alpha_pass(t->alpha_func,argb>>24,t->alpha_ref)){
                        (*rejected)++;
                        continue;
                    }
                }
                pixel(out,x,y,argb);(*fragments)++;
            }
        }
    }
    return true;
}
bool hb_rsx_queue_drain(HBRSXQueue *q,PpuState *s,HBQueueFrame *out){
    uint64_t put,get;
    if(!q || !q->bound || !out || !span(s,q->ctrl,12) || !span(s,q->base,q->size) ||
       ppu_read(s,q->ctrl,4,&put)!=PPU_OK || ppu_read(s,(uint64_t)q->ctrl+4,4,&get)!=PPU_OK ||
       get!=q->get || (put&3) || put<q->io || put-q->io>=q->size)return false;
    Reader r={q,s,q->get,(uint32_t)put,0};
    bool wrapped=false;
    uint8_t wire[HB_RSX_DRAW_MAX+12];size_t used=0;
    while(r.pos!=r.put){
        uint32_t h;
        if(!word(&r,&h))return false;
        if(!h)continue; /* one-word NOP */
        if(h==(UINT32_C(0x20000000)|q->io)){
            if(wrapped || put>=q->get)return false;
            wrapped=true;r.pos=q->io;continue;
        }
        unsigned count=(h>>18)&0x7ff;
        if(!count || (h&~UINT32_C(0x5ffc1ffc)) || (1+count)*4>sizeof wire-used)return false;
        be(wire+used,h);used+=4;
        for(unsigned i=0;i<count;i++){
            uint32_t arg;if(!word(&r,&arg))return false;
            be(wire+used,arg);used+=4;
        }
    }
    HBQueueFrame pending={0};size_t offset=0;bool arrays=false;unsigned index_reads=0;
    LocalTarget target={0};TargetWrites staged={0};
    bool local=used>=8 && (from_be(wire)&0x1ffc)==0x194;
    unsigned triangles=0,fragments=0,samples=0,rejected=0;
    if(local){
        if(!q->gcm || !q->local_mapped || !target_plan(wire,used,&target) ||
           !span(s,(uint64_t)HB_LOCAL_BASE+target.offset,(HB_SCAN_H-1)*target.pitch+4*HB_SCAN_W))return false;
        if(target.clear)
            for(unsigned y=target.y;y<target.y+target.h;y++)
                for(unsigned x=target.x;x<target.x+target.w;x++)pixel(&staged,x,y,target.color);
        if(target.draw_at<used){
            HBScene draw;
            const uint8_t *cmd=wire+target.draw_at;size_t n=used-target.draw_at;
            if(target.textured){
                TextureImage tex;HBTextureUV uv[HB_SCENE_MAX_VERTICES];
                if(!read_texture(&target,q,s,&tex) ||
                   !hb_rsx_textured_arrays(cmd,n,s,q->mem_base,q->mem_io,q->mem_size,&draw,&index_reads,uv) ||
                   !target_draw(&target,&draw,&staged,&fragments,&tex,uv,&samples,&rejected))return false;
            }else if(!hb_rsx_arrays(cmd,n,s,q->mem_base,q->mem_io,q->mem_size,&draw,&index_reads) ||
                     !target_draw(&target,&draw,&staged,&fragments,NULL,NULL,&samples,&rejected))return false;
            triangles=draw.count/3;
        }
        offset=used;
    }
    if(!local && used>=12 && wire[0]==0 && wire[1]==8 && wire[2]==0x1d && wire[3]==0x90){
        if(!hb_rsx_clear(wire,12,&pending.argb))return false;
        pending.has_clear=true;offset=12;
    }
    if(used>offset){
        /* The existing immediate profile begins with BEGIN. Arrays start by
         * binding attributes or invalidating cache; no heuristic data fallback. */
        const uint8_t *cmd=wire+offset;
        unsigned first=(((unsigned)cmd[2]<<8)|cmd[3])&0x1ffc;
        if(first==0x1808){
            if(!hb_rsx_immediate(cmd,used-offset,&pending.scene))return false;
        }else {
            if(!hb_rsx_arrays(cmd,used-offset,s,q->mem_base,q->mem_io,q->mem_size,&pending.scene,&index_reads))return false;
            arrays=true;
        }
        pending.has_scene=true;
    }
    /* All parsing completed: only now acknowledge GET and publish effects. */
    if(r.spent && ppu_write(s,(uint64_t)q->ctrl+4,4,put)!=PPU_OK)return false;
    if(local){
        /* Destination and GET were validated under one cooperative guest
         * state; nothing can change either mapping during this commit. */
        for(unsigned y=0;y<HB_SCAN_H;y++){
            unsigned x=0;
            while(x<HB_SCAN_W){
                if(!(staged.dirty[y]&(1u<<x))){x++;continue;}
                unsigned first=x++;
                while(x<HB_SCAN_W && (staged.dirty[y]&(1u<<x)))x++;
                (void)ppu_store_bytes(s,(uint64_t)HB_LOCAL_BASE+target.offset+y*target.pitch+4*first,
                                      staged.rows[y]+4*first,4*(x-first));
            }
        }
        if(target.clear){q->surface_clears++;q->surface_clear_pixels+=(uint64_t)target.w*target.h;}
        q->surface_triangles+=triangles;q->surface_fragments+=fragments;
        if(target.textured){
            q->texture_draws++;q->texture_samples+=samples;q->alpha_rejected+=rejected;
            if(target.texture.local)q->local_texture_draws++;
        }
    }
    *out=pending;
    if(arrays){q->array_frames++;q->vertices_fetched+=pending.scene.count;
        if(index_reads){q->indexed_frames++;q->indices_fetched+=index_reads;}}
    if(r.spent){q->get=(uint32_t)put;q->drains++;if(wrapped)q->wraps++;}
    return true;
}
