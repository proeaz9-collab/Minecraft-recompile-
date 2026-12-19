/* Original freestanding source. The public PS3 parameter layouts and IDs are
 * from PSL1GHT sys/spu.h. No PS3 code was copied and no SDK imports are needed. */
typedef unsigned u32;
typedef unsigned long u64;
typedef struct {u32 nsize,name,type;} GroupAttr;
_Static_assert(sizeof(GroupAttr)==12,"compact group attributes");
#define E_AGAIN 0x80010001u
#define E_INVALID 0x80010002u
#define E_NO_SUCH 0x80010005u
#define E_BUSY 0x8001000au
#define E_FAULT 0x8001000du
#define TAG 0xa1b2c3d4u

static inline u32 scm(u64 op,u64 a,u64 b,u64 c,u64 d){
    register u64 r3 __asm__("r3")=a;
    register u64 r4 __asm__("r4")=b;
    register u64 r5 __asm__("r5")=c;
    register u64 r6 __asm__("r6")=d;
    register u64 r11 __asm__("r11")=op;
    __asm__ volatile("sc" : "+r"(r3),"+r"(r4),"+r"(r5),"+r"(r6),"+r"(r11) :
                     : "r0","r7","r8","r9","r10","r12","ctr","lr","cr0","memory");
    return (u32)r3;
}
static u32 create(u32 *out,u32 threads,u32 priority,GroupAttr *attr){
    return scm(170,(u64)out,threads,priority,(u64)attr);
}
static u32 set(u32 id,u32 p){return scm(179,id,p,0,0);}
static u32 get(u32 id,u32 *p){return scm(180,id,(u64)p,0,0);}
static u32 destroy(u32 id){return scm(171,id,0,0,0);}
static const char label[]="two workers";
static const char unterminated[]={'n','o'};

unsigned long guest_entry(void){
    u32 slots[4],guard=TAG,prio=TAG;
    GroupAttr attr={sizeof label,(u32)(u64)label,0};
    if(create(&guard,1,120,&attr)!=E_INVALID || guard!=TAG)return 10;
    if(scm(169,7,0,0,0)!=E_INVALID || scm(169,2,1,0,0)!=E_INVALID || scm(169,2,0,0,0))return 11;
    if(create(&guard,3,120,&attr)!=E_INVALID || create(&guard,1,15,&attr)!=E_INVALID ||
       create(&guard,1,256,&attr)!=E_INVALID || guard!=TAG)return 12;
    if(create((u32 *)(u64)label,1,120,&attr)!=E_FAULT || create((u32 *)0,1,120,&attr)!=E_FAULT ||
       create(&guard,1,120,(GroupAttr *)(u64)4)!=E_FAULT || guard!=TAG)return 13;
    GroupAttr noend={sizeof unterminated,(u32)(u64)unterminated,0};
    GroupAttr other={0,0,4};
    if(create(&guard,1,120,&noend)!=E_INVALID || create(&guard,1,120,&other)!=E_INVALID || guard!=TAG)return 14;
    if(create(&slots[0],2,120,&attr) || !slots[0])return 15;
    if(scm(169,1,0,0,0)!=E_BUSY || get(slots[0],&prio) || prio!=120)return 16;
    if(set(slots[0],255) || get(slots[0],&prio) || prio!=255 || set(slots[0],0)!=E_INVALID ||
       get(slots[0],(u32 *)(u64)label)!=E_FAULT || get(slots[0],&prio) || prio!=255)return 17;
    for(unsigned i=1;i<4;i++){
        if(create(&slots[i],1,16,(GroupAttr *)0))return 18;
        for(unsigned j=0;j<i;j++)if(slots[j]==slots[i])return 19;
    }
    if(create(&guard,1,120,&attr)!=E_AGAIN || guard!=TAG)return 20;
    u32 old=slots[0];
    if(destroy(old) || destroy(old)!=E_NO_SUCH || get(old,&guard)!=E_NO_SUCH || guard!=TAG)return 21;
    if(scm(169,1,0,0,0) || create(&slots[0],1,16,&attr) || slots[0]==old)return 22;
    for(unsigned i=0;i<4;i++)if(destroy(slots[i]))return 23;
    return 42;
}
