/* Original double-precision PPE homebrew. Multiplication alone rounds this
 * product to one; a true fused multiply-add retains the small difference. */
static volatile double point_a=1.0+0x1p-27, point_c=1.0-0x1p-27;
static volatile double positive_one=1.0, negative_one=-1.0;

static __attribute__((noinline)) double plus(double a,double c,double b) {
    return a*c+b;
}
static __attribute__((noinline)) double minus(double a,double c,double b) {
    return a*c-b;
}

unsigned long guest_entry(void) {
    double a=point_a,c=point_c,p=positive_one,n=negative_one,neg_add,neg_sub;
    if (plus(a,c,n)!=-0x1p-54) return 1;
    if (minus(a,c,p)!=-0x1p-54) return 2;
    __asm__ volatile ("fnmadd %0,%1,%2,%3" : "=f"(neg_add) : "f"(a),"f"(c),"f"(n));
    __asm__ volatile ("fnmsub %0,%1,%2,%3" : "=f"(neg_sub) : "f"(a),"f"(c),"f"(p));
    if (neg_add!=0x1p-54 || neg_sub!=0x1p-54) return 3;

    /* An exactly cancelling numeric value is negated only after fusion. */
    double neg_zero;
    __asm__ volatile ("fnmsub %0,%1,%1,%1" : "=f"(neg_zero) : "f"(p));
    union { double f; unsigned long bits; } zero={.f=neg_zero};
    if (zero.bits!=0x8000000000000000ul) return 4;
    return 42;
}
