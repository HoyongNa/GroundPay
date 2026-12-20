#ifndef GS_FLOWSTATE_CORE_H
#define GS_FLOWSTATE_CORE_H
#include <stdint.h>

#define GS_PEER_RING_CAP 8u

/* Activity categories (u_k weights) */
typedef enum {
    GS_ACT_TRANSFER  = 0, /* Standard peer transfer (u=0.35, 1:1 cash) */
    GS_ACT_MARKET    = 1, /* Local shop / merchant purchase (u=0.80) */
    GS_ACT_LEARNING  = 2, /* Education / Bible memory / study (u=1.20) */
    GS_ACT_SERVICE   = 3, /* Community service / donation (u=1.50) */
    GS_ACT_SPECULATE = 4  /* Speculative / unverified hop (u=0.00, 5% friction -> Pool) */
} GsActivityKind;

typedef struct {
    double state_x;
    uint64_t last_tx_ns;
    uint32_t recent_peers[GS_PEER_RING_CAP];
    uint32_t peer_head;
    uint32_t peer_count;
    uint32_t wash_blocked_count;
    uint32_t bot_blocked_count;
} GsCoinFlowState;

typedef struct {
    double x_next;
    double bonus_ratio;    /* Up to 0.20 (100 -> 120) from Zero-Inflation Pool P */
    double friction_ratio; /* 0.05 (100 -> 95) wash/speculation tax -> Pool P */
    double effective_mult; /* 1.0 + bonus_ratio - friction_ratio */
    double novelty;
    double rhythm_ok;
} GsFlowStateStepOut;

void gs_coin_flow_init(GsCoinFlowState *st);
double gs_activity_weight(uint32_t act_kind);
GsFlowStateStepOut gs_step_flowstate_coin(
    GsCoinFlowState *st,
    uint32_t counterparty_id,
    uint32_t act_kind,
    uint64_t now_ns,
    int32_t nfc_attested
);

#endif
