/* Original interactive PPU soundboard: only public CellPad, CellAudio and
 * GCM calls. Video is guest-written; the host never picks a tone or pixel. */
typedef unsigned u32;
typedef unsigned short u16;
typedef unsigned long u64;
typedef struct {u32 max,connected,info,status[7],setting[7],caps[7],type[7];} PadInfo;
typedef struct {int len;u16 buttons[64];} PadData;
typedef struct {u64 channels,blocks,attr;float level;} AudioParam;
_Static_assert(sizeof(PadInfo)==124 && sizeof(PadData)==132 && sizeof(AudioParam)==32,"public ABI layout");
extern int ioPadInit(u32);
extern int ioPadGetInfo2(PadInfo *);
extern int ioPadGetData(u32,PadData *);
extern int ioPadEnd(void);
extern int audioInit(void);
extern int audioPortOpen(AudioParam *,u32 *);
extern int audioPortStart(u32);
extern int audioAddData(u32,float *,u32,float);
extern int audioPortStop(u32);
extern int audioPortClose(u32);
extern int audioQuit(void);
extern int gcmInitBodyEx(u32 *,u32,u32,const void *);
extern int gcmGetConfiguration(u32 *);
extern int gcmAddressToOffset(const void *,u32 *);
extern int gcmSetDisplayBuffer(unsigned char,u32,u32,u32,u32);
extern int gcmSetFlip(void *,unsigned char);

static _Alignas(1048576) u32 io[1048576/4];
static float pcm[512];
enum { CROSS=0x40, SQUARE=0x80 };

static int cue(u32 port,unsigned left){
    for(unsigned i=0;i<256;i++){
        const float sign=(i & (left?16u:32u)) ? -1.0f : 1.0f;
        pcm[2*i]=sign*(left?0.5f:-0.125f);
        pcm[2*i+1]=sign*(left?-0.25f:0.5f);
    }
    return audioAddData(port,pcm,256,1.0f);
}

unsigned long _initialize(void){
    u32 ctx,cfg[6],fb_offset,port;
    AudioParam param={2,8,0,1.0f};
    if(ioPadInit(1) || audioInit() || audioPortOpen(&param,&port) || audioPortStart(port))return 10;
    if(gcmInitBodyEx(&ctx,32768,sizeof io,io) || gcmGetConfiguration(cfg) ||
       cfg[2]<8192 || cfg[3]!=sizeof io)return 11;
    volatile u32 *fb=(volatile u32*)(u64)(cfg[0]+4096);
    if(gcmAddressToOffset((const void *)fb,&fb_offset) || fb_offset!=4096 ||
       gcmSetDisplayBuffer(4,fb_offset,128,16,9))return 12;
    u32 buttons=0,xpos=128,was_down=0,armed=0;
    for(;;){
        PadInfo info;
        PadData report;
        if(ioPadGetInfo2(&info))return 13;
        const unsigned connected=info.status[0]&1;
        if(!connected || (info.status[0]&2)){
            buttons=0;xpos=128;was_down=0;armed=0;
        }
        if(connected){
            if(ioPadGetData(0,&report))return 14;
            if(report.len){
                if(report.len!=8)return 15;
                buttons=report.buttons[3];xpos=report.buttons[6];
            }
        }
        if(connected && (buttons&(CROSS|SQUARE))==(CROSS|SQUARE))break;
        const unsigned down=(buttons&CROSS)!=0,left=xpos<128;
        if(connected && !down)armed=1;
        if(connected && down && !was_down && armed && cue(port,left))return 16;
        was_down=down;
        const u32 bg=connected ? 0xff15263eu : 0xff12151cu;
        const u32 marker=down ? (left?0xffffb347u:0xffeb67a8u) : 0xff51cf99u;
        for(unsigned y=0;y<9;y++){
            for(unsigned x=0;x<16;x++)
                fb[y*32+x]=(connected && x==(xpos>>4) && y>=2 && y<7) ? marker : bg;
            fb[y*32+16]=0xffe000ffu; /* Pitch padding is not visible. */
        }
        /* Public flip is the only pacing boundary. Audio must be committed
         * in this same successful frame, not in a second harness call. */
        if(gcmSetFlip((void *)(u64)ctx,4))return 17;
    }
    if(audioPortStop(port) || audioPortClose(port) || audioQuit() || ioPadEnd())return 18;
    return 42;
}
