#include "RSXArrays.h"
#include "HostSurface.h"
#include <string.h>
_Static_assert(sizeof(float)==4,"32-bit float required");

typedef struct {uint32_t offset;unsigned stride,bytes;bool have_offset,have_format;} Array;
static uint32_t load32(const uint8_t *p){return (uint32_t)p[0]<<24|(uint32_t)p[1]<<16|(uint32_t)p[2]<<8|p[3];}
static bool address(const Array *a,uint32_t index,uint32_t base,uint32_t io,uint32_t size,unsigned n,uint64_t *out){
    if(!a->have_offset || !a->have_format || a->offset<io)return false;
    uint64_t delta=(uint64_t)(a->offset-io)+(uint64_t)index*a->stride;
    if(delta>size || n>size-delta || (uint64_t)base+delta+n>UINT64_C(0x100000000))return false;
    *out=(uint64_t)base+delta; return true;
}
static float f32(uint64_t bits){uint32_t v=(uint32_t)bits;float f;memcpy(&f,&v,4);return f;}
static bool decode(const uint8_t *p,size_t len,PpuState *s,uint32_t base,uint32_t io,uint32_t size,
                   HBScene *out,unsigned *index_reads,HBTextureUV *uv){
    HBTextureUV pending_uv[HB_SCENE_MAX_VERTICES];
    if(!p || !s || !out || !index_reads || !len || len%4 || len>HB_RSX_DRAW_MAX)return false;
    HBScene next={0};Array pos={0},col={0},idx={0},tex={0};unsigned phase=0,reads=0;
    while(len){
        uint32_t h=load32(p);p+=4;len-=4;
        unsigned count=(h>>18)&0x7ff,method=h&0x1ffc;
        if(phase==2 || !count || count>len/4 || (h&~UINT32_C(0x5ffc1ffc)))return false;
        for(unsigned i=0;i<count;i++,p+=4,len-=4){
            uint32_t v=load32(p);
            if(!phase && (method==0x1680 || method==0x168c || (uv && method==0x16a0))){
                Array *a=method==0x1680 ? &pos : method==0x168c ? &col : &tex;
                if((v&UINT32_C(0xf0000000))!=UINT32_C(0x80000000))return false;
                a->offset=v&UINT32_C(0x0fffffff);a->have_offset=true;
                if(a!=&col && (a->offset&3))return false;
            }else if(!phase && (method==0x1740 || method==0x174c || (uv && method==0x1760))){
                Array *a=method==0x1740 ? &pos : method==0x174c ? &col : &tex;
                unsigned format=v&255;
                if(v>>16 || (a==&col ? format!=0x44 : (format!=0x22 && !(a==&pos && format==0x32))))return false;
                a->bytes=a==&col ? 4 : (format==0x32 ? 12 : 8);
                a->stride=(v>>8)&255;a->have_format=true;
                if(a->stride<a->bytes || (a!=&col && a->stride%4))return false;
            }else if(!phase && method==0x0a6c){
                if(v!=0x0201)return false; /* only LESS */
            }else if(!phase && (method==0x0a70 || method==0x0a74)){
                if(v>1)return false;
                if(method==0x0a74) next.depth_test=v!=0; else next.depth_write=v!=0;
            }else if(!phase && method==0x181c){
                if(v>0x0fffffffu)return false;
                idx.offset=v;idx.have_offset=true;
            }else if(!phase && method==0x1820){
                /* Only CELL/main-memory U32=0x01 or U16=0x11. */
                if(v!=0x01 && v!=0x11)return false;
                idx.stride=v==0x11 ? 2 : 4; idx.have_format=true;
            }else if(!phase && method==0x1714 && v==0){
                /* Synchronous reader: accepted vertex-cache invalidate is a no-op. */
            }else if(method==0x1808){
                if(!phase && v==5 && pos.have_format && pos.have_offset && col.have_format && col.have_offset &&
                   (!uv || (tex.have_format && tex.have_offset)))phase=1;
                else if(phase==1 && !v && next.count && !(next.count%3))phase=2;
                else return false;
            }else if(phase==1 && (method==0x1814 || method==0x1824)){
                uint32_t first=v&0xffffff;unsigned n=(v>>24)+1;
                if(n>HB_SCENE_MAX_VERTICES-next.count)return false;
                for(unsigned k=0;k<n;k++){
                    uint64_t xy,rgba,bx,by,bz=0,bc;
                    uint32_t vertex=first+k;
                    if(method==0x1824){
                        uint64_t ea,index;
                        if(!idx.have_format || idx.offset%idx.stride ||
                           !address(&idx,vertex,base,io,size,idx.stride,&ea) ||
                           ppu_read(s,ea,idx.stride,&index)!=PPU_OK || index>=HB_SCENE_MAX_VERTICES)return false;
                        vertex=(uint32_t)index;reads++;
                    }
                    if(!address(&pos,vertex,base,io,size,pos.bytes,&xy) || !address(&col,vertex,base,io,size,4,&rgba) ||
                       ppu_read(s,xy,4,&bx)!=PPU_OK || ppu_read(s,xy+4,4,&by)!=PPU_OK ||
                       (pos.bytes==12 && ppu_read(s,xy+8,4,&bz)!=PPU_OK) ||
                       ppu_read(s,rgba,4,&bc)!=PPU_OK)return false;
                    float x=f32(bx),y=f32(by),z=f32(bz);
                    if(!(x>=0 && x<=HB_WIDTH && y>=0 && y<=HB_HEIGHT && z>=0 && z<=1) || (bc&255)!=255)return false;
                    if(uv){
                        uint64_t st,bu,bv;
                        if(!address(&tex,vertex,base,io,size,8,&st) ||
                           ppu_read(s,st,4,&bu)!=PPU_OK || ppu_read(s,st+4,4,&bv)!=PPU_OK)return false;
                        float u=f32(bu)*256.f,vcoord=f32(bv)*256.f;
                        if(!(u>=0 && u<=256 && vcoord>=0 && vcoord<=256))return false;
                        uint16_t iu=(uint16_t)u,iv=(uint16_t)vcoord;
                        if(u!=iu || vcoord!=iv || bc!=UINT32_MAX)return false; /* exact Q8 UV and white tint */
                        pending_uv[next.count]=(HBTextureUV){iu,iv};
                    }
                    next.v[next.count++]=(HBSceneVertex){x,y,z,(uint32_t)(bc>>8)|((uint32_t)bc<<24)};
                }
            }else return false;
            if(!(h&UINT32_C(0x40000000)))method+=4;
        }
    }
    if(phase!=2)return false;
    if(uv)memcpy(uv,pending_uv,next.count*sizeof *uv);
    *out=next;*index_reads=reads;return true;
}
bool hb_rsx_arrays(const uint8_t *p,size_t len,PpuState *s,uint32_t base,uint32_t io,uint32_t size,HBScene *out,unsigned *index_reads){
    return decode(p,len,s,base,io,size,out,index_reads,NULL);
}
bool hb_rsx_textured_arrays(const uint8_t *p,size_t len,PpuState *s,uint32_t base,uint32_t io,uint32_t size,
                            HBScene *out,unsigned *index_reads,HBTextureUV uv[HB_SCENE_MAX_VERTICES]){
    return uv && decode(p,len,s,base,io,size,out,index_reads,uv);
}
