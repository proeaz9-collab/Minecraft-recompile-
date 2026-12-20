#include "FrameTiming.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>

static void approx(double got,double want){
    assert(fabs(got-want)<1e-8);
}
int main(void){
    HBFrameTiming timing={0};
    HBTimingSummary summary={0};
    assert(!hb_frame_timing_summary(&timing,&summary));
    double clock=10.0;
    for(unsigned i=0;i<HB_TIMING_WARMUP;i++){
        assert(!hb_frame_timing_add(&timing,clock,.2,.3,true));
        clock+=.030;
    }
    assert(timing.count==0 && timing.submitted==0);
    assert(!hb_frame_timing_add(&timing,NAN,.001,.002,true));
    assert(!hb_frame_timing_add(&timing,clock-.040,.001,.002,true));
    assert(!hb_frame_timing_add(&timing,clock,.004,.003,true));
    assert(timing.count==0 && timing.attempts==HB_TIMING_WARMUP);
    for(unsigned n=0;n<HB_TIMING_FRAMES;n++){
        const bool submit=n<120;
        const double start=timing.previous+(n==127?.093:.033);
        assert(hb_frame_timing_add(&timing,start,submit?.001*(n+1):NAN,
                                   submit?.001*(n+2):NAN,submit)==(n==127));
    }
    assert(!hb_frame_timing_add(&timing,timing.previous+.033,.001,.002,true));
    assert(hb_frame_timing_summary(&timing,&summary));
    assert(summary.frames==128 && summary.submitted==120 && summary.missed==8);
    approx(summary.interval.p50,33); approx(summary.interval.p95,33); approx(summary.interval.max,93);
    approx(summary.guest.p50,60); approx(summary.guest.p95,114); approx(summary.guest.max,120);
    approx(summary.submit.p50,61); approx(summary.submit.p95,115); approx(summary.submit.max,121);
    timing=(HBFrameTiming){0};clock=20.0;
    for(unsigned n=0;n<HB_TIMING_WARMUP+HB_TIMING_FRAMES;n++){
        (void)hb_frame_timing_add(&timing,clock,0,0,false);
        clock+=.033;
    }
    assert(hb_frame_timing_summary(&timing,&summary) && summary.missed==128 && summary.guest.max==0);
    puts("Frame timing: startup exclusion, 128 intervals, misses, nearest-rank quantiles and invalid clocks verified.");
}
