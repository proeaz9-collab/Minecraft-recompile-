/* Freestanding single-threaded C fixture; Clang emits true PPC LL/SC loops. */
static unsigned count = 40;
static unsigned long wide = 40;

unsigned long guest_entry(void) {
    unsigned expected=41;
    unsigned long expected_wide=42;
    if (__atomic_fetch_add(&count, 1, __ATOMIC_SEQ_CST) != 40) return 1;
    if (!__atomic_compare_exchange_n(&count, &expected, 42, 0,
                                     __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) return 2;
    if (__atomic_fetch_add(&wide, 2, __ATOMIC_ACQ_REL) != 40) return 3;
    if (!__atomic_compare_exchange_n(&wide, &expected_wide, 84, 0,
                                     __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) return 4;
    expected=41;
    if (__atomic_compare_exchange_n(&count, &expected, 43, 0,
                                    __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) return 5;
    return expected == 42 && wide == 84 ? count : 6;
}
