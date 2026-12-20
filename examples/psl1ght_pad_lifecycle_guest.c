/* Original homebrew: poll four public sys_io imports across host frames. */
typedef unsigned u32;
typedef unsigned short u16;
typedef unsigned long u64;
typedef struct {u32 max,connected,info,status[7],setting[7],capability[7],type[7];} PadInfo;
typedef struct {int len;u16 buttons[64];} PadData;
_Static_assert(sizeof(PadInfo)==124 && __builtin_offsetof(PadInfo,type)==96,"unexpected PadInfo2 ABI");
_Static_assert(sizeof(PadData)==132 && __builtin_offsetof(PadData,buttons)==4,"unexpected PadData ABI");
extern int ioPadInit(u32);
extern int ioPadGetInfo2(PadInfo *);
extern int ioPadGetData(u32,PadData *);
extern int ioPadEnd(void);

#define PAD_INVALID 0x80121102u
#define PAD_UNINITIALIZED 0x80121104u
#define PAD_NO_DEVICE 0x80121107u
#define GUARD 0x9ab53d87u

/* Only the test pacing is project-local. Button and connection state above
 * come exclusively from the public PS3 sys_io exports. */
static void present(u64 value){
    register u64 r3 __asm__("r3")=value;
    register u64 r11 __asm__("r11")=0x4845;
    __asm__ volatile("sc" : "+r"(r3),"+r"(r11) : : "r0","r4","r5","r6","r7","r8","r9","r10","r12","ctr","lr","cr0","memory");
}

static int valid_info(const PadInfo *p){
    if(p->max!=7 || p->connected!=(p->status[0]&1) || p->info || p->status[0]>3)return 0;
    for(unsigned i=0;i<7;i++)
        if((i && p->status[i]) || p->setting[i] || p->capability[i] || p->type[i])return 0;
    return 1;
}

unsigned long _initialize(void){
    struct {u32 before;PadInfo info;u32 after;} box;
    box.before=box.after=GUARD;
    if((u32)ioPadGetInfo2(&box.info)!=PAD_UNINITIALIZED || ioPadInit(127))return 10;
    u32 d1=0,d2=0,rx=128,ry=128,lx=128,ly=128;
    for(unsigned step=0;step<9;step++){
        for(unsigned i=0;i<7;i++){
            box.info.status[i]=box.info.setting[i]=box.info.capability[i]=box.info.type[i]=GUARD;
        }
        if((u32)ioPadGetInfo2((PadInfo *)(u64)0xd1000000u)!=PAD_INVALID ||
           ioPadGetInfo2(&box.info) || !valid_info(&box.info) ||
           box.before!=GUARD || box.after!=GUARD)return 11;
        const u32 flags=box.info.status[0],connected=flags&1;
        if(ioPadGetInfo2(&box.info) || !valid_info(&box.info) || box.info.status[0]!=connected)return 12;
        PadData data;
        data.len=77;
        for(unsigned i=0;i<64;i++)data.buttons[i]=0x9ab5;
        const u32 rc=(u32)ioPadGetData(0,&data);
        u32 length=0;
        if(!connected){
            if(rc!=PAD_NO_DEVICE || data.len!=77)return 13;
            d1=d2=0;rx=ry=lx=ly=128;
        }else{
            if(rc || (data.len!=0 && data.len!=8))return 14;
            length=(u32)data.len;
            if(length){
                if(data.buttons[0] || data.buttons[1]!=0x74)return 15;
                d1=data.buttons[2];d2=data.buttons[3];
                rx=data.buttons[4];ry=data.buttons[5];lx=data.buttons[6];ly=data.buttons[7];
            }
        }
        if(!length){
            for(unsigned i=0;i<64;i++)if(data.buttons[i]!=0x9ab5)return 16;
        }else{
            for(unsigned i=8;i<64;i++)if(data.buttons[i])return 17;
        }
        present(((u64)flags<<56)|((u64)length<<48)|((u64)d1<<40)|((u64)d2<<32)|
                ((u64)rx<<24)|((u64)ry<<16)|((u64)lx<<8)|ly);
    }
    if(ioPadEnd() || (u32)ioPadGetInfo2(&box.info)!=PAD_UNINITIALIZED)return 18;
    return 42;
}
