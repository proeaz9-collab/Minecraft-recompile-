/* Original PPE homebrew using ordinary binary32 vertex/scale arithmetic.
 * Inputs are real single-precision values transported by the PPC FPRs. */
static volatile float head=1.0f+0x1p-23f, half=0x1p-24f;
static volatile float tiny=0x1p-149f, three=3.0f, seven=7.0f;
static volatile float x=1.0f+0x1p-13f,y=1.0f-0x1p-13f;
static volatile float plus_one=1.0f, minus_one=-1.0f;

static __attribute__((noinline)) float add(float a,float b) { return a+b; }
static __attribute__((noinline)) float sub(float a,float b) { return a-b; }
static __attribute__((noinline)) float mul(float a,float b) { return a*b; }
static __attribute__((noinline)) float div_value(float a,float b) { return a/b; }
static __attribute__((noinline)) float fused_add(float a,float c,float b) { return a*c+b; }
static __attribute__((noinline)) float fused_sub(float a,float c,float b) { return a*c-b; }

unsigned long guest_entry(void) {
    float a=head,b=half;
    if (add(a,b)!=1.0f+0x1p-22f || sub(a,b)!=1.0f) return 1;
    if (mul(tiny,three)!=0x1.8p-148f || div_value(seven,three)!=0x1.2aaaaap1f) return 2;

    float p=x,q=y,one=plus_one,n=minus_one,neg_add,neg_sub,neg_zero;
    if (fused_add(p,q,n)!=-0x1p-26f || fused_sub(p,q,one)!=-0x1p-26f) return 3;
    __asm__ volatile ("fnmadds %0,%1,%2,%3" : "=f"(neg_add) : "f"(p),"f"(q),"f"(n));
    __asm__ volatile ("fnmsubs %0,%1,%2,%3" : "=f"(neg_sub) : "f"(p),"f"(q),"f"(one));
    if (neg_add!=0x1p-26f || neg_sub!=0x1p-26f) return 4;
    __asm__ volatile ("fnmsubs %0,%1,%1,%1" : "=f"(neg_zero) : "f"(one));
    union { float f; unsigned bits; } zero={.f=neg_zero};
    if (zero.bits!=0x80000000u) return 5;
    return 42;
}
