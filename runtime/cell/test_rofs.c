#include "rofs.h"
#include "ppu_lv2.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static uint32_t invoke(PpuState *p,CellFs *fs,uint64_t n,uint64_t a,uint64_t b,uint64_t c,uint64_t d) {
    p->r[11]=n;p->r[3]=a;p->r[4]=b;p->r[5]=c;p->r[6]=d;p->r[7]=p->r[8]=0;
    assert(ppu_lv2_dispatch(p,fs)==PPU_OK);
    assert(!p->r[3] || (p->r[3]>>32)==UINT32_MAX);
    return (uint32_t)p->r[3];
}
static uint64_t load(PpuState *p,uint32_t a,unsigned n) {
    uint64_t v=0; assert(ppu_read(p,a,n,&v)==PPU_OK);return v;
}
int main(void) {
    CellFs fs={0}; PpuState p={0};
    static uint8_t asset[65540];
    for(size_t i=0;i<sizeof asset;i++)asset[i]=(uint8_t)(0x5a+i);
    const char path[]="/app_home/demo.dat";
    assert(!cell_fs_mount(&fs,"/app_home/../escape",asset,4));
    assert(!cell_fs_mount(&fs,"/app_home/..",asset,4));
    assert(!cell_fs_mount(&fs,"/outside",asset,4));
    assert(cell_fs_mount(&fs,path,asset,sizeof asset));
    assert(!cell_fs_mount(&fs,path,asset,4));
    const char empty[]="/app_home/empty.dat";
    assert(cell_fs_mount(&fs,empty,NULL,0));
    assert(ppu_map(&p,0x2000,256,PPU_R|PPU_W,(const uint8_t*)path,sizeof path)==0);
    assert(ppu_map(&p,0x8000,65536,PPU_R|PPU_W,NULL,0)==0);
    assert(ppu_map(&p,0x20000,64,PPU_R,NULL,0)==0);
    const uint32_t slot=0x2040,nr=0x2048,buf=0x8000,st=0x2064;
    const uint32_t no=0x80010006,ro=0x80010026,bad=0x8001002a,fault=0x8001000d,arg=0x80010002;
    uint8_t sentinel[60],path_info[52];
    memset(sentinel,0xa5,sizeof sentinel);
    assert(ppu_store_bytes(&p,st-4,sentinel,sizeof sentinel)==PPU_OK);
    assert(invoke(&p,&fs,808,0x2000,st,0,0)==0);
    assert(load(&p,st-4,4)==0xa5a5a5a5u && load(&p,st+52,4)==0xa5a5a5a5u);
    assert(load(&p,st,4)==0100444 && load(&p,st+36,8)==sizeof asset);
    for(unsigned i=0;i<sizeof path_info;i++)path_info[i]=(uint8_t)load(&p,st+i,1);
    assert(ppu_store_bytes(&p,0x20b0,empty,sizeof empty)==PPU_OK);
    assert(invoke(&p,&fs,808,0x20b0,st,0,0)==0 && load(&p,st+36,8)==0);
    for(unsigned i=0;i<CELL_FS_FDS;i++)assert(!fs.fd[i].asset);
    assert(invoke(&p,&fs,808,0x2000,0x20000,0,0)==fault && load(&p,0x20000,8)==0);
    assert(ppu_store_bytes(&p,st,sentinel,52)==PPU_OK);
    assert(ppu_load_reserve(&p,st,4,&p.r[31])==PPU_OK && p.reservation_width==4);
    assert(invoke(&p,NULL,808,0x2000,st,0,0)==no);
    assert(invoke(&p,&fs,808,0,st,0,0)==fault);
    assert(invoke(&p,&fs,808,UINT64_C(0x100002000),st,0,0)==fault);
    assert(ppu_store_bytes(&p,0x20fc,"name",4)==PPU_OK);
    assert(invoke(&p,&fs,808,0x20fc,st,0,0)==fault);
    char too_long[128];
    memset(too_long,'x',sizeof too_long);
    assert(ppu_store_bytes(&p,buf,too_long,sizeof too_long)==PPU_OK);
    assert(invoke(&p,&fs,808,buf,st,0,0)==0x80010034);
    assert(p.reservation_width==4);
    for(unsigned i=0;i<52;i+=4)assert(load(&p,st+i,4)==0xa5a5a5a5u);
    assert(invoke(&p,&fs,801,0x2000,2,slot,0)==ro);
    assert(invoke(&p,&fs,801,0x2000,0,0x20000,0)==fault);
    assert(invoke(&p,NULL,801,0x2000,0,slot,0)==no);
    assert(invoke(&p,&fs,801,0x2000,0,slot,0)==0);
    uint64_t one=load(&p,slot,4);
    assert(invoke(&p,&fs,801,0x2000,0,slot,0)==0);
    uint64_t two=load(&p,slot,4);
    assert(one!=two);
    assert(invoke(&p,&fs,802,one,buf,2,nr)==0);
    assert(load(&p,nr,8)==2 && load(&p,buf,2)==0x5a5b);
    assert(ppu_store_bytes(&p,st-4,sentinel,sizeof sentinel)==PPU_OK);
    assert(invoke(&p,&fs,809,one,st,0,0)==0);
    for(unsigned i=0;i<sizeof path_info;i++)assert(load(&p,st+i,1)==path_info[i]);
    assert(load(&p,st-4,4)==0xa5a5a5a5u && load(&p,st+52,4)==0xa5a5a5a5u);
    assert(load(&p,st,4)==0100444 && load(&p,st+4,8)==0);
    for(unsigned at=12;at<36;at+=8)assert(load(&p,st+at,8)==0);
    assert(load(&p,st+36,8)==sizeof asset && load(&p,st+44,8)==4096);
    assert(invoke(&p,&fs,818,one,0,1,nr)==0 && load(&p,nr,8)==2);
    assert(invoke(&p,&fs,809,one,0,0,0)==fault);
    assert(invoke(&p,&fs,809,one,0x20000,0,0)==fault && load(&p,0x20000,8)==0);
    assert(ppu_store_bytes(&p,0x20d0,sentinel,48)==PPU_OK);
    assert(ppu_load_reserve(&p,0x20d0,4,&p.r[31])==PPU_OK && p.reservation_width==4);
    assert(invoke(&p,&fs,809,one,0x20d0,0,0)==fault);
    assert(p.reservation_width==4);
    for(unsigned at=0x20d0;at<0x2100;at+=8)assert(load(&p,at,8)==UINT64_C(0xa5a5a5a5a5a5a5a5));
    assert(invoke(&p,&fs,818,one,0,1,nr)==0 && load(&p,nr,8)==2);
    assert(invoke(&p,&fs,802,one,0x20000,8,nr)==fault && load(&p,nr,8)==0);
    assert(invoke(&p,&fs,802,one,buf,8,0x20000)==fault);
    /* Valid first two bytes, invalid rest: no partial write or offset advance. */
    assert(ppu_write(&p,0x17ffe,2,0xface)==0);
    assert(invoke(&p,&fs,802,one,0x17ffe,4,nr)==fault && load(&p,0x17ffe,2)==0xface);
    assert(invoke(&p,&fs,802,one,buf,2,nr)==0 && load(&p,buf,2)==0x5c5d);
    assert(ppu_load_reserve(&p,buf,4,&p.r[31])==0 && p.reservation_width==4);
    assert(invoke(&p,&fs,802,two,buf,UINT64_MAX,nr)==0 && load(&p,nr,8)==65536);
    assert(load(&p,buf,2)==0x5a5b && !p.reservation_width);
    assert(invoke(&p,&fs,802,two,buf,8,nr)==0 && load(&p,nr,8)==4);
    assert(invoke(&p,&fs,802,two,buf,8,nr)==0 && load(&p,nr,8)==0);
    assert(invoke(&p,&fs,818,two,UINT64_MAX-1,2,nr)==0 && load(&p,nr,8)==sizeof asset-2);
    assert(invoke(&p,&fs,802,two,buf,8,nr)==0 && load(&p,nr,8)==2 && load(&p,buf,2)==0x5c5d);
    assert(invoke(&p,&fs,818,one,0,1,nr)==0 && load(&p,nr,8)==4); /* handles are independent */
    assert(invoke(&p,&fs,818,one,0,3,nr)==arg && load(&p,nr,8)==4);
    assert(invoke(&p,&fs,818,one,UINT64_MAX,0,nr)==arg && load(&p,nr,8)==4);
    assert(invoke(&p,&fs,818,one,UINT64_C(0x8000000000000000),2,nr)==arg && load(&p,nr,8)==4);
    assert(invoke(&p,&fs,818,one,5,0,0)==fault && load(&p,nr,8)==4);
    assert(invoke(&p,&fs,818,one,5,0,0x20000)==fault);
    assert(ppu_write(&p,0x20fc,4,0xdecafbad)==0);
    assert(invoke(&p,&fs,818,one,5,0,0x20fc)==fault && load(&p,0x20fc,4)==0xdecafbad);
    assert(invoke(&p,&fs,818,one,0,1,nr)==0 && load(&p,nr,8)==4);
    assert(invoke(&p,&fs,818,two,INT64_MAX,0,nr)==0 && load(&p,nr,8)==INT64_MAX);
    assert(invoke(&p,&fs,818,two,1,1,nr)==arg && load(&p,nr,8)==INT64_MAX);
    assert(invoke(&p,&fs,818,two,1,2,nr)==0 && load(&p,nr,8)==sizeof asset+1);
    assert(invoke(&p,&fs,802,two,buf,8,nr)==0 && load(&p,nr,8)==0 && load(&p,buf,2)==0x5c5d);
    assert(invoke(&p,&fs,818,two,0,0,nr)==0 && load(&p,nr,8)==0);
    assert(invoke(&p,&fs,802,two,buf,1,nr)==0 && load(&p,nr,8)==1 && load(&p,buf,1)==0x5a);
    assert(invoke(&p,&fs,804,two,0,0,0)==0 && invoke(&p,&fs,804,two,0,0,0)==bad);
    assert(ppu_store_bytes(&p,st,sentinel,52)==PPU_OK);
    assert(invoke(&p,&fs,809,two,st,0,0)==bad);
    for(unsigned at=0;at<52;at+=4)assert(load(&p,st+at,4)==0xa5a5a5a5u);
    assert(invoke(&p,&fs,818,two,0,1,nr)==bad && load(&p,nr,8)==1);
    assert(invoke(&p,&fs,802,two,buf,1,nr)==bad && load(&p,nr,8)==0);
    for(unsigned i=1;i<CELL_FS_FDS;i++)assert(invoke(&p,&fs,801,0x2000,0,slot,0)==0);
    assert(invoke(&p,&fs,801,0x2000,0,slot,0)==0x8001002c);
    assert(invoke(&p,&fs,808,0x2000,st,0,0)==0 && load(&p,st+36,8)==sizeof asset);
    assert(invoke(&p,&fs,818,one,0,1,nr)==0 && load(&p,nr,8)==4);
    assert(invoke(&p,&fs,801,0x2000,0,slot,0)==0x8001002c); /* no descriptor displaced */
    cell_fs_close_all(&fs);
    assert(invoke(&p,&fs,802,one,buf,1,nr)==bad);
    const char escape[]="/app_home/../demo.dat";
    assert(ppu_store_bytes(&p,0x2000,escape,sizeof escape)==0);
    assert(invoke(&p,&fs,801,0x2000,0,slot,0)==no);
    assert(ppu_store_bytes(&p,st,sentinel,52)==PPU_OK);
    assert(invoke(&p,&fs,808,0x2000,st,0,0)==no);
    for(unsigned i=0;i<52;i+=4)assert(load(&p,st+i,4)==0xa5a5a5a5u);
    ppu_drop(&p);puts("read-only asset FS: path stat/fstat, independent descriptors, seek, bounds, short reads and reset passed");
}
