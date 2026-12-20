#include "gs_flowstate_core.h"
#include <math.h>
#include <string.h>

void gs_coin_flow_init(GsCoinFlowState *st) {
    memset(st, 0, sizeof(*st));
}

double gs_activity_weight(uint32_t act_kind) {
    switch (act_kind) {
        case GS_ACT_MARKET:    return 0.80;
        case GS_ACT_LEARNING:  return 1.20;
        case GS_ACT_SERVICE:   return 1.50;
        case GS_ACT_SPECULATE: return 0.00;
        case GS_ACT_TRANSFER:
        default:               return 0.35;
    }
}

GsFlowStateStepOut gs_step_flowstate_coin(
    GsCoinFlowState *st,
    uint32_t counterparty_id,
    uint32_t act_kind,
    uint64_t now_ns,
    int32_t nfc_attested
) {
    GsFlowStateStepOut out;
    /* 1. Graph Novelty: count how many times counterparty appears in recent 8-slot ring */
    uint32_t hits = 0u;
    uint32_t n = (st->peer_count < GS_PEER_RING_CAP) ? st->peer_count : GS_PEER_RING_CAP;
    for (uint32_t i = 0u; i < n; ++i) {
        if (st->recent_peers[i] == counterparty_id) hits++;
    }
    /* Strict wash-trading defense: 2+ hits in last 8 txs -> Novelty drops to 0.0 + 5% Friction! */
    double novelty = (hits == 0u) ? 1.0 : ((hits == 1u) ? 0.25 : 0.0);
    if (hits >= 2u) st->wash_blocked_count++;

    /* 2. Nanosecond Bot-Rhythm Guard: human NFC tap cannot happen faster than 150ms */
    double dt_sec = 0.0;
    double rhythm_ok = 1.0;
    if (st->last_tx_ns > 0ULL && now_ns > st->last_tx_ns) {
        uint64_t dt_ns = now_ns - st->last_tx_ns;
        dt_sec = (double)dt_ns * 1e-9;
        if (dt_ns < 150000000ULL) { /* < 150 ms automated bot burst */
            rhythm_ok = 0.0;
            st->bot_blocked_count++;
        }
    }

    /* 3. Physical Attestation Multiplier (NFC physical tap=1.0, remote unverified=0.3) */
    double attest_scale = nfc_attested ? 1.0 : 0.30;
    double u_k = gs_activity_weight(act_kind) * attest_scale;

    /* 4. Exact Julia SSOT State-Space Transition: x(k+1) = clamp(exp(-lambda*dt)*x(k) + beta*nov*rhy*u, 0, 3.0) */
    const double lambda_decay = 0.000015;
    const double beta_gain = 0.22;
    const double x_max = 3.0;
    double dt_clamped = (dt_sec < 0.0) ? 0.0 : ((dt_sec > 86400.0) ? 86400.0 : dt_sec);
    double decay = exp(-lambda_decay * dt_clamped);
    double x_raw = decay * st->state_x + beta_gain * novelty * rhythm_ok * u_k;
    double x_next = (x_raw < 0.0) ? 0.0 : ((x_raw > x_max) ? x_max : x_raw);

    /* Update fixed ring (0 B heap) */
    st->state_x = x_next;
    st->last_tx_ns = now_ns;
    st->recent_peers[st->peer_head] = counterparty_id;
    st->peer_head = (st->peer_head + 1u) % GS_PEER_RING_CAP;
    if (st->peer_count < GS_PEER_RING_CAP) st->peer_count++;

    /* 5. Zero-Inflation Directional Flow:
     *    - Wash trading (hits >= 2) or speculation -> 5% friction fee goes INTO Conservation Pool P
     *    - Genuine novel productive spending (Market/Learning/Service) -> up to +20% bonus FROM Pool P
     *    - Plain transfer or repeat hit==1 -> neutral 1:1 (0% fee, 0% bonus) */
    double friction = 0.0;
    double bonus = 0.0;
    if (hits >= 2u || act_kind == GS_ACT_SPECULATE || rhythm_ok < 0.5) {
        friction = 0.05;
        bonus = 0.0;
    } else if (hits == 0u && act_kind != GS_ACT_TRANSFER) {
        /* 0.20 * tanh(x_next): virtuous 100 -> up to 120 for receiver! */
        bonus = 0.20 * tanh(x_next);
    }

    out.x_next = x_next;
    out.bonus_ratio = bonus;
    out.friction_ratio = friction;
    out.effective_mult = 1.0 + bonus - friction;
    out.novelty = novelty;
    out.rhythm_ok = rhythm_ok;
    return out;
}
