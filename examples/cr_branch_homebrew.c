/* Original user-facing decision routine: no files, title data, or OS calls.
 * Inline assembly deliberately makes the branch depend on CR logic. */
static inline unsigned accepts(int ticket,int level){
    unsigned ok;
    __asm__ volatile(
        "cmpwi 1,%1,7\n\t"
        "cmpwi 2,%2,4\n\t"
        "crandc 24,6,8\n\t"  /* Ticket matches and level is not under four. */
        "cror 25,24,10\n\t"  /* Level equal to four is also sufficient. */
        "mcrf 7,6\n\t"
        "li %0,0\n\t"
        "bf 29,1f\n\t"
        "li %0,1\n"
        "1:" : "=&r"(ok) : "r"(ticket),"r"(level) : "cr1","cr2","cr6","cr7");
    return ok;
}

unsigned long guest_entry(void){
    if(!accepts(7,6))return 11;
    if(!accepts(1,4))return 12;
    if(accepts(1,6))return 13;
    if(accepts(7,0))return 14;
    return 42;
}
