/* Original compiled PPC64 guest with public PSL1GHT libaudio imports. */
typedef unsigned u32;
typedef unsigned long u64;
typedef struct { u64 channels,blocks,attr; float level; } AudioParam;
_Static_assert(__builtin_offsetof(AudioParam,level)==24 && sizeof(AudioParam)==32,"public audioPortParam layout");
extern int audioInit(void);
extern int audioQuit(void);
extern int audioPortOpen(AudioParam *,u32 *);
extern int audioPortStart(u32);
extern int audioPortStop(u32);
extern int audioPortClose(u32);
/* This function is in libaudio's public export list; older SDK headers
 * omit the prototype. The gain is a float passed through the PPC FPR ABI. */
extern int audioAddData(u32,float *,u32,float);

#ifdef HB_UNKNOWN_AUDIO
extern int audioGetPortConfig(u32,void *);
unsigned long _initialize(void){ return (u32)audioGetPortConfig(0,(void *)0); }
#else
enum { FRAMES=256 };
#define NOT_INIT 0x80310703u
#define PARAM 0x80310704u
#define PORT_FULL 0x80310705u
#define NOT_OPEN 0x80310707u
#define NOT_RUN 0x80310708u
#define GUARD 0x87653210u
static float samples[FRAMES*2], invalid[FRAMES*2];

static float from_bits(u32 bits){
    const union {u32 bits;float sample;} word={.bits=bits};
    return word.sample;
}

unsigned long _initialize(void){
    AudioParam p={2,8,0x1000,0.5f};
    u32 port=GUARD,other=GUARD;
    if((u32)audioPortOpen(&p,&port)!=NOT_INIT || port!=GUARD ||
       (u32)audioAddData(0,samples,FRAMES,1.0f)!=NOT_INIT)return 10;
    if(audioInit() || (u32)audioInit()!=0x80310701u)return 11;
    p.channels=8;
    if((u32)audioPortOpen(&p,&port)!=PARAM || port!=GUARD)return 12;
    p.channels=2;p.blocks=7;
    if((u32)audioPortOpen(&p,&port)!=PARAM || port!=GUARD)return 13;
    p.blocks=8;p.attr=1;
    if((u32)audioPortOpen(&p,&port)!=PARAM || port!=GUARD)return 14;
    p.attr=0x1000;
    if((u32)audioPortOpen(&p,(u32 *)(u64)0xd0000000u)!=PARAM ||
       audioPortOpen(&p,&port) || port!=0 ||
       (u32)audioPortOpen(&p,&other)!=PORT_FULL || other!=GUARD)return 15;
    if((u32)audioAddData(port,samples,FRAMES,1.0f)!=NOT_RUN ||
       (u32)audioPortStart(port+1)!=PARAM || audioPortStart(port) ||
       (u32)audioPortStart(port)!=0x80310706u)return 16;
    for(unsigned i=0;i<FRAMES;i++){
        invalid[2*i]=samples[2*i]=(float)((int)(i&15)-8)*0.125f;
        invalid[2*i+1]=samples[2*i+1]=(float)((int)(i&31)-16)*0.0625f;
    }
    invalid[FRAMES*2-1]=from_bits(0x7fc12345u);
    if((u32)audioAddData(port,samples,FRAMES-1,1.0f)!=PARAM ||
       (u32)audioAddData(port,(float *)(u64)0xfffffffcu,FRAMES,1.0f)!=PARAM ||
       (u32)audioAddData(port,(float *)((char *)samples+1),FRAMES,1.0f)!=PARAM ||
       (u32)audioAddData(port,samples,FRAMES,from_bits(0x7f800000u))!=PARAM ||
       (u32)audioAddData(port,invalid,FRAMES,1.0f)!=PARAM)return 17;
    if(audioAddData(port,samples,FRAMES,1.0f) ||
       audioAddData(port,samples,FRAMES,2.0f) ||
       audioAddData(port,samples,FRAMES,0.0f) ||
       audioAddData(port,samples,FRAMES,0.0f) ||
       (u32)audioAddData(port,samples,FRAMES,1.0f)!=PORT_FULL)return 18;
#ifdef HB_AUDIO_LATE_FAULT
    /* Deliberately unmapped effective address, after valid submissions. */
    return *(volatile const u32 *)(u64)0xf1230000u;
#else
    if(audioPortStop(port) || (u32)audioPortStop(port)!=NOT_RUN ||
       audioPortClose(port) || (u32)audioPortClose(port)!=NOT_OPEN ||
       audioQuit() || (u32)audioQuit()!=NOT_INIT)return 19;
    return 42;
#endif
}
#endif
