#include "gs_flowstate_ledger.h"
#include <math.h>
#include <string.h>

/* Pure C11 0-GC SHA-256 (FIPS 180-4) */
static const uint32_t K256[64] = {
    0x428a2f98u,0x71374491u,0xb5c0fbcfu,0xe9b5dba5u,0x3956c25bu,0x59f111f1u,0x923f82a4u,0xab1c5ed5u,
    0xd807aa98u,0x12835b01u,0x243185beu,0x550c7dc3u,0x72be5d74u,0x80deb1feu,0x9bdc06a7u,0xc19bf174u,
    0xe49b69c1u,0xefbe4786u,0x0fc19dc6u,0x240ca1ccu,0x2de92c6fu,0x4a7484aau,0x5cb0a9dcu,0x76f988dau,
    0x983e5152u,0xa831c66du,0xb00327c8u,0xbf597fc7u,0xc6e00bf3u,0xd5a79147u,0x06ca6351u,0x14292967u,
    0x27b70a85u,0x2e1b2138u,0x4d2c6dfcu,0x53380d13u,0x650a7354u,0x766a0abbu,0x81c2c92eu,0x92722c85u,
    0xa2bfe8a1u,0xa81a664bu,0xc24b8b70u,0xc76c51a3u,0xd192e819u,0xd6990624u,0xf40e3585u,0x106aa070u,
    0x19a4c116u,0x1e376c08u,0x2748774cu,0x34b0bcb5u,0x391c0cb3u,0x4ed8aa4au,0x5b9cca4fu,0x682e6ff3u,
    0x748f82eeu,0x78a5636fu,0x84c87814u,0x8cc70208u,0x90befffau,0xa4506cebu,0xbef9a3f7u,0xc67178f2u
};

static inline uint32_t rotr32(uint32_t x, uint32_t n) { return (x >> n) | (x << (32u - n)); }

static void sha256_transform(uint32_t s[8], const uint8_t b[64]) {
    uint32_t w[64];
    for (int i = 0; i < 16; ++i) {
        w[i] = ((uint32_t)b[i * 4] << 24) | ((uint32_t)b[i * 4 + 1] << 16) |
               ((uint32_t)b[i * 4 + 2] << 8) | (uint32_t)b[i * 4 + 3];
    }
    for (int i = 16; i < 64; ++i) {
        uint32_t s0 = rotr32(w[i - 15], 7) ^ rotr32(w[i - 15], 18) ^ (w[i - 15] >> 3);
        uint32_t s1 = rotr32(w[i - 2], 17) ^ rotr32(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    uint32_t a = s[0], b0 = s[1], c = s[2], d = s[3], e = s[4], f = s[5], g = s[6], h = s[7];
    for (int i = 0; i < 64; ++i) {
        uint32_t S1 = rotr32(e, 6) ^ rotr32(e, 11) ^ rotr32(e, 25);
        uint32_t ch = (e & f) ^ ((~e) & g);
        uint32_t t1 = h + S1 + ch + K256[i] + w[i];
        uint32_t S0 = rotr32(a, 2) ^ rotr32(a, 13) ^ rotr32(a, 22);
        uint32_t maj = (a & b0) ^ (a & c) ^ (b0 & c);
        uint32_t t2 = S0 + maj;
        h = g; g = f; f = e; e = d + t1;
        d = c; c = b0; b0 = a; a = t1 + t2;
    }
    s[0] += a; s[1] += b0; s[2] += c; s[3] += d;
    s[4] += e; s[5] += f; s[6] += g; s[7] += h;
}

void gs_sha256(const uint8_t *data, size_t len, uint8_t out[32]) {
    uint32_t s[8] = {
        0x6a09e667u,0xbb67ae85u,0x3c6ef372u,0xa54ff53au,
        0x510e527fu,0x9b05688cu,0x1f83d9abu,0x5be0cd19u
    };
    size_t i = 0;
    while (i + 64u <= len) {
        sha256_transform(s, data + i);
        i += 64u;
    }
    uint8_t pad[128];
    memset(pad, 0, sizeof(pad));
    size_t rem = len - i;
    if (rem > 0u) memcpy(pad, data + i, rem);
    pad[rem] = 0x80u;
    size_t total_pad = (rem < 56u) ? 64u : 128u;
    uint64_t bitlen = (uint64_t)len * 8ULL;
    for (int k = 0; k < 8; ++k) pad[total_pad - 8u + (size_t)k] = (uint8_t)(bitlen >> (56 - k * 8));
    sha256_transform(s, pad);
    if (total_pad == 128u) sha256_transform(s, pad + 64);
    for (int k = 0; k < 8; ++k) {
        out[k * 4]     = (uint8_t)(s[k] >> 24);
        out[k * 4 + 1] = (uint8_t)(s[k] >> 16);
        out[k * 4 + 2] = (uint8_t)(s[k] >> 8);
        out[k * 4 + 3] = (uint8_t)(s[k]);
    }
}

void gs_hmac_sha256(const uint8_t key[32], const uint8_t *data, size_t len, uint8_t out[32]) {
    uint8_t ipad[64 + 160];
    uint8_t opad[64 + 32];
    uint8_t inner[32];
    size_t clen = (len <= 160u) ? len : 160u;
    for (int i = 0; i < 64; ++i) {
        uint8_t kb = (i < 32) ? key[i] : 0u;
        ipad[i] = (uint8_t)(kb ^ 0x36u);
        opad[i] = (uint8_t)(kb ^ 0x5cu);
    }
    memcpy(ipad + 64, data, clen);
    gs_sha256(ipad, 64u + clen, inner);
    memcpy(opad + 64, inner, 32u);
    gs_sha256(opad, 96u, out);
}

void gs_hex32(const uint8_t in[32], char out[65]) {
    static const char HEX[] = "0123456789abcdef";
    for (int i = 0; i < 32; ++i) {
        out[i * 2]     = HEX[(in[i] >> 4) & 0x0Fu];
        out[i * 2 + 1] = HEX[in[i] & 0x0Fu];
    }
    out[64] = '\0';
}

static int32_t nonce_seen(const GsFlowLedger *lg, uint64_t nonce) {
    uint32_t n = (lg->nonce_count < GS_NONCE_RING_CAP) ? lg->nonce_count : GS_NONCE_RING_CAP;
    for (uint32_t i = 0u; i < n; ++i) {
        if (lg->nonce_ring[i] == nonce) return 1;
    }
    return 0;
}

static void nonce_record(GsFlowLedger *lg, uint64_t nonce) {
    lg->nonce_ring[lg->nonce_head] = nonce;
    lg->nonce_head = (lg->nonce_head + 1u) % GS_NONCE_RING_CAP;
    if (lg->nonce_count < GS_NONCE_RING_CAP) lg->nonce_count++;
}

/* Proof-of-Commerce Observer: detects Ghost/Paper-Company merchants!
 * Real shops serve diverse customers; paper companies receive repeated hits from 1-2 insiders!
 * Returns 1 if buyer concentration triggers Ghost-Merchant collusion alarm. */
static int32_t check_and_record_merchant_buyer(GsWallet *dst, uint32_t buyer_id) {
    uint32_t n = (dst->buyer_count < GS_BUYER_RING_CAP) ? dst->buyer_count : GS_BUYER_RING_CAP;
    uint32_t same_hits = 0u;
    for (uint32_t i = 0u; i < n; ++i) {
        if (dst->recent_buyers[i] == buyer_id) same_hits++;
    }
    dst->recent_buyers[dst->buyer_head] = buyer_id;
    dst->buyer_head = (dst->buyer_head + 1u) % GS_BUYER_RING_CAP;
    if (dst->buyer_count < GS_BUYER_RING_CAP) dst->buyer_count++;

    /* If >= 4 of recent 8 payments (50%+ HHI concentration) come from the EXACT SAME buyer,
     * flag as Ghost / Paper-Company collusion! */
    if (same_hits >= 3u) {
        return 1;
    }
    return 0;
}

/* Asymmetric Extreme Penalty Curve (Nuclear Deterrence):
 * - Honest citizens (strikes == 0): 0% penalty!
 * - 1st-2nd strike (warning): 6% friction
 * - 3rd+ strike (confirmed malicious intent): escalates exponentially up to 50% SLASHING! */
static double calc_extreme_penalty_ratio(uint32_t strikes) {
    if (strikes == 0u) return 0.0;
    if (strikes <= 2u) return 0.06;
    uint32_t k = strikes - 2u;
    if (k > 6u) k = 6u;
    double r = 0.15 * pow(1.45, (double)(k - 1u));
    return (r > 0.50) ? 0.50 : r;
}

void gs_ledger_init(GsFlowLedger *lg, const uint8_t secret_key[32], double max_relay_excess_ns) {
    memset(lg, 0, sizeof(*lg));
    memcpy(lg->secret_key, secret_key, 32u);
    lg->b_free_threshold = 700ULL; /* Default exemption floor B_free (citizens <= 700 T pay 0 decay!) */
    lg->remote_unknown_cap_units = 100ULL;
    lg->escrow_delay_ns = 72ULL * GS_NS_PER_HOUR;
    gs_distance_bound_init(&lg->dist_bound, max_relay_excess_ns);
    for (uint32_t i = 0u; i < GS_MAX_WALLETS; ++i) {
        lg->wallets[i].wallet_id = i;
        gs_coin_flow_init(&lg->wallets[i].flow);
    }
    const char *genesis = "GROUNDPAY-FLOWSTATE-GENESIS-V1";
    gs_sha256((const uint8_t *)genesis, strlen(genesis), lg->head_hash);
}

int32_t gs_ledger_mint(GsFlowLedger *lg, uint32_t to_wallet, uint64_t amount_units, uint64_t now_ns) {
    if (to_wallet == 0u || to_wallet >= GS_MAX_WALLETS || amount_units == 0ULL) return -1;
    GsWallet *w = &lg->wallets[to_wallet];
    w->active = 1u;
    w->balance_units += amount_units;
    lg->total_minted += amount_units;
    if (lg->tx_count < GS_MAX_TX_LOG) {
        GsFlowTxFrame *f = &lg->tx_log[lg->tx_count];
        memset(f, 0, sizeof(*f));
        f->magic = 0x47504159u;
        f->version = 0x0200u;
        f->from_wallet = 0u;
        f->to_wallet = to_wallet;
        f->amount_units = amount_units;
        f->hw_monotonic_ns = now_ns;
        memcpy(f->prev_hash, lg->head_hash, 32u);
        gs_sha256((const uint8_t *)f, 96u, f->tx_hash);
        gs_hmac_sha256(lg->secret_key, (const uint8_t *)f, 128u, f->sig_tag);
        memcpy(lg->head_hash, f->tx_hash, 32u);
        lg->tx_count++;
    }
    return 0;
}

int32_t gs_ledger_set_merchant(GsFlowLedger *lg, uint32_t wallet_id, uint32_t is_merchant) {
    if (wallet_id == 0u || wallet_id >= GS_MAX_WALLETS) return -1;
    lg->wallets[wallet_id].is_verified_merchant = is_merchant ? 1u : 0u;
    return 0;
}

int32_t gs_ledger_fund_pool(GsFlowLedger *lg, uint64_t amount_units, uint64_t target_units) {
    if (amount_units == 0ULL) return -1;
    lg->conservation_pool += amount_units;
    lg->total_minted += amount_units;
    lg->pool_target = (target_units > 0ULL) ? target_units : amount_units;
    return 0;
}

/* Living Capital Exemption: lock excess cash into Long-Term Productive Investment (0% Spillway decay!) */
int32_t gs_ledger_lock_long_invest(GsFlowLedger *lg, uint32_t wallet_id, uint64_t amount_units) {
    if (wallet_id == 0u || wallet_id >= GS_MAX_WALLETS || amount_units == 0ULL) return -1;
    GsWallet *w = &lg->wallets[wallet_id];
    if (w->frozen || w->balance_units < amount_units) return -2;
    w->balance_units -= amount_units;
    w->long_invest_units += amount_units;
    /* Productive long-term investment gently improves FlowState x */
    double nx = w->flow.state_x + 0.15;
    w->flow.state_x = (nx > 3.0) ? 3.0 : nx;
    return 0;
}

double gs_ledger_pool_governor(const GsFlowLedger *lg) {
    if (lg->conservation_pool == 0ULL) return 0.0;
    if (lg->pool_target == 0ULL) return 1.0;
    if (lg->conservation_pool >= lg->pool_target) return 1.0;
    return (double)lg->conservation_pool / (double)lg->pool_target;
}

/* Zero-Inflation Monthly UBI Dividend:
 * - Strictly funded from Conservation Pool P (Delta M === 0!)
 * - Honest citizens (malice_strikes < 3, not frozen) receive equal 1/N UBI!
 * - Malicious actors (malice_strikes >= 3 or frozen) have UBI REVOKED (0 T)! */
uint64_t gs_ledger_distribute_ubi(GsFlowLedger *lg, uint32_t max_wallet_id) {
    if (lg->conservation_pool < 20ULL) return 0ULL;
    uint32_t limit = (max_wallet_id > 0u && max_wallet_id < GS_MAX_WALLETS) ? max_wallet_id : (GS_MAX_WALLETS - 1u);
    uint32_t elig = 0u;
    for (uint32_t i = 1u; i <= limit; ++i) {
        GsWallet *w = &lg->wallets[i];
        if (w->active && !w->frozen && !w->is_verified_merchant && w->malice_strikes < 3u) {
            elig++;
        }
    }
    if (elig == 0u) return 0ULL;
    /* Keep 50% strategic airbag floor in Pool P; distribute up to 40% of pool */
    uint64_t budget = (lg->conservation_pool * 35ULL) / 100ULL;
    uint64_t per = budget / (uint64_t)elig;
    if (per == 0ULL) return 0ULL;
    uint64_t paid = 0ULL;
    for (uint32_t i = 1u; i <= limit; ++i) {
        GsWallet *w = &lg->wallets[i];
        if (w->active && !w->frozen && !w->is_verified_merchant && w->malice_strikes < 3u) {
            w->ubi_units += per;
            paid += per;
        }
    }
    lg->conservation_pool -= paid;
    lg->total_ubi_distributed += paid;
    return paid;
}

/* Zener Spillway (Maxwell-Overflow Law):
 * - ALL ordinary wages/savings <= B_free have STRICTLY 0.00% decay!
 * - ALL Long-Term Productive Investments (long_invest_units) have STRICTLY 0.00% decay!
 * - ONLY EXCESS DEAD CASH above B_free (and idle unused UBI) gently overflows into Pool P! */
uint64_t gs_ledger_apply_demurrage(GsFlowLedger *lg, uint32_t rate_bps) {
    if (rate_bps == 0u || rate_bps > 1000u) return 0ULL;
    uint64_t collected = 0ULL;
    uint64_t b_free = lg->b_free_threshold;
    for (uint32_t i = 1u; i < GS_MAX_WALLETS; ++i) {
        GsWallet *w = &lg->wallets[i];
        if (!w->active || w->frozen) continue;
        /* 1. Unused UBI gentle recirculation (15% of idle UBI on low-activity wallets x < 1.2) */
        if (w->ubi_units > 10ULL && w->flow.state_x < 1.20) {
            uint64_t ud = (w->ubi_units * (uint64_t)rate_bps) / 10000ULL;
            if (ud == 0ULL) ud = 1ULL;
            if (ud < w->ubi_units) {
                w->ubi_units -= ud;
                lg->conservation_pool += ud;
                collected += ud;
            }
        }
        /* 2. Zener Spillway: ONLY excess dead cash above B_free (<= B_free pays EXACT 0!) */
        if (w->balance_units > b_free && w->flow.state_x < 1.20) {
            uint64_t excess = w->balance_units - b_free;
            uint64_t spill = (excess * (uint64_t)rate_bps) / 10000ULL;
            if (spill == 0ULL && excess >= 10ULL) spill = 1ULL;
            if (spill > 0ULL && spill < w->balance_units) {
                w->balance_units -= spill;
                lg->conservation_pool += spill;
                collected += spill;
            }
        }
    }
    lg->total_demurrage_collected += collected;
    return collected;
}

GsTxReceipt gs_ledger_commit_tx(
    GsFlowLedger *lg,
    uint32_t from_wallet,
    uint32_t to_wallet,
    uint64_t amount_units,
    uint32_t act_kind,
    uint64_t tx_nonce,
    uint64_t hw_now_ns,
    uint32_t measured_rtt_ns,
    int32_t is_nfc,
    int32_t is_offline_voucher,
    uint32_t voucher_counter
) {
    GsTxReceipt rc;
    memset(&rc, 0, sizeof(rc));

    if (from_wallet == 0u || from_wallet >= GS_MAX_WALLETS || to_wallet >= GS_MAX_WALLETS || from_wallet == to_wallet || amount_units == 0ULL) {
        rc.status = GS_TX_ERR_BAD_WALLET;
        return rc;
    }
    GsWallet *src = &lg->wallets[from_wallet];
    GsWallet *dst = (to_wallet > 0u) ? &lg->wallets[to_wallet] : NULL;

    /* 1. Idempotency Guard */
    if (tx_nonce != 0ULL && nonce_seen(lg, tx_nonce)) {
        rc.status = GS_TX_IDEMPOTENT_REPLAY;
        return rc;
    }
    if (src->frozen || (dst != NULL && dst->frozen)) {
        rc.status = GS_TX_ERR_WALLET_FROZEN;
        return rc;
    }

    /* 2. Nanosecond Hardware Clock Distance Bounding */
    if (is_nfc) {
        rc.dist = gs_step_distance_bound(&lg->dist_bound, (double)measured_rtt_ns);
        if (!rc.dist.ok) {
            rc.status = GS_TX_ERR_RELAY_ATTACK;
            return rc;
        }
    } else {
        rc.dist.ok = 1;
        rc.dist.floor_ns = lg->dist_bound.floor_ns;
    }

    /* 3. Offline Voucher Monotonic Counter & Fraud-Proof Slasher */
    if (is_offline_voucher) {
        if (voucher_counter <= src->last_voucher_counter) {
            src->flow.state_x = 0.0;
            src->frozen = 1u;
            src->malice_strikes += 5u;
            lg->fraud_slashed_count++;
            rc.status = GS_TX_ERR_FRAUD_DOUBLE;
            return rc;
        }
        src->last_voucher_counter = voucher_counter;
    }

    /* 4. Dual-Layer Balance Check (spend UBI layer first, then Base layer!) */
    uint64_t total_spendable = src->ubi_units + src->balance_units;
    if (total_spendable < amount_units) {
        rc.status = GS_TX_ERR_INSUFFICIENT;
        return rc;
    }

    /* 5. State-Space Transition + Proof-of-Commerce Ghost-Merchant Check + Extreme Deterrence */
    rc.flow = gs_step_flowstate_coin(&src->flow, to_wallet, act_kind, hw_now_ns, is_nfc);
    double gov = gs_ledger_pool_governor(lg);
    uint64_t friction_units = 0ULL;
    uint64_t bonus_units = 0ULL;

    int32_t ghost_alarm = 0;
    if (dst != NULL && dst->is_verified_merchant) {
        ghost_alarm = check_and_record_merchant_buyer(dst, from_wallet);
    }

    int32_t is_malicious = (rc.flow.friction_ratio > 0.0) || ghost_alarm;
    if (is_malicious) {
        src->malice_strikes++;
        if (ghost_alarm && dst != NULL) {
            dst->malice_strikes++;
            dst->is_ghost_flagged = 1u;
            lg->ghost_caught_count++;
            rc.ghost_detected = 1;
            if (dst->malice_strikes >= 3u) {
                /* Revoke ghost paper-company merchant status & freeze collusion account! */
                dst->is_verified_merchant = 0u;
                dst->frozen = 1u;
            }
        }
        double pen_ratio = calc_extreme_penalty_ratio(src->malice_strikes);
        if (src->malice_strikes >= 3u) {
            src->flow.state_x = 0.0; /* Slashed! */
        }
        friction_units = (uint64_t)((double)amount_units * pen_ratio + 0.5);
        if (friction_units == 0ULL && amount_units > 1ULL) friction_units = 1ULL;
        if (friction_units >= amount_units) friction_units = amount_units - 1ULL;
        rc.penalty_pct = (uint32_t)(pen_ratio * 100.0 + 0.5);
    } else if (rc.flow.bonus_ratio > 0.0 && dst != NULL && lg->conservation_pool > 0ULL &&
               src->is_verified_merchant == 0u && dst->is_verified_merchant == 1u &&
               src->malice_strikes < 3u && dst->is_ghost_flagged == 0u) {
        /* Anti-Sybil + Proof-of-Commerce One-Way Bonus: ONLY honest consumer -> real verified merchant! */
        bonus_units = (uint64_t)((double)amount_units * rc.flow.bonus_ratio * gov + 0.5);
        if (bonus_units > lg->conservation_pool) bonus_units = lg->conservation_pool;
    }

    /* 6. ZERO-INFLATION Dual-Layer Conservation Transfer (Delta M === 0 ALWAYS!) */
    uint64_t from_ubi = (src->ubi_units >= amount_units) ? amount_units : src->ubi_units;
    uint64_t from_base = amount_units - from_ubi;
    src->ubi_units -= from_ubi;
    src->balance_units -= from_base;

    if (dst) {
        dst->active = 1u;
        if (is_nfc) dst->in_person_nfc_count++;
        uint64_t recv_net = amount_units - friction_units + bonus_units;
        dst->balance_units += recv_net;
        if (friction_units > 0ULL) {
            lg->conservation_pool += friction_units;
            lg->total_friction_collected += friction_units;
        }
        if (bonus_units > 0ULL) {
            lg->conservation_pool -= bonus_units;
            lg->total_pool_bonuses_paid += bonus_units;
        }
        rc.receiver_net_units = recv_net;
    } else {
        lg->total_burned += amount_units;
        rc.receiver_net_units = 0ULL;
    }
    rc.friction_units = friction_units;
    rc.governor_gain = gov;

    /* 7. Build Fixed 160-Byte Cryptographic Frame & Append to SHA-256 Hash Chain */
    GsFlowTxFrame *f = &rc.frame;
    f->magic = 0x47504159u;
    f->version = 0x0200u;
    f->flags = (uint16_t)((is_nfc ? 1u : 0u) | (is_offline_voucher ? 2u : 0u));
    f->from_wallet = from_wallet;
    f->to_wallet = to_wallet;
    f->amount_units = amount_units;
    f->bonus_units = bonus_units;
    f->tx_nonce = tx_nonce;
    f->hw_monotonic_ns = hw_now_ns;
    f->rtt_ns = measured_rtt_ns;
    f->act_kind = act_kind;
    f->voucher_counter = voucher_counter;
    f->state_x_milli = (uint32_t)(rc.flow.x_next * 1000.0 + 0.5);
    memcpy(f->prev_hash, lg->head_hash, 32u);
    gs_sha256((const uint8_t *)f, 96u, f->tx_hash);
    gs_hmac_sha256(lg->secret_key, (const uint8_t *)f, 128u, f->sig_tag);
    memcpy(lg->head_hash, f->tx_hash, 32u);

    if (tx_nonce != 0ULL) nonce_record(lg, tx_nonce);
    if (lg->tx_count < GS_MAX_TX_LOG) {
        lg->tx_log[lg->tx_count++] = *f;
    }
    rc.status = ghost_alarm ? GS_TX_ERR_GHOST_MERCHANT : GS_TX_OK;
    return rc;
}

/* Zero-Human-Trust 4-Axis Anti-Voice-Phishing (Sober-Self Timelock + Mule Escrow + Cascade Hold) */
int32_t gs_ledger_request_cap_raise(
    GsFlowLedger *lg, uint32_t wallet_id, uint64_t new_cap, uint64_t now_ns, uint32_t sensor_hazards
) {
    if (wallet_id == 0u || wallet_id >= GS_MAX_WALLETS || new_cap == 0ULL) return -1;
    if (sensor_hazards != 0u) return GS_TX_ERR_SENSOR_LOCKED;
    GsWallet *w = &lg->wallets[wallet_id];
    w->pending_cap_raise = new_cap;
    w->cap_raise_unlock_ns = now_ns + 72ULL * GS_NS_PER_HOUR;
    return 0;
}

int32_t gs_ledger_apply_cap_raise(
    GsFlowLedger *lg, uint32_t wallet_id, uint64_t now_ns, uint32_t sensor_hazards
) {
    if (wallet_id == 0u || wallet_id >= GS_MAX_WALLETS) return -1;
    if (sensor_hazards != 0u) return GS_TX_ERR_SENSOR_LOCKED;
    GsWallet *w = &lg->wallets[wallet_id];
    if (w->pending_cap_raise == 0ULL) return -2;
    if (now_ns < w->cap_raise_unlock_ns) return -3;
    w->remote_daily_cap = w->pending_cap_raise;
    w->pending_cap_raise = 0ULL;
    w->cap_raise_unlock_ns = 0ULL;
    return 0;
}

GsTxReceipt gs_ledger_send_remote_guarded(
    GsFlowLedger *lg, uint32_t from_wallet, uint32_t to_wallet,
    uint64_t amount_units, uint64_t tx_nonce, uint64_t hw_now_ns, uint32_t sensor_hazards
) {
    GsTxReceipt rc;
    memset(&rc, 0, sizeof(rc));
    if (from_wallet == 0u || from_wallet >= GS_MAX_WALLETS ||
        to_wallet == 0u || to_wallet >= GS_MAX_WALLETS ||
        from_wallet == to_wallet || amount_units == 0ULL) {
        rc.status = GS_TX_ERR_BAD_WALLET;
        return rc;
    }
    if (sensor_hazards != 0u) {
        rc.status = GS_TX_ERR_SENSOR_LOCKED;
        return rc;
    }
    GsWallet *src = &lg->wallets[from_wallet];
    GsWallet *dst = &lg->wallets[to_wallet];
    if (dst->is_verified_merchant && dst->in_person_nfc_count >= 3u && dst->mule_fraud_reports == 0u) {
        return gs_ledger_commit_tx(lg, from_wallet, to_wallet, amount_units, GS_ACT_MARKET,
                                   tx_nonce, hw_now_ns, 0u, 0, 0, 0u);
    }
    uint64_t cap = (src->remote_daily_cap > 0ULL) ? src->remote_daily_cap : lg->remote_unknown_cap_units;
    if (cap > 0ULL && (src->remote_spent_window + amount_units) > cap) {
        rc.status = GS_TX_ERR_VELOCITY_CAP;
        return rc;
    }
    uint64_t spendable = src->ubi_units + src->balance_units;
    if (spendable < amount_units) {
        rc.status = GS_TX_ERR_INSUFFICIENT;
        return rc;
    }
    if (lg->escrow_count >= GS_MAX_ESCROW) {
        rc.status = GS_TX_ERR_BAD_WALLET;
        return rc;
    }
    uint64_t from_ubi = (src->ubi_units >= amount_units) ? amount_units : src->ubi_units;
    uint64_t from_base = amount_units - from_ubi;
    src->ubi_units -= from_ubi;
    src->balance_units -= from_base;
    src->remote_spent_window += amount_units;

    uint32_t eid = lg->escrow_count++;
    GsEscrowSlot *es = &lg->escrows[eid];
    es->escrow_id = eid;
    es->state = (dst->mule_fraud_reports > 0u) ? GS_ESCROW_CASCADE_HELD : GS_ESCROW_ACTIVE;
    es->from_wallet = from_wallet;
    es->to_wallet = to_wallet;
    es->amount_units = amount_units;
    es->created_ns = hw_now_ns;
    es->unlock_ns = hw_now_ns + lg->escrow_delay_ns;

    rc.status = GS_TX_ESCROW_PENDING;
    rc.escrow_id = eid;
    rc.escrow_unlock_ns = es->unlock_ns;
    rc.frame.amount_units = amount_units;
    return rc;
}

int32_t gs_ledger_recall_escrow(GsFlowLedger *lg, uint32_t escrow_id, uint32_t caller_wallet, int32_t report_fraud) {
    if (escrow_id >= lg->escrow_count) return -1;
    GsEscrowSlot *es = &lg->escrows[escrow_id];
    if (es->from_wallet != caller_wallet) return -2;
    if (es->state != GS_ESCROW_ACTIVE && es->state != GS_ESCROW_CASCADE_HELD) return -3;
    lg->wallets[es->from_wallet].balance_units += es->amount_units;
    if (lg->wallets[es->from_wallet].remote_spent_window >= es->amount_units) {
        lg->wallets[es->from_wallet].remote_spent_window -= es->amount_units;
    }
    es->state = GS_ESCROW_RECALLED;
    lg->phishing_escrows_recalled++;
    if (report_fraud) {
        uint32_t mule = es->to_wallet;
        lg->wallets[mule].mule_fraud_reports++;
        for (uint32_t i = 0u; i < lg->escrow_count; ++i) {
            GsEscrowSlot *other = &lg->escrows[i];
            if (other->to_wallet == mule && other->state == GS_ESCROW_ACTIVE) {
                other->state = GS_ESCROW_CASCADE_HELD;
                lg->cascade_victims_protected++;
            }
        }
    }
    return 0;
}

int32_t gs_ledger_settle_escrow(GsFlowLedger *lg, uint32_t escrow_id, uint64_t now_ns) {
    if (escrow_id >= lg->escrow_count) return -1;
    GsEscrowSlot *es = &lg->escrows[escrow_id];
    if (es->state != GS_ESCROW_ACTIVE) return -2;
    if (now_ns < es->unlock_ns) return -3;
    lg->wallets[es->to_wallet].active = 1u;
    lg->wallets[es->to_wallet].balance_units += es->amount_units;
    es->state = GS_ESCROW_SETTLED;
    return 0;
}

int32_t gs_ledger_audit_chain(const GsFlowLedger *lg, int64_t *out_double_entry_diff) {
    /* Strict Zero-Inflation Conservation Law across ALL 3 Layers + Escrow Vault + Pool:
     * sum(base + ubi + long_invest) + sum(active_escrow) + conservation_pool + total_burned === total_minted! */
    uint64_t sum_bal = 0ULL;
    for (uint32_t i = 0u; i < GS_MAX_WALLETS; ++i) {
        sum_bal += lg->wallets[i].balance_units + lg->wallets[i].ubi_units + lg->wallets[i].long_invest_units;
    }
    uint64_t sum_escrow = 0ULL;
    for (uint32_t i = 0u; i < lg->escrow_count; ++i) {
        if (lg->escrows[i].state == GS_ESCROW_ACTIVE || lg->escrows[i].state == GS_ESCROW_CASCADE_HELD) {
            sum_escrow += lg->escrows[i].amount_units;
        }
    }
    int64_t diff = (int64_t)lg->total_minted - (int64_t)(sum_bal + sum_escrow + lg->conservation_pool + lg->total_burned);
    if (out_double_entry_diff) *out_double_entry_diff = diff;
    if (diff != 0 || lg->total_bonus_minted != 0ULL) return -1;

    uint8_t expect_prev[32];
    const char *genesis = "GROUNDPAY-FLOWSTATE-GENESIS-V1";
    gs_sha256((const uint8_t *)genesis, strlen(genesis), expect_prev);
    for (uint32_t i = 0u; i < lg->tx_count; ++i) {
        const GsFlowTxFrame *f = &lg->tx_log[i];
        if (memcmp(f->prev_hash, expect_prev, 32u) != 0) return -2;
        uint8_t h[32], sig[32];
        gs_sha256((const uint8_t *)f, 96u, h);
        if (memcmp(h, f->tx_hash, 32u) != 0) return -3;
        gs_hmac_sha256(lg->secret_key, (const uint8_t *)f, 128u, sig);
        if (memcmp(sig, f->sig_tag, 32u) != 0) return -4;
        memcpy(expect_prev, f->tx_hash, 32u);
    }
    return 0;
}

void gs_ledger_merkle_root(const GsFlowLedger *lg, uint8_t out_root[32]) {
    if (lg->tx_count == 0u) {
        memcpy(out_root, lg->head_hash, 32u);
        return;
    }
    static uint8_t layer_a[GS_MAX_TX_LOG][32];
    static uint8_t layer_b[GS_MAX_TX_LOG][32];
    uint32_t n = lg->tx_count;
    for (uint32_t i = 0u; i < n; ++i) memcpy(layer_a[i], lg->tx_log[i].tx_hash, 32u);
    uint8_t (*cur)[32] = layer_a;
    uint8_t (*nxt)[32] = layer_b;
    while (n > 1u) {
        uint32_t out_n = 0u;
        for (uint32_t i = 0u; i < n; i += 2u) {
            uint8_t pair[64];
            memcpy(pair, cur[i], 32u);
            memcpy(pair + 32, cur[(i + 1u < n) ? (i + 1u) : i], 32u);
            gs_sha256(pair, 64u, nxt[out_n++]);
        }
        uint8_t (*tmp)[32] = cur; cur = nxt; nxt = tmp;
        n = out_n;
    }
    memcpy(out_root, cur[0], 32u);
}
