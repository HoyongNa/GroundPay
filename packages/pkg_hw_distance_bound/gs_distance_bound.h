#ifndef GS_DISTANCE_BOUND_H
#define GS_DISTANCE_BOUND_H
#include <stdint.h>

typedef struct {
    double floor_ns;
    double max_excess_ns;
    double alpha_down;
    double alpha_up;
    uint32_t ok_count;
    uint32_t relay_reject_count;
} GsDistanceBoundState;

typedef struct {
    int32_t ok;
    double floor_ns;
    double excess_ns;
    double est_extra_m;
} GsDistanceBoundOut;

void gs_distance_bound_init(GsDistanceBoundState *st, double max_excess_ns);
GsDistanceBoundOut gs_step_distance_bound(GsDistanceBoundState *st, double rtt_ns);

#endif
