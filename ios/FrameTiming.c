#include "FrameTiming.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

bool hb_frame_timing_add(HBFrameTiming *t,double start,double guest,
                         double submit,bool submitted){
    if(!t || t->count==HB_TIMING_FRAMES || !isfinite(start) || start<=0 ||
       (t->attempts && (start<=t->previous || !isfinite((start-t->previous)*1000.0))))return false;
    if(submitted && (!isfinite(guest*1000.0) || !isfinite(submit*1000.0) || guest<0 || submit<guest))
        return false;
    const double interval=start-t->previous;
    t->previous=start;
    if(t->attempts++<HB_TIMING_WARMUP)return false;
    t->intervals[t->count++]=interval*1000.0;
    if(submitted){
        t->guest[t->submitted]=guest*1000.0;
        t->submit[t->submitted++]=submit*1000.0;
    }
    return t->count==HB_TIMING_FRAMES;
}

static int order(const void *a,const void *b){
    const double x=*(const double *)a,y=*(const double *)b;
    return (x>y)-(x<y);
}
static HBTimingStats stats(const double *values,unsigned n){
    if(!n)return (HBTimingStats){0};
    double copy[HB_TIMING_FRAMES];
    memcpy(copy,values,n*sizeof copy[0]);
    qsort(copy,n,sizeof copy[0],order);
    return (HBTimingStats){copy[(n*50+99)/100-1],copy[(n*95+99)/100-1],copy[n-1]};
}
bool hb_frame_timing_summary(const HBFrameTiming *t,HBTimingSummary *out){
    if(!t || !out || t->count!=HB_TIMING_FRAMES || t->submitted>t->count)return false;
    *out=(HBTimingSummary){.frames=t->count,.submitted=t->submitted,.missed=t->count-t->submitted,
        .interval=stats(t->intervals,t->count),.guest=stats(t->guest,t->submitted),
        .submit=stats(t->submit,t->submitted)};
    return true;
}
