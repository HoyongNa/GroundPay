#include "gs_distance_bound.h"

void gs_distance_bound_init(GsDistanceBoundState *st, double max_excess_ns) {
    st->floor_ns = 0.0;
    st->max_excess_ns = (max_excess_ns > 10000.0) ? max_excess_ns : 800000.0; /* default 0.8 ms NFC bound */
    st->alpha_down = 0.35;
    st->alpha_up = 0.05;
    st->ok_count = 0u;
    st->relay_reject_count = 0u;
}

GsDistanceBoundOut gs_step_distance_bound(GsDistanceBoundState *st, double rtt_ns) {
    GsDistanceBoundOut out;
    double f = (st->floor_ns <= 0.0) ? rtt_ns : st->floor_ns;
    double excess = rtt_ns - f;
    out.ok = (excess <= st->max_excess_ns) ? 1 : 0;
    if (out.ok) {
        double a = (rtt_ns < f) ? st->alpha_down : st->alpha_up;
        st->floor_ns = f + a * (rtt_ns - f);
        st->ok_count++;
    } else {
        st->floor_ns = f;
        st->relay_reject_count++;
    }
    out.floor_ns = st->floor_ns;
    out.excess_ns = (excess > 0.0) ? excess : 0.0;
    out.est_extra_m = out.excess_ns * 0.149896229; /* c / 2 in m/ns */
    return out;
}
