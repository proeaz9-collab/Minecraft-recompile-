#ifndef HB_FRAME_TIMING_H
#define HB_FRAME_TIMING_H
#include <stdbool.h>

enum { HB_TIMING_WARMUP=60, HB_TIMING_FRAMES=128 };
typedef struct {
    double p50,p95,max; /* milliseconds */
} HBTimingStats;
typedef struct {
    unsigned attempts,count,submitted;
    double previous;
    double intervals[HB_TIMING_FRAMES],guest[HB_TIMING_FRAMES],submit[HB_TIMING_FRAMES];
} HBFrameTiming;
typedef struct {
    unsigned frames,submitted,missed;
    HBTimingStats interval,guest,submit;
} HBTimingSummary;

/* Allow one unmeasured bootstrap draw; retain the interval of every measured
 * callback (even when nothing reached Metal). No allocation or I/O here. */
bool hb_frame_timing_add(HBFrameTiming *timing,double start,double guest_seconds,
                         double submit_seconds,bool submitted);
bool hb_frame_timing_summary(const HBFrameTiming *timing,HBTimingSummary *out);
#endif
