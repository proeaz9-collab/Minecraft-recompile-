/* Original compiler-selected count instructions, away from undefined C input zero. */
static volatile unsigned int word=1u<<13;
static volatile unsigned long dword=1ul<<39;
unsigned long guest_entry(void){
    unsigned x=word;unsigned long y=dword;
    if(!x || !y)return 1;
    return (unsigned)__builtin_clz(x)+(unsigned)__builtin_clzl(y);
}
