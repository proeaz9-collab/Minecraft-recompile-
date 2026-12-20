#include "ppu_pad.h"

#define PAD_ALREADY UINT32_C(0x80121103)
#define PAD_UNINITIALIZED UINT32_C(0x80121104)

void hb_ppu_pad_snapshot(HbPadService *service,const HbPadSample *sample){
    if(!service || !service->max_ports || service->connected==(sample!=NULL))return;
    service->connected=sample!=NULL;
    service->assignment_changed=true;
    service->port0=(HbPadPort){0}; /* Never reuse held state after unplug. */
}

static uint32_t pad_info(PpuState *s,HbPadService *service,uint64_t address){
    if(!service->max_ports)return PAD_UNINITIALIZED;
    if(!address || (address&3))return HB_PAD_INVALID;
    uint8_t info[HB_PAD_INFO2_BYTES]={0};
    /* All words are big-endian. Headers occupy 12 bytes, followed by
     * seven status/settings/capability/type entries per array. */
    info[3]=(uint8_t)(service->max_ports<HB_PAD_INFO_PORTS ? service->max_ports : HB_PAD_INFO_PORTS);
    info[7]=service->connected;
    info[15]=(uint8_t)(service->connected | (service->assignment_changed ? 2 : 0));
    /* Standard type 0; advertise no optional capabilities. */
    if(ppu_store_bytes(s,address,info,sizeof info)!=PPU_OK)return HB_PAD_INVALID;
    service->assignment_changed=false;
    return 0;
}


int hb_ppu_pad_call(PpuState *s,HbPadService *service,const HbPadSample *sample) {
    if(!s || !service) return PPU_STATE;
    hb_ppu_pad_snapshot(service,sample);
    uint32_t err=0;
    uint32_t value=(uint32_t)s->r[3];
    switch(s->r[11]) {
    case HB_IO_PAD_INIT:
        if(service->max_ports) err=PAD_ALREADY;
        else if(!value || value>127) err=HB_PAD_INVALID;
        else {
            *service=(HbPadService){.max_ports=value};
            hb_ppu_pad_snapshot(service,sample);
        }
        break;
    case HB_IO_PAD_END:
        if(!service->max_ports) err=PAD_UNINITIALIZED;
        else *service=(HbPadService){0};
        break;
    case HB_IO_PAD_INFO2:
        err=pad_info(s,service,s->r[3]);
        break;
    case HB_IO_PAD_READ: {
        uint64_t address=s->r[4];
        if(!service->max_ports) err=PAD_UNINITIALIZED;
        else if(value>=127 || !address || (address&3) || address>UINT32_MAX) err=HB_PAD_INVALID;
        else if(value>=service->max_ports || value!=0) err=HB_PAD_NO_DEVICE;
        else {
            uint8_t bytes[HB_PAD_RECORD_BYTES];
            HbPadPort next=service->port0;
            err=hb_cell_pad_poll(&next,sample,bytes,sizeof bytes);
            /* No-change writes only len. An invalid guest mapping cannot
             * partially write a report or consume the next changed sample. */
            if(!err && ppu_store_bytes(s,address,bytes,bytes[3] ? sizeof bytes : 4)!=PPU_OK)
                err=HB_PAD_INVALID;
            else service->port0=next;
        }
        break;
    }
    default: return PPU_SYSCALL;
    }
    s->r[3]=err ? UINT64_C(0xffffffff00000000)|err : 0;
    return PPU_OK;
}
