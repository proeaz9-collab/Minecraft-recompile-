#include "GuestBridge.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static void write_frame(FILE *out,const HBScanout *image) {
    for(unsigned i=0;i<HB_SCAN_W*HB_SCAN_H;i++){
        uint32_t v=image->argb[i];
        for(unsigned j=4;j;j--)assert(fputc((int)((v>>(8*(j-1)))&255u),out)!=EOF);
    }
}
static void released(const HBGuestMachine *m) {
    for(unsigned i=0;i<CELL_FS_FDS;i++)assert(!m->files.fd[i].asset);
}
static void negative(const uint8_t *sample,size_t size,uint64_t want) {
    HBGuestMachine m={0};HBGuestEffects e={0};uint64_t result=99;
    if(sample) assert(cell_fs_mount(&m.files,"/app_home/numeric.bin",sample,size));
    int rc=hb_machine_frame(&m,50000,0,&result,&e);
    if(rc || result!=want)fprintf(stderr,"negative numeric frame: rc=%d exit=%llu want=%llu\n",rc,(unsigned long long)result,(unsigned long long)want);
    assert(rc==PPU_OK && result==want && !e.scanout.valid && !m.queue.flips && !m.queue.gcm);
    released(&m);hb_machine_reset(&m);
}
int main(int argc,char **argv) {
    assert(argc==3);
    uint8_t resource[32],bad[32];
    FILE *input=fopen(argv[1],"rb");assert(input);
    assert(fread(resource,1,sizeof resource,input)==sizeof resource);
    assert(fgetc(input)==EOF && fclose(input)==0);
    FILE *out=fopen(argv[2],"wb");assert(out);

    HBGuestMachine m={0};HBGuestEffects e={0};uint64_t result=99;
    assert(cell_fs_mount(&m.files,"/app_home/numeric.bin",resource,sizeof resource));
    for(unsigned frame=0;frame<2;frame++){
        int rc=hb_machine_frame(&m,50000,0,&result,&e);
        if(rc || !e.scanout.valid)fprintf(stderr,"numeric frame %u: rc=%d exit=%llu\n",frame,rc,(unsigned long long)result);
        assert(rc==PPU_OK && result==0 && e.scanout.valid && m.guest.opened);
        assert(m.queue.gcm && m.queue.flips==frame+1u && e.scanout.id==(frame==0?2:5));
        assert(m.queue.slots[e.scanout.id].pitch==(frame==0?64:128));
        write_frame(out,&e.scanout);released(&m);
    }
    assert(hb_machine_frame(&m,50000,0,&result,&e)==PPU_OK && result==42 && !e.scanout.valid);
    assert(!m.guest.opened && fclose(out)==0);
    hb_machine_reset(&m);

    negative(NULL,0,2);
    negative(resource,sizeof resource-1,3);
    memcpy(bad,resource,sizeof bad);
    memset(bad+4,0,4); /* zero divisor must exit before GCM bootstraps */
    negative(bad,sizeof bad,4);
    memcpy(bad,resource,sizeof bad);
    bad[8]=0x40;bad[9]=0;bad[10]=0;bad[11]=0; /* wrong single-precision calibration */
    negative(bad,sizeof bad,4);
    return 0;
}
