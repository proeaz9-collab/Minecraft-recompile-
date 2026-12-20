/* Original freestanding PPU guest: feed a two-worker job via public LV2 SCs. */
typedef unsigned u32;
typedef unsigned long u64;
typedef struct {u32 type,handle,segs,nsegs;} Image;
typedef struct {u64 arg[4];} Args;
#define E_AGAIN 0x80010001u
#define E_NO_SUCH 0x80010005u
#define E_BUSY 0x8001000au
#define E_TIMEOUT 0x8001000bu
#define E_STATE 0x8001000fu
#define GUARD 0xdec0789au

static inline u32 sc(u64 op,u64 a,u64 b,u64 c,u64 d,u64 e,u64 f){
    register u64 r3 __asm__("r3")=a;
    register u64 r4 __asm__("r4")=b;
    register u64 r5 __asm__("r5")=c;
    register u64 r6 __asm__("r6")=d;
    register u64 r7 __asm__("r7")=e;
    register u64 r8 __asm__("r8")=f;
    register u64 r11 __asm__("r11")=op;
    __asm__ volatile("sc" : "+r"(r3),"+r"(r4),"+r"(r5),"+r"(r6),"+r"(r7),"+r"(r8),"+r"(r11) :
                     : "r0","r9","r10","r12","ctr","lr","cr0","memory");
    return (u32)r3;
}

static u32 group_create(u32 *g,unsigned n){return sc(170,(u64)g,n,120,0,0,0);}
static u32 group_start(u32 g){return sc(173,g,0,0,0,0,0);}
static u32 group_destroy(u32 g){return sc(171,g,0,0,0,0,0);}
static u32 group_join(u32 g,u32 *cause,u32 *status){return sc(178,g,(u64)cause,(u64)status,0,0,0);}
static u32 status_of(u32 t,u32 *out){return sc(165,t,(u64)out,0,0,0,0);}
static u32 write_mailbox(u32 thread,u32 word){return sc(190,thread,word,0,0,0,0);}
static u32 ea(const volatile u32 *p){return (u32)(u64)p;}

static _Alignas(16) const u32 input[4]={41u,100u,0xfffffffcu,90000u};
static _Alignas(128) volatile u32 guarded[16];
static const char first[]="/app_home/mail-first.elf",second[]="/app_home/mail-second.elf",
                  budget[]="/app_home/mail-budget.elf";

static unsigned prepare(u32 g,u32 index,u32 *t,const char *path,u32 dst){
    Image im;
    const Args a={{0,(u64)dst<<32,0,0}};
    return sc(156,(u64)&im,(u64)path,0,0,0,0) ||
           sc(172,(u64)t,g,index,(u64)&im,0,(u64)&a) || sc(158,(u64)&im,0,0,0,0,0);
}

static int outputs(unsigned committed){
    for(unsigned i=0;i<4;i++){
        if(guarded[i]!=GUARD || guarded[i+12]!=GUARD)return 0;
        if(guarded[i+4]!=(committed ? input[i]+7u : GUARD))return 0;
        if(guarded[i+8]!=(committed ? input[i]+107u : GUARD))return 0;
    }
    return 1;
}

static u32 reserve(volatile u32 *p){
    u32 v;
    __asm__ volatile("lwarx %0,0,%1" : "=&r"(v) : "r"(p) : "memory");
    return v;
}
static unsigned conditional_store(volatile u32 *p,u32 v){
    u32 ok;
    __asm__ volatile("stwcx. %1,0,%2\n\tli %0,0\n\tbne 1f\n\tli %0,1\n1:"
                     : "=&r"(ok) : "r"(v),"r"(p) : "cr0","memory");
    return ok;
}

static unsigned exchange(unsigned bad){
    u32 g,a,b,out=GUARD,cause=GUARD,heap;
    for(unsigned i=0;i<16;i++)guarded[i]=GUARD;
    if(sc(348,65536,0x200,(u64)&heap,0,0,0) || group_create(&g,2) ||
       prepare(g,0,&a,first,ea(&guarded[4])) || prepare(g,1,&b,second,ea(&guarded[8])))return 1;
    if(write_mailbox(a,3)!=E_STATE || write_mailbox(0,3)!=E_NO_SUCH ||
       group_start(g) || group_start(g)!=E_BUSY || group_destroy(g)!=E_BUSY)return 2;
    /* In this serial profile, B's jobs are queued while A waits for its
       source and then its release word. Queue overflow must not lose data. */
    if(write_mailbox(b,ea(&guarded[4])) || write_mailbox(b,31) || write_mailbox(b,63) ||
       write_mailbox(b,bad?92:91) || write_mailbox(b,0)!=E_AGAIN)return 3;
    if(reserve(&guarded[4])!=GUARD || write_mailbox(a,ea(input)))return 4;
    if(!outputs(0))return 10;
    if(group_join(g,&cause,&out)!=E_BUSY || status_of(a,&out)!=E_STATE ||
       status_of(b,&out)!=E_STATE || out!=GUARD || cause!=GUARD)return 11;
    if(sc(349,heap,0,0,0,0,0)!=E_BUSY)return 12;
    if(write_mailbox(a,73)!=(bad?E_STATE:0))return 5;
    /* A failed B has already attempted its own PUT: neither worker may
       publish bytes/status, nor invalidate the PPU reservation. */
    if(conditional_store(&guarded[4],GUARD)!=bad || !outputs(!bad))return 6;
    if(bad){
        if(status_of(a,&out)!=E_STATE || status_of(b,&out)!=E_STATE ||
           group_join(g,&cause,&out)!=E_STATE || out!=GUARD || cause!=GUARD)return 7;
    }else{
        if(group_join(g,&cause,&out) || cause!=2 || out ||
           status_of(a,&out) || out!=48 || status_of(b,&out) || out!=148 ||
           status_of(b,&out)!=E_STATE)return 8;
    }
    if(write_mailbox(a,1)!=E_STATE || sc(349,heap,0,0,0,0,0) ||
       group_destroy(g) || write_mailbox(a,1)!=E_NO_SUCH)return 9;
    return 0;
}

unsigned long guest_entry(void){
    if(sc(169,2,0,0,0,0,0))return 10;
    unsigned err=exchange(1);
    if(err)return 20+err;
    err=exchange(0);
    if(err)return 40+err;
    u32 g,t,cause=GUARD,status=GUARD;
    if(group_create(&g,1) || prepare(g,0,&t,budget,0) || group_start(g) ||
       write_mailbox(t,1) || group_join(g,&cause,&status)!=E_BUSY)return 60;
    if(write_mailbox(t,2)!=E_TIMEOUT || group_join(g,&cause,&status)!=E_STATE ||
       cause!=GUARD || status!=GUARD || group_destroy(g))return 61;
    return ((u64)guarded[8]<<32)|guarded[9];
}
