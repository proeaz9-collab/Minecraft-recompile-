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

static void entry_type_is(PpuState *p,uint32_t a,const char *name,unsigned type){
    const size_t len=name ? strlen(name) : 0;
    assert(load(p,a,1)==type && load(p,a+1,1)==len);
    for(unsigned i=0;i<256;i++)
        assert(load(p,a+2+i,1)==(i<len ? (uint8_t)name[i] : 0));
}
static void entry_is(PpuState *p,uint32_t a,const char *name){
    entry_type_is(p,a,name,name ? 2u : 0u);
}

static void nested_directory(void){
    CellFs fs={0};PpuState p={0};
    static const uint8_t contents[]={0x43,0x7e,0x19};
    static const char index[]="/app_home/packs/ui/index.bin";
    assert(cell_fs_mount(&fs,index,contents,sizeof contents));
    assert(cell_fs_mount(&fs,"/app_home/root.bin",NULL,0));
    assert(cell_fs_mount(&fs,"/app_home/packshot/item",NULL,0));
    assert(cell_fs_mount(&fs,"/app_home/packs/fonts/body.raw",NULL,0));
    assert(cell_fs_mount(&fs,"/app_home/packs/ui/colors.bin",NULL,0));
    assert(!cell_fs_mount(&fs,"/app_home/packs",NULL,0));
    assert(!cell_fs_mount(&fs,"/app_home/packs/ui/index.bin/child",NULL,0));
    assert(!cell_fs_mount(&fs,"/app_home/packs//bad",NULL,0));
    assert(!cell_fs_mount(&fs,"/app_home/packs/../bad",NULL,0));
    assert(!cell_fs_mount(&fs,"/app_home/packs/./bad",NULL,0));
    assert(!cell_fs_mount(&fs,"/app_home/packs/bad/",NULL,0));
    assert(ppu_map(&p,0x6000,0x1000,PPU_R|PPU_W,NULL,0)==PPU_OK);
    const uint32_t path=0x6000, fd=0x6100, count=0x6110, entry=0x6200, stat=0x6400;
    const char root[]="/app_home", packs[]="/app_home/packs", ui[]="/app_home/packs/ui/";
    assert(ppu_store_bytes(&p,path,root,sizeof root)==PPU_OK);
    assert(invoke(&p,&fs,805,path,fd,0,0)==0);
    const uint64_t top=load(&p,fd,4);
    assert(invoke(&p,&fs,806,top,entry,count,0)==0 && load(&p,count,8)==258);
    entry_type_is(&p,entry,"packs",1);
    assert(invoke(&p,&fs,806,top,entry,count,0)==0);
    entry_is(&p,entry,"root.bin");
    assert(invoke(&p,&fs,806,top,entry,count,0)==0);
    entry_type_is(&p,entry,"packshot",1);
    assert(invoke(&p,&fs,806,top,entry,count,0)==0 && load(&p,count,8)==0);
    assert(ppu_store_bytes(&p,path,packs,sizeof packs)==PPU_OK);
    assert(invoke(&p,&fs,805,path,fd,0,0)==0);
    const uint64_t parent=load(&p,fd,4);
    assert(invoke(&p,&fs,806,parent,entry,count,0)==0);
    entry_type_is(&p,entry,"ui",1);
    assert(invoke(&p,&fs,806,parent,entry,count,0)==0);
    entry_type_is(&p,entry,"fonts",1);
    assert(invoke(&p,&fs,806,parent,entry,count,0)==0 && load(&p,count,8)==0);
    assert(ppu_store_bytes(&p,path,ui,sizeof ui)==PPU_OK);
    assert(invoke(&p,&fs,808,path,stat,0,0)==0 && load(&p,stat,4)==040555);
    assert(invoke(&p,&fs,801,path,0,fd,0)==0x80010012);
    assert(invoke(&p,&fs,805,path,fd,0,0)==0);
    const uint64_t child=load(&p,fd,4);
    assert(invoke(&p,&fs,809,child,stat,0,0)==0 && load(&p,stat,4)==040555);
    assert(invoke(&p,&fs,806,child,entry,count,0)==0 && load(&p,count,8)==258);
    entry_is(&p,entry,"index.bin");
    assert(invoke(&p,&fs,806,child,entry,count,0)==0 && load(&p,count,8)==258);
    entry_is(&p,entry,"colors.bin");
    assert(invoke(&p,&fs,806,child,entry,count,0)==0 && load(&p,count,8)==0);
    assert(ppu_store_bytes(&p,path,index,sizeof index)==PPU_OK);
    assert(invoke(&p,&fs,808,path,stat,0,0)==0 && load(&p,stat+36,8)==sizeof contents);
    assert(invoke(&p,&fs,801,path,0,fd,0)==0);
    assert(invoke(&p,&fs,802,load(&p,fd,4),entry,3,count)==0 && load(&p,count,8)==3);
    assert(load(&p,entry,2)==0x437e && load(&p,entry+2,1)==0x19);
    const struct {const char *name;uint32_t error;} bad[]={
        {"/app_home/pack",0x80010006}, {"/app_home/packs/ui/missing",0x80010006},
        {"/app_home/packs//ui",0x80010006}, {"/app_home/packs/ui/../fonts",0x80010006},
        {"/app_home/packs/ui//",0x80010006}, {"/app_home/packs/UI",0x80010006},
        {"/app_home/packs/ui/index.bin/",0x8001002e},
        {"/app_home/packs/ui/index.bin/inner",0x8001002e}
    };
    assert(ppu_write(&p,fd,4,0xfeed8b77)==PPU_OK);
    assert(ppu_write(&p,stat,8,UINT64_C(0x1234567899aa1122))==PPU_OK);
    for(unsigned i=0;i<sizeof bad/sizeof *bad;i++){
        assert(ppu_store_bytes(&p,path,bad[i].name,strlen(bad[i].name)+1)==PPU_OK);
        assert(invoke(&p,&fs,808,path,stat,0,0)==bad[i].error);
        assert(invoke(&p,&fs,805,path,fd,0,0)==bad[i].error);
        assert(load(&p,fd,4)==0xfeed8b77 && load(&p,stat,8)==UINT64_C(0x1234567899aa1122));
    }
    ppu_drop(&p);
}

static void test_directory(void){
    CellFs fs={0};PpuState p={0};
    const char root[]="/app_home",slash[]="/app_home/",file[]="/app_home/tile.raw",
               slashdot[]="/app_home/.",meta[]="/app_home/index.bin";
    const uint8_t pixel=0x53;
    assert(cell_fs_mount(&fs,file,&pixel,sizeof pixel));
    assert(cell_fs_mount(&fs,meta,NULL,0));
    assert(ppu_map(&p,0x3000,0x800,PPU_R|PPU_W,NULL,0)==PPU_OK);
    assert(ppu_map(&p,0x4800,258,PPU_R,NULL,0)==PPU_OK);
    const uint32_t a=0x3000,b=0x3020,c=0x3040,d=0x3060,fd=0x3100,count=0x3140,out=0x3204,st=0x3500;
    assert(ppu_store_bytes(&p,a,root,sizeof root)==PPU_OK);
    assert(ppu_store_bytes(&p,b,slash,sizeof slash)==PPU_OK);
    assert(ppu_store_bytes(&p,c,file,sizeof file)==PPU_OK);
    assert(ppu_store_bytes(&p,d,slashdot,sizeof slashdot)==PPU_OK);
    assert(ppu_write(&p,fd,4,0xdeadbeef)==PPU_OK);
    assert(invoke(&p,&fs,805,c,fd,0,0)==0x8001002e);
    assert(invoke(&p,&fs,805,d,fd,0,0)==0x80010006 && load(&p,fd,4)==0xdeadbeef);
    assert(invoke(&p,&fs,805,a,fd,0,0)==0);
    const uint64_t root1=load(&p,fd,4);
    assert(invoke(&p,&fs,805,b,fd,0,0)==0);
    const uint64_t root2=load(&p,fd,4);
    assert(root1!=root2);
    assert(invoke(&p,&fs,801,c,0,fd,0)==0);
    const uint64_t regular=load(&p,fd,4);
    assert(regular!=root1 && regular!=root2);
    assert(invoke(&p,&fs,808,a,st,0,0)==0 && load(&p,st,4)==040555);
    assert(invoke(&p,&fs,809,root1,st,0,0)==0 && load(&p,st,4)==040555);
    assert(invoke(&p,&fs,804,root1,0,0,0)==0x8001002a);
    assert(invoke(&p,&fs,806,regular,out,count,0)==0x8001002a);
    assert(invoke(&p,&fs,807,regular,0,0,0)==0x8001002a);
    assert(invoke(&p,&fs,818,root1,0,1,count)==0x8001002a);
    assert(ppu_write(&p,out-4,4,0x11223344)==PPU_OK && ppu_write(&p,out+258,4,0x55667788)==PPU_OK);
    assert(ppu_write(&p,out,4,0xab324156)==PPU_OK && ppu_write(&p,count,8,0x7965)==PPU_OK);
    assert(ppu_load_reserve(&p,out,4,&p.r[31])==PPU_OK && p.reservation_width==4);
    assert(invoke(&p,&fs,806,root1,out,0x4800,0)==0x8001000d);
    assert(invoke(&p,&fs,806,root1,out,out+4,0)==0x8001000d);
    assert(load(&p,out,4)==0xab324156 && p.reservation_width==4);
    assert(invoke(&p,&fs,806,root1,0x4800,count,0)==0x8001000d);
    assert(invoke(&p,&fs,806,root1,0x3700,count,0)==0x8001000d && load(&p,count,8)==0x7965);
    assert(invoke(&p,&fs,806,root1,out,count,0)==0 && load(&p,count,8)==258);
    entry_is(&p,out,"tile.raw");
    assert(load(&p,out-4,4)==0x11223344 && load(&p,out+258,4)==0x55667788);
    assert(invoke(&p,&fs,806,root1,out,count,0)==0 && load(&p,count,8)==258);
    entry_is(&p,out,"index.bin");
    for(unsigned i=0;i<2;i++){
        assert(invoke(&p,&fs,806,root1,out,count,0)==0 && load(&p,count,8)==0);
        entry_is(&p,out,NULL);
    }
    assert(invoke(&p,&fs,806,root2,out,count,0)==0 && load(&p,count,8)==258);
    entry_is(&p,out,"tile.raw");
    assert(invoke(&p,&fs,802,regular,out,1,count)==0 && load(&p,count,8)==1 && load(&p,out,1)==pixel);
    for(unsigned i=3;i<CELL_FS_FDS;i++)assert(invoke(&p,&fs,805,b,fd,0,0)==0);
    assert(invoke(&p,&fs,805,a,fd,0,0)==0x8001002c);
    assert(invoke(&p,&fs,807,root1,0,0,0)==0 && invoke(&p,&fs,807,root1,0,0,0)==0x8001002a);
    cell_fs_close_all(&fs);
    assert(invoke(&p,&fs,806,root2,out,count,0)==0x8001002a);
    assert(invoke(&p,&fs,805,a,fd,0,0)==0 && invoke(&p,&fs,806,load(&p,fd,4),out,count,0)==0);
    entry_is(&p,out,"tile.raw");
    CellFs empty={0};
    assert(invoke(&p,&empty,805,b,fd,0,0)==0 && invoke(&p,&empty,806,load(&p,fd,4),out,count,0)==0);
    assert(load(&p,count,8)==0);
    entry_is(&p,out,NULL);
    ppu_drop(&p);
}

int main(void) {
    test_directory();
    nested_directory();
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
    ppu_drop(&p);puts("read-only asset FS: nested virtual directories, path edges, stat/fstat, independent descriptors, seek and reset passed");
}
