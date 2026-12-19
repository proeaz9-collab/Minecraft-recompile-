/* Authored here. Clang local-exec TLS, genuine PSL1GHT link/startup.
 * QEMU's separate Linux adapter runs the same original object. */
#if ZERO_ONLY
_Thread_local volatile unsigned initial;
#else
_Thread_local volatile unsigned initial=0x1234;
#endif
_Alignas(64) _Thread_local volatile unsigned zero;
unsigned long _initialize(void){
    unsigned a=initial,b=zero;
    initial=a+1;zero=b+7;
    return ((unsigned long)a<<48)|((unsigned long)b<<32)|((unsigned long)initial<<16)|zero;
}
