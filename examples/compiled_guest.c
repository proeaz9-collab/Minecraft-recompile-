/* An ordinary C homebrew fixture: no libc, runtime startup, or game data. */
static const unsigned items[] = {3, 5, 7, 11, 16};

__attribute__((noinline)) unsigned long hb_reduce(const unsigned *begin, const unsigned *end) {
    unsigned long result = 0;
    for (; begin != end; ++begin) result += *begin;
    return result;
}

/* Volatile prevents the compiler from reducing this to a direct branch. */
typedef unsigned long (*Reduce)(const unsigned *, const unsigned *);
static Reduce volatile indirect = hb_reduce;

unsigned long guest_entry(void) {
    return indirect(items, items + sizeof(items) / sizeof(items[0]));
}
