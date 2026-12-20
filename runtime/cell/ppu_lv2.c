#include "ppu_lv2.h"
#include "lv2.h"
#include "rofs.h"
#include "spu_elf_layout.h"
#include "spu_group_dma.h"
#include <stdlib.h>
#include <string.h>

/* Independent, bounded default-container profile. Guest ELFs can already
 * occupy pieces of the virtual arena. Unrelated mappings are never freed. */
#define HEAP_FIRST UINT32_C(0x10000000)
#define HEAP_END   UINT32_C(0x20000000)
#define HEAP_LIMIT UINT32_C(0x02000000)
#define E_INVALID  UINT32_C(0x80010002)
#define E_NO_MEM   UINT32_C(0x80010004)
#define E_FAULT    UINT32_C(0x8001000d)
#define E_ALIGN    UINT32_C(0x80010010)
#define E_BUSY     UINT32_C(0x8001000a)

static bool group_executing(const PpuSpuGroups *book){
    for(unsigned i=0;i<PPU_SPU_GROUP_CAP;i++)if(book->slots[i].execution)return true;
    return false;
}

static uint32_t available(const PpuState *s) {
    uint32_t left=HEAP_LIMIT;
    for(unsigned i=0;i<s->count;i++)
        if(s->regions[i].lv2_heap) left-=s->regions[i].size;
    return left;
}

static uint32_t allocate(PpuState *s,uint64_t size,uint64_t flags,uint64_t out) {
    uint32_t page;
    if(!size) return E_ALIGN;
    if(flags==0x200) page=65536;
    else if(!flags || flags==0x400) page=1048576;
    else return E_INVALID;
    if(size%page) return E_ALIGN;
    if(size>available(s) || s->count>=PPU_SEG_MAX) return E_NO_MEM;
    /* Validate before mapping: output cannot point into the prospective block. */
    if(!out || !ppu_writable(s,out,4)) return E_FAULT;

    uint64_t at=HEAP_FIRST;
    while(at+size<=HEAP_END) {
        uint64_t next=at;
        for(unsigned i=0;i<s->count;i++) {
            const PpuRegion *r=&s->regions[i];
            uint64_t end=(uint64_t)r->base+r->size;
            if(r->base<at+size && end>at && end>next) next=end;
        }
        if(next!=at) {
            at=(next+page-1)&~(uint64_t)(page-1);
            continue;
        }
        if(ppu_map(s,(uint32_t)at,(uint32_t)size,PPU_R|PPU_W,NULL,0)!=PPU_OK)
            return E_NO_MEM;
        /* Single cooperative PPU: previous ranges remain stable across map. */
        s->regions[s->count-1].lv2_heap=1;
        (void)ppu_write(s,out,4,at);
        return 0;
    }
    return E_NO_MEM;
}

static uint32_t release(PpuState *s,uint64_t addr) {
    for(unsigned i=0;i<s->count;i++) {
        PpuRegion *r=&s->regions[i];
        if(r->lv2_heap && r->base==addr) {
            /* Do not replace a mapping under a suspended DMA transaction. */
            if(group_executing(&s->spu_groups))return E_BUSY;
            ppu_invalidate_reservation(s,addr,r->size);
            free(r->bytes);
            *r=s->regions[--s->count];
            return 0;
        }
    }
    return E_INVALID;
}

/* PSL1GHT sys/spu.h: compact group attribute {nsize, name, type}.
 * Normal groups only; no raw SPU, memory containers or parallel scheduling. */
#define E_AGAIN UINT32_C(0x80010001)
#define E_NO_SUCH UINT32_C(0x80010005)
#define E_TIMEOUT UINT32_C(0x8001000b)
#define E_STATE UINT32_C(0x8001000f)

static PpuSpuGroup *spu_group(PpuSpuGroups *book,uint64_t id){
    if(!id || id>UINT32_MAX)return NULL;
    for(unsigned i=0;i<PPU_SPU_GROUP_CAP;i++)if(book->slots[i].id==(uint32_t)id)return &book->slots[i];
    return NULL;
}

static uint32_t group_attr(PpuState *s,uint64_t ea){
    if(!ea)return 0;
    uint64_t name_and_size,type;
    if((ea&3) || ppu_read(s,ea,8,&name_and_size) || ppu_read(s,ea+8,4,&type))return E_FAULT;
    uint32_t n=(uint32_t)(name_and_size>>32),name=(uint32_t)name_and_size;
    if(type || n>128)return E_INVALID;
    if(n){
        if(!name)return E_FAULT;
        for(unsigned i=0;i<n;i++){
            uint64_t c;
            if(ppu_read(s,(uint64_t)name+i,1,&c))return E_FAULT;
            if(!c)return 0;
        }
        return E_INVALID;
    }
    return 0;
}

/* Opaque kernel image descriptors from the public LV2 image path.
 * This profile handles plain, static, test-owned SPU ELF only. */
enum { IMAGE_SIZE=16, IMAGE_TYPE_KERNEL=1, IMAGE_MAX_BYTES=65536 };
#define E_NO_EXEC UINT32_C(0x80010007)

static void word_be(uint8_t *out,uint32_t v){
    out[0]=(uint8_t)(v>>24);out[1]=(uint8_t)(v>>16);out[2]=(uint8_t)(v>>8);out[3]=(uint8_t)v;
}

static uint32_t image_id(PpuState *s,uint64_t at,uint32_t *id){
    uint64_t head,tail;
    if(!at || (at&3) || ppu_read(s,at,8,&head) || ppu_read(s,at+8,8,&tail))return E_FAULT;
    if((head>>32)!=IMAGE_TYPE_KERNEL || tail)return E_INVALID;
    *id=(uint32_t)head;return 0;
}

static uint32_t find_image(PpuState *s,uint64_t desc,PpuSpuImage **out){
    uint32_t id,err=image_id(s,desc,&id);
    if(err)return err;
    for(unsigned i=0;i<PPU_SPU_IMAGES_MAX;i++){
        PpuSpuImage *image=&s->spu_groups.images[i];
        if(image->open && image->id==id){*out=image;return 0;}
    }
    return E_NO_SUCH;
}

static void collect_image(PpuSpuImage *im){
    if(!im->open && !im->refs){free(im->elf);*im=(PpuSpuImage){0};}
}

static uint32_t spu_image_call(PpuState *s,const CellFs *files){
    const uint64_t op=s->r[11],desc=s->r[3];
    PpuSpuImage *im=NULL;
    if(op==156){
        if(!desc || (desc&3) || !ppu_writable(s,desc,8) || !ppu_writable(s,desc+8,8))return E_FAULT;
        const CellAsset *asset=NULL;
        uint32_t err=cell_fs_view(s,files,s->r[4],&asset);
        if(err)return err;
        SpuElfLayout info;
        if(asset->length>IMAGE_MAX_BYTES || spu_elf_inspect(asset->bytes,asset->length,&info)!=SPU_ELF_OK ||
           info.notes || !info.public_segments || info.public_segments>32)return E_NO_EXEC;
        PpuSpuGroups *book=&s->spu_groups;
        for(unsigned i=0;i<PPU_SPU_IMAGES_MAX;i++)if(!book->images[i].elf){im=&book->images[i];break;}
        if(!im || book->image_serial==0x00ffffffu)return E_AGAIN;
        uint8_t *snapshot=malloc(asset->length);
        if(!snapshot)return E_NO_MEM;
        memcpy(snapshot,asset->bytes,asset->length);
        uint32_t serial=book->image_serial+1,id=0x05000000u|serial;
        uint8_t descriptor[IMAGE_SIZE]={0};
        word_be(descriptor,IMAGE_TYPE_KERNEL);word_be(descriptor+4,id);
        if(ppu_store_bytes(s,desc,descriptor,sizeof descriptor)!=PPU_OK){free(snapshot);return E_FAULT;}
        *im=(PpuSpuImage){.elf=snapshot,.length=(uint32_t)asset->length,.id=id,.entry=info.entry,
                         .segments=info.public_segments,.open=1};
        book->image_serial=serial;
        return 0;
    }
    uint32_t err=find_image(s,desc,&im);
    if(err)return err;
    if(op==158){im->open=0;collect_image(im);return 0;}
    uint64_t entry=s->r[4],segments=s->r[5];
    if((entry|segments)&3 || !entry || !segments || !ppu_writable(s,entry,4) || !ppu_writable(s,segments,4))return E_FAULT;
    if(entry==segments)return E_INVALID;
    (void)ppu_write(s,entry,4,im->entry);
    (void)ppu_write(s,segments,4,im->segments);
    return 0;
}

static uint32_t thread_name(PpuState *s,uint64_t at){
    if(!at)return 0;
    uint64_t name_and_size,opts;
    if((at&3) || ppu_read(s,at,8,&name_and_size) || ppu_read(s,at+8,4,&opts))return E_FAULT;
    const uint32_t name=(uint32_t)(name_and_size>>32),n=(uint32_t)name_and_size;
    if(opts || n>128)return E_INVALID;
    if(!n)return 0;
    if(!name)return E_FAULT;
    for(unsigned i=0;i<n;i++){
        uint64_t c;
        if(ppu_read(s,(uint64_t)name+i,1,&c))return E_FAULT;
        if(!c)return 0;
    }
    return E_INVALID;
}

static uint32_t spu_thread_prepare(PpuState *s){
    const uint64_t out=s->r[3],index=s->r[5];
    PpuSpuGroup *g=spu_group(&s->spu_groups,s->r[4]);
    if(!g)return E_NO_SUCH;
    if(index>=g->threads)return E_INVALID;
    if(g->ready[index].id)return E_BUSY;
    if(!out || (out&3) || !ppu_writable(s,out,4))return E_FAULT;
    PpuSpuImage *im=NULL;
    uint32_t err=find_image(s,s->r[6],&im);
    if(err)return err;
    err=thread_name(s,s->r[7]);
    if(err)return err;
    uint64_t args=s->r[8];
    if(!args || (args&7))return E_FAULT;
    PpuSpuThread record={.id=((uint32_t)(index+1)<<24)|(g->id&0x00ffffffu),
                        .image=(uint32_t)(im-s->spu_groups.images)+1};
    for(unsigned i=0;i<4;i++)if(ppu_read(s,args+8*i,8,&record.args[i]))return E_FAULT;
    if(ppu_write(s,out,4,record.id)!=PPU_OK)return E_FAULT;
    im->refs++;g->ready[index]=record;
    return 0;
}

/* At most one resident normal group per PPU. Members run serially; only
 * an empty inbound mailbox parks the current worker between syscalls. The
 * counter and shared DMA overlay survive the wait, not just the arguments. */
enum { SPU_GROUP_BUDGET=1024, SPU_THREAD_EXIT=0x102, SPU_GROUP_ALL_EXIT=2 };
typedef struct PpuSpuExecution {
    Spu worker;
    GroupDma dma;
    uint32_t status[PPU_SPU_THREADS_MAX];
    uint32_t mailbox[PPU_SPU_THREADS_MAX][SPU_IN_CAPACITY];
    unsigned mailbox_count[PPU_SPU_THREADS_MAX];
    unsigned active, remaining;
    bool loaded;
} PpuSpuExecution;

static uint32_t finish_group(PpuSpuGroup *g,uint32_t err){
    PpuSpuExecution *x=g->execution;
    if(!err && !group_dma_commit(&x->dma))err=E_FAULT;
    if(!err){
        for(unsigned i=0;i<g->threads;i++){
            g->ready[i].exit_status=x->status[i];
            g->ready[i].exit_ready=1;
        }
        g->awaiting_join=1;
    }
    g->execution=NULL;
    free(x);
    return err;
}

static uint32_t run_group(PpuSpuGroups *book,PpuSpuGroup *g){
    PpuSpuExecution *x=g->execution;
    Spu *worker=&x->worker;
    for(;x->active<g->threads;x->active++,x->loaded=false){
        const unsigned i=x->active;
        if(!x->loaded){
            const PpuSpuThread *thread=&g->ready[i];
            const PpuSpuImage *img=&book->images[thread->image-1];
            if(spu_load_elf(worker,img->elf,img->length)!=SPU_ELF_OK)return finish_group(g,E_NO_EXEC);
            /* r3-r6 receive each 64-bit argument in the preferred doubleword. */
            for(unsigned n=0;n<4;n++){
                worker->reg[3+n][0]=(uint32_t)(thread->args[n]>>32);
                worker->reg[3+n][1]=(uint32_t)thread->args[n];
            }
            for(unsigned n=0;n<x->mailbox_count[i];n++)
                if(!spu_send(worker,x->mailbox[i][n]))return finish_group(g,E_STATE);
            spu_attach_dma_with_list(worker,group_dma_resolve,group_dma_stage_list,&x->dma);
            spu_enable_cooperative_list_resume(worker,true);
            x->remaining=SPU_GROUP_BUDGET;
            x->loaded=true;
        }
        SpuResult r=SPU_CONTINUE;
        while(x->remaining && r==SPU_CONTINUE){
            r=spu_step(worker);
            if(r==SPU_WAIT_INPUT)return 0; /* PC is unchanged; do not spend budget. */
            x->remaining--;
        }
        if(r==SPU_CONTINUE)return finish_group(g,E_TIMEOUT);
        if(r!=SPU_STOPPED || worker->stop_code!=SPU_THREAD_EXIT || spu_has_pending_dma(worker) ||
           !spu_receive(worker,&x->status[i]))return finish_group(g,E_STATE);
    }
    return finish_group(g,0);
}

static uint32_t start_prepared(PpuState *s,PpuSpuGroup *g){
    PpuSpuGroups *book=&s->spu_groups;
    if(g->awaiting_join || group_executing(book))return E_BUSY;
    for(unsigned i=0;i<g->threads;i++)if(!g->ready[i].id || !g->ready[i].image)return E_STATE;
    PpuSpuExecution *x=calloc(1,sizeof *x);
    if(!x)return E_NO_MEM;
    for(unsigned i=0;i<g->threads;i++)g->ready[i].exit_ready=0;
    x->dma.ppu=s;
    g->execution=x;
    return run_group(book,g);
}

static uint32_t write_mailbox(PpuSpuGroups *book,uint64_t id,uint32_t word){
    for(unsigned i=0;i<PPU_SPU_GROUP_CAP;i++){
        PpuSpuGroup *g=&book->slots[i];
        for(unsigned n=0;g->id && n<g->threads;n++){
            if(!id || g->ready[n].id!=id)continue;
            PpuSpuExecution *x=g->execution;
            if(!x || n<x->active)return E_STATE;
            if(n==x->active){
                if(!spu_send(&x->worker,word))return E_AGAIN;
                return run_group(book,g);
            }
            /* A later member's staged mailbox is a bounded FIFO. Unlike
             * hardware overflow (which may lose words), refuse here. */
            unsigned count=x->mailbox_count[n];
            if(count==SPU_IN_CAPACITY)return E_AGAIN;
            x->mailbox[n][count]=word;
            x->mailbox_count[n]=count+1;
            return 0;
        }
    }
    return E_NO_SUCH;
}

static uint32_t join_prepared(PpuState *s,PpuSpuGroup *g,uint64_t cause,uint64_t status){
    if(g->execution)return E_BUSY; /* No second PPE thread can finish a wait. */
    if(!g->awaiting_join)return E_STATE;
    if(!cause || !status || ((cause|status)&3) ||
       !ppu_writable(s,cause,4) || !ppu_writable(s,status,4))return E_FAULT;
    if(cause==status)return E_INVALID;
    (void)ppu_write(s,cause,4,SPU_GROUP_ALL_EXIT);
    (void)ppu_write(s,status,4,0);
    g->awaiting_join=0;
    return 0;
}

static uint32_t exit_status(PpuState *s,uint64_t id,uint64_t out){
    for(unsigned i=0;i<PPU_SPU_GROUP_CAP;i++){
        PpuSpuGroup *g=&s->spu_groups.slots[i];
        for(unsigned n=0;g->id && n<g->threads;n++){
            PpuSpuThread *t=&g->ready[n];
            if(!id || t->id!=id)continue;
            if(!t->exit_ready)return E_STATE;
            if(!out || (out&3) || ppu_write(s,out,4,t->exit_status)!=PPU_OK)return E_FAULT;
            t->exit_ready=0;return 0;
        }
    }
    return E_NO_SUCH;
}

static uint32_t spu_groups_call(PpuState *s){
    PpuSpuGroups *book=&s->spu_groups;
    uint64_t op=s->r[11],first=s->r[3],second=s->r[4];
    if(op==169){
        if(!first || first>PPU_SPU_THREADS_MAX || second)return E_INVALID;
        for(unsigned i=0;i<PPU_SPU_GROUP_CAP;i++)
            if(book->slots[i].id && book->slots[i].threads>first)return E_BUSY;
        book->max_threads=(uint32_t)first;return 0;
    }
    if(op==170){
        uint64_t priority=s->r[5];
        if(!second || second>book->max_threads || priority<16 || priority>255)return E_INVALID;
        if(!first || (first&3) || !ppu_writable(s,first,4))return E_FAULT;
        uint32_t attr_err=group_attr(s,s->r[6]);
        if(attr_err)return attr_err;
        unsigned free_slot=0;
        while(free_slot<PPU_SPU_GROUP_CAP && book->slots[free_slot].id)free_slot++;
        if(free_slot==PPU_SPU_GROUP_CAP || book->serial==0x00ffffffu)return E_AGAIN;
        const uint32_t serial=book->serial+1,id=0x04000000u|serial;
        if(ppu_write(s,first,4,id)!=PPU_OK)return E_FAULT;
        book->serial=serial;
        book->slots[free_slot]=(PpuSpuGroup){.id=id,.threads=(uint32_t)second,.priority=(uint32_t)priority};
        return 0;
    }
    PpuSpuGroup *g=spu_group(book,first);
    if(!g)return E_NO_SUCH;
    if(op==173)return start_prepared(s,g);
    if(op==178)return join_prepared(s,g,second,s->r[5]);
    if(op==171){
        if(g->execution || g->awaiting_join)return E_BUSY;
        for(unsigned i=0;i<g->threads;i++)if(g->ready[i].image){
            PpuSpuImage *im=&book->images[g->ready[i].image-1];
            im->refs--;collect_image(im);
        }
        *g=(PpuSpuGroup){0};return 0;
    }
    if(op==179){
        if(second<16 || second>255)return E_INVALID;
        g->priority=(uint32_t)second;return 0;
    }
    return second && !(second&3) && ppu_write(s,second,4,g->priority)==PPU_OK ? 0 : E_FAULT;
}

int ppu_lv2_dispatch(PpuState *s, void *context) {
    if(!s)return PPU_STATE;
    uint32_t err;
    switch(s->r[11]) {
        case 155: case 156: case 158: err=spu_image_call(s,context);break;
        case 165: err=exit_status(s,s->r[3],s->r[4]);break;
        case 172: err=spu_thread_prepare(s);break;
        case 190: err=write_mailbox(&s->spu_groups,s->r[3],(uint32_t)s->r[4]);break;
        case 169: case 170: case 171: case 173: case 178: case 179: case 180: err=spu_groups_call(s);break;
        case 801: case 802: case 803: case 804: case 805: case 806: case 807:
        case 808: case 809: case 818: err=cell_fs_call(s,context); break;
        case 348: err=allocate(s,s->r[3],s->r[4],s->r[5]); break;
        case 349: err=release(s,s->r[3]); break;
        case 352: {
            uint64_t info=((uint64_t)HEAP_LIMIT<<32)|available(s);
            /* One bounded write for the two consecutive big-endian u32s. */
            err=s->r[3] && ppu_write(s,s->r[3],8,info)==PPU_OK ? 0 : E_FAULT;
            break;
        }
        default: return cell_lv2_call(s->r[11],s->r)==0 ? PPU_OK : PPU_SYSCALL;
    }
    /* LV2 error_code is signed 32-bit; failure is a guest result, not a trap. */
    s->r[3]=err ? UINT64_C(0xffffffff00000000)|err : 0;
    return PPU_OK;
}
