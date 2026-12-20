#include "gs_flowstate_ledger.h"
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

void gs_ledger_init(GsFlowLedger *lg, const uint8_t secret_key[32], double max_relay_excess_ns) {
    memset(lg, 0, sizeof(*lg));
    memcpy(lg->secret_key, secret_key, 32u);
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
        f->version = 0x0110u;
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

double gs_ledger_pool_governor(const GsFlowLedger *lg) {
    if (lg->conservation_pool == 0ULL) return 0.0;
    if (lg->pool_target == 0ULL) return 1.0;
    if (lg->conservation_pool >= lg->pool_target) return 1.0;
    return (double)lg->conservation_pool / (double)lg->pool_target;
}

/* Silvio Gesell Freigeld Demurrage: idle wallets (low state_x) gently recirculate
 * a small fraction into Conservation Pool P. Total supply M stays 100% FIXED! */
uint64_t gs_ledger_apply_demurrage(GsFlowLedger *lg, uint32_t rate_bps) {
    if (rate_bps == 0u || rate_bps > 1000u) return 0ULL;
    uint64_t collected = 0ULL;
    for (uint32_t i = 1u; i < GS_MAX_WALLETS; ++i) {
        GsWallet *w = &lg->wallets[i];
        if (!w->active || w->frozen || w->balance_units <= 20ULL) continue;
        /* High-virtue active spenders (x >= 1.20) are exempt from idle decay! */
        if (w->flow.state_x >= 1.20) continue;
        uint64_t decay = (w->balance_units * (uint64_t)rate_bps) / 10000ULL;
        if (decay == 0ULL) decay = 1ULL;
        if (decay >= w->balance_units) decay = 0ULL;
        if (decay > 0ULL) {
            w->balance_units -= decay;
            lg->conservation_pool += decay;
            collected += decay;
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

    /* 1. Idempotency Guard: repeated tx_nonce -> safe no-op, NEVER double charges! */
    if (tx_nonce != 0ULL && nonce_seen(lg, tx_nonce)) {
        rc.status = GS_TX_IDEMPOTENT_REPLAY;
        return rc;
    }
    if (src->frozen) {
        rc.status = GS_TX_ERR_WALLET_FROZEN;
        return rc;
    }

    /* 2. Nanosecond Hardware Clock Distance Bounding (Relay Attack Shield!) */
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

    /* 3. Offline Cryptographic Voucher Monotonic Counter & Fraud-Proof Slasher */
    if (is_offline_voucher) {
        if (voucher_counter <= src->last_voucher_counter) {
            src->flow.state_x = 0.0;
            src->frozen = 1u;
            lg->fraud_slashed_count++;
            rc.status = GS_TX_ERR_FRAUD_DOUBLE;
            return rc;
        }
        src->last_voucher_counter = voucher_counter;
    }

    /* 4. Balance Check */
    if (src->balance_units < amount_units) {
        rc.status = GS_TX_ERR_INSUFFICIENT;
        return rc;
    }

    /* 5. State-Space Provenance Transition + Zero-Inflation Pool Governor */
    rc.flow = gs_step_flowstate_coin(&src->flow, to_wallet, act_kind, hw_now_ns, is_nfc);
    double gov = gs_ledger_pool_governor(lg);
    uint64_t friction_units = 0ULL;
    uint64_t bonus_units = 0ULL;

    if (rc.flow.friction_ratio > 0.0) {
        friction_units = (uint64_t)((double)amount_units * rc.flow.friction_ratio + 0.5);
        if (friction_units == 0ULL && amount_units > 1ULL) friction_units = 1ULL;
        if (friction_units >= amount_units) friction_units = amount_units - 1ULL;
    } else if (rc.flow.bonus_ratio > 0.0 && dst != NULL && lg->conservation_pool > 0ULL &&
               src->is_verified_merchant == 0u && dst->is_verified_merchant == 1u) {
        /* Anti-Sybil One-Way Rule: Pool bonus (+20%, 100->120) ONLY fires for Consumer -> Verified Merchant!
         * Any N-account Sybil cycle among consumer wallets extracts strictly 0 bonus! */
        bonus_units = (uint64_t)((double)amount_units * rc.flow.bonus_ratio * gov + 0.5);
        if (bonus_units > lg->conservation_pool) bonus_units = lg->conservation_pool;
    }

    /* 6. ZERO-INFLATION Conservation Transfer (Delta M === 0 ALWAYS!):
     *    - Good spend:  src(-100) + Pool(-bonus) -> dst(+(100 + bonus))  [up to 120!]
     *    - Wash/Spam:   src(-100) -> dst(+95) + Pool(+5)                 [collusion loses!]
     *    - Total money minted during transactions = 0 ALWAYS! */
    src->balance_units -= amount_units;
    if (dst) {
        dst->active = 1u;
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
    f->version = 0x0110u;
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
    rc.status = GS_TX_OK;
    return rc;
}

int32_t gs_ledger_audit_chain(const GsFlowLedger *lg, int64_t *out_double_entry_diff) {
    /* 1. Verify Strict Zero-Inflation Conservation Law:
     *    sum(all wallets) + conservation_pool + total_burned == total_minted
     *    AND total_bonus_minted == 0 (0.000% inflation!) */
    uint64_t sum_bal = 0ULL;
    for (uint32_t i = 0u; i < GS_MAX_WALLETS; ++i) {
        sum_bal += lg->wallets[i].balance_units;
    }
    int64_t diff = (int64_t)lg->total_minted - (int64_t)(sum_bal + lg->conservation_pool + lg->total_burned);
    if (out_double_entry_diff) *out_double_entry_diff = diff;
    if (diff != 0 || lg->total_bonus_minted != 0ULL) return -1;

    /* 2. Verify Full SHA-256 Hash Chain + HMAC-SHA256 Auth Tags */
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
