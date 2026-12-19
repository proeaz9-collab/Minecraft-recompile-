/* Freestanding, ordinary C smoke fixture. Volatile inputs avoid constant folding. */
static volatile double a = 9.5, b = 2.5, c = 3.5, d = 0.5;
static volatile float adjustment = -6.25f;
static volatile int sink;

unsigned long guest_entry(void) {
    const double result = ((a-b)*c)/d+(double)adjustment;
    sink = (int)result;
    return (result > 42.0 && result < 43.0) ? (unsigned)sink : 1;
}
