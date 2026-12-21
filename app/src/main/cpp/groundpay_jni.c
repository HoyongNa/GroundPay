#include <jni.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "capture_nfc_tap.h"
#include "gs_flowstate_ledger.h"

static GsFlowLedger g_live;
static GsFlowLedger g_bench;
static int32_t g_inited = 0;
static pthread_mutex_t g_live_mtx = PTHREAD_MUTEX_INITIALIZER;

static void fill_default_key(uint8_t key[32]) {
    for (int i = 0; i < 32; ++i) {
        key[i] = (uint8_t)(0xA5u ^ (uint8_t)(i * 13 + 7));
    }
}

static void ensure_inited_locked(void) {
    if (g_inited) return;
    uint8_t key[32];
    fill_default_key(key);
    gs_ledger_init(&g_live, key, 18000000.0);
    g_live.b_free_threshold = 700ULL; /* Ordinary citizens <= 700 T pay 0.00% Spillway decay! */
    uint64_t t0 = gs_read_hw_clock_ns();
    /* Fixed 6,000 T Genesis Supply (Delta M === 0!):
     * 1: 서민(나) 500T (<= B_free 700T -> 감가 0원!)
     * 2: 자산가 1,500T (> B_free -> 미투자 초과분만 여수로, 장기투자 예치 시 0원 면제!)
     * 3: 동네빵집(인증상점) 900T
     * 4: 서점·학원(인증상점) 800T
     * 5: 로컬카페(인증상점) 800T
     * 6: 유령회사(페이퍼컴퍼니 테스트용) 300T
     * + Conservation Pool & Recession Airbag: 1,200T -> Total EXACT 6,000T! */
    gs_ledger_mint(&g_live, 1u, 500ULL, t0);
    gs_ledger_mint(&g_live, 2u, 1500ULL, t0 + 1000ULL);
    gs_ledger_mint(&g_live, 3u, 900ULL, t0 + 2000ULL);
    gs_ledger_mint(&g_live, 4u, 800ULL, t0 + 3000ULL);
    gs_ledger_mint(&g_live, 5u, 800ULL, t0 + 4000ULL);
    gs_ledger_mint(&g_live, 6u, 300ULL, t0 + 5000ULL);
    gs_ledger_set_merchant(&g_live, 3u, 1u);
    gs_ledger_set_merchant(&g_live, 4u, 1u);
    gs_ledger_set_merchant(&g_live, 5u, 1u);
    gs_ledger_set_merchant(&g_live, 6u, 1u); /* Starts posing as merchant -> Proof-of-Commerce catches it! */
    gs_ledger_fund_pool(&g_live, 1200ULL, 1000ULL);
    g_live.wallets[1].flow.state_x = 1.65;
    g_live.wallets[2].flow.state_x = 0.35;
    g_inited = 1;
}

JNIEXPORT void JNICALL
Java_ai_groundstudio_pay_GroundPayNative_nativeInit(JNIEnv *env, jclass cls) {
    (void)env; (void)cls;
    pthread_mutex_lock(&g_live_mtx);
    g_inited = 0;
    ensure_inited_locked();
    pthread_mutex_unlock(&g_live_mtx);
}

JNIEXPORT jlong JNICALL
Java_ai_groundstudio_pay_GroundPayNative_nativeReadHwClockNs(JNIEnv *env, jclass cls) {
    (void)env; (void)cls;
    return (jlong)gs_read_hw_clock_ns();
}

JNIEXPORT jlong JNICALL
Java_ai_groundstudio_pay_GroundPayNative_nativeCaptureTapRttNs(JNIEnv *env, jclass cls, jlong extraNs) {
    (void)env; (void)cls;
    uint32_t used = 0u;
    uint64_t ext = (extraNs > 0) ? (uint64_t)extraNs : 0ULL;
    return (jlong)gs_capture_nfc_tap_rtt_ns(ext, &used);
}

JNIEXPORT jstring JNICALL
Java_ai_groundstudio_pay_GroundPayNative_nativeApplyDemurrage(JNIEnv *env, jclass cls, jint rateBps) {
    (void)cls;
    pthread_mutex_lock(&g_live_mtx);
    ensure_inited_locked();
    uint32_t bps = (rateBps > 0 && rateBps <= 1000) ? (uint32_t)rateBps : 300u;
    uint64_t w1_before = g_live.wallets[1].balance_units;
    uint64_t collected = gs_ledger_apply_demurrage(&g_live, bps);
    uint64_t w1_decay = w1_before - g_live.wallets[1].balance_units;
    uint64_t pool = g_live.conservation_pool;
    double gov = gs_ledger_pool_governor(&g_live);
    pthread_mutex_unlock(&g_live_mtx);

    char buf[320];
    snprintf(
        buf, sizeof(buf),
        "{\"ok\":true,\"rateBps\":%u,\"collected\":%llu,\"workerDecay\":%llu,\"conservationPool\":%llu,\"governorPct\":%.1f}",
        bps, (unsigned long long)collected, (unsigned long long)w1_decay, (unsigned long long)pool, gov * 100.0
    );
    return (*env)->NewStringUTF(env, buf);
}

JNIEXPORT jstring JNICALL
Java_ai_groundstudio_pay_GroundPayNative_nativeDistributeUbi(JNIEnv *env, jclass cls) {
    (void)cls;
    pthread_mutex_lock(&g_live_mtx);
    ensure_inited_locked();
    uint64_t paid = gs_ledger_distribute_ubi(&g_live, 6u);
    uint64_t w1_ubi = g_live.wallets[1].ubi_units;
    uint64_t w2_ubi = g_live.wallets[2].ubi_units;
    uint64_t pool = g_live.conservation_pool;
    pthread_mutex_unlock(&g_live_mtx);

    char buf[256];
    snprintf(
        buf, sizeof(buf),
        "{\"ok\":true,\"paid\":%llu,\"w1Ubi\":%llu,\"w2Ubi\":%llu,\"conservationPool\":%llu}",
        (unsigned long long)paid, (unsigned long long)w1_ubi, (unsigned long long)w2_ubi, (unsigned long long)pool
    );
    return (*env)->NewStringUTF(env, buf);
}

JNIEXPORT jstring JNICALL
Java_ai_groundstudio_pay_GroundPayNative_nativeLockLongInvest(JNIEnv *env, jclass cls, jint walletId, jlong amount) {
    (void)cls;
    pthread_mutex_lock(&g_live_mtx);
    ensure_inited_locked();
    int32_t rc = gs_ledger_lock_long_invest(&g_live, (uint32_t)walletId, (amount > 0) ? (uint64_t)amount : 100ULL);
    uint64_t base_now = (walletId >= 1 && walletId <= 6) ? g_live.wallets[walletId].balance_units : 0ULL;
    uint64_t long_now = (walletId >= 1 && walletId <= 6) ? g_live.wallets[walletId].long_invest_units : 0ULL;
    pthread_mutex_unlock(&g_live_mtx);

    char buf[256];
    snprintf(
        buf, sizeof(buf),
        "{\"ok\":%s,\"rc\":%d,\"walletId\":%d,\"baseBal\":%llu,\"longInvest\":%llu}",
        (rc == 0) ? "true" : "false", (int)rc, (int)walletId,
        (unsigned long long)base_now, (unsigned long long)long_now
    );
    return (*env)->NewStringUTF(env, buf);
}

JNIEXPORT jstring JNICALL
Java_ai_groundstudio_pay_GroundPayNative_nativeCommitTx(
    JNIEnv *env, jclass cls,
    jint fromId, jint toId, jlong amount, jint actKind,
    jlong nonce, jlong rttNs, jboolean isNfc, jboolean isOffline, jint voucherCounter
) {
    (void)cls;
    pthread_mutex_lock(&g_live_mtx);
    ensure_inited_locked();
    uint64_t now_ns = gs_read_hw_clock_ns();
    uint32_t rtt32 = (rttNs > 0 && rttNs < 0x7FFFFFFFLL) ? (uint32_t)rttNs : 380400u;
    GsTxReceipt rc = gs_ledger_commit_tx(
        &g_live,
        (uint32_t)fromId,
        (uint32_t)toId,
        (amount > 0) ? (uint64_t)amount : 1ULL,
        (uint32_t)actKind,
        (uint64_t)nonce,
        now_ns,
        rtt32,
        isNfc ? 1 : 0,
        isOffline ? 1 : 0,
        (uint32_t)voucherCounter
    );
    uint64_t pool_after = g_live.conservation_pool;
    int to_merchant = (toId >= 1 && toId < (jint)GS_MAX_WALLETS) ? (int)g_live.wallets[toId].is_verified_merchant : 0;
    uint32_t strikes = (fromId >= 1 && fromId < (jint)GS_MAX_WALLETS) ? g_live.wallets[fromId].malice_strikes : 0u;
    pthread_mutex_unlock(&g_live_mtx);

    char tx_hex[65];
    gs_hex32(rc.frame.tx_hash, tx_hex);
    char buf[700];
    snprintf(
        buf, sizeof(buf),
        "{\"status\":%d,\"amount\":%llu,\"bonus\":%llu,\"friction\":%llu,\"penaltyPct\":%u,\"strikes\":%u,"
        "\"ghostDetected\":%s,\"receiverNet\":%llu,\"toMerchant\":%s,\"governorPct\":%.1f,\"poolAfter\":%llu,"
        "\"stateX\":%.3f,\"bonusPct\":%.1f,\"novelty\":%.2f,\"rttUs\":%.1f,\"excessUs\":%.1f,\"frameBytes\":%zu,\"txHash\":\"%.16s\"}",
        (int)rc.status,
        (unsigned long long)rc.frame.amount_units,
        (unsigned long long)rc.frame.bonus_units,
        (unsigned long long)rc.friction_units,
        rc.penalty_pct,
        strikes,
        rc.ghost_detected ? "true" : "false",
        (unsigned long long)rc.receiver_net_units,
        to_merchant ? "true" : "false",
        rc.governor_gain * 100.0,
        (unsigned long long)pool_after,
        rc.flow.x_next,
        rc.flow.bonus_ratio * rc.governor_gain * 100.0,
        rc.flow.novelty,
        (double)rtt32 / 1000.0,
        rc.dist.excess_ns / 1000.0,
        sizeof(GsFlowTxFrame),
        tx_hex
    );
    return (*env)->NewStringUTF(env, buf);
}

JNIEXPORT jbyteArray JNICALL
Java_ai_groundstudio_pay_GroundPayNative_nativeGetLastFrame160(JNIEnv *env, jclass cls) {
    (void)cls;
    GsFlowTxFrame copy;
    int has_frame = 0;
    pthread_mutex_lock(&g_live_mtx);
    ensure_inited_locked();
    if (g_live.tx_count > 0u) {
        uint32_t idx = (g_live.tx_count - 1u) % GS_MAX_TX_LOG;
        copy = g_live.tx_log[idx];
        has_frame = 1;
    }
    pthread_mutex_unlock(&g_live_mtx);

    if (!has_frame) return (*env)->NewByteArray(env, 0);
    jbyteArray out = (*env)->NewByteArray(env, (jsize)sizeof(GsFlowTxFrame));
    if (out != NULL) (*env)->SetByteArrayRegion(env, out, 0, (jsize)sizeof(GsFlowTxFrame), (const jbyte *)&copy);
    return out;
}

JNIEXPORT jbyteArray JNICALL
Java_ai_groundstudio_pay_GroundPayNative_nativeBuildHceVoucher160(
    JNIEnv *env, jclass cls, jint fromId, jint toId, jlong amount, jint actKind
) {
    (void)cls;
    GsFlowTxFrame f;
    memset(&f, 0, sizeof(f));
    pthread_mutex_lock(&g_live_mtx);
    ensure_inited_locked();
    uint64_t now_ns = gs_read_hw_clock_ns();
    GsWallet *w = (fromId >= 1 && fromId < (jint)GS_MAX_WALLETS) ? &g_live.wallets[fromId] : &g_live.wallets[1];
    f.magic = 0x47504159u;
    f.version = 0x0200u;
    f.flags = 3u;
    f.from_wallet = (uint32_t)fromId;
    f.to_wallet = (uint32_t)toId;
    f.amount_units = (amount > 0) ? (uint64_t)amount : 100ULL;
    f.tx_nonce = now_ns ^ ((uint64_t)fromId << 48);
    f.hw_monotonic_ns = now_ns;
    f.act_kind = (uint32_t)actKind;
    f.voucher_counter = w->last_voucher_counter + 1u;
    f.state_x_milli = (uint32_t)(w->flow.state_x * 1000.0 + 0.5);
    memcpy(f.prev_hash, g_live.head_hash, 32u);
    gs_sha256((const uint8_t *)&f, 96u, f.tx_hash);
    gs_hmac_sha256(g_live.secret_key, (const uint8_t *)&f, 128u, f.sig_tag);
    pthread_mutex_unlock(&g_live_mtx);

    jbyteArray out = (*env)->NewByteArray(env, (jsize)sizeof(GsFlowTxFrame));
    if (out != NULL) (*env)->SetByteArrayRegion(env, out, 0, (jsize)sizeof(GsFlowTxFrame), (const jbyte *)&f);
    return out;
}

JNIEXPORT jstring JNICALL
Java_ai_groundstudio_pay_GroundPayNative_nativeVerifyIncoming160(
    JNIEnv *env, jclass cls, jbyteArray frameBytes, jlong measuredRttNs
) {
    (void)cls;
    if (frameBytes == NULL || (*env)->GetArrayLength(env, frameBytes) != (jsize)sizeof(GsFlowTxFrame)) {
        return (*env)->NewStringUTF(env, "{\"status\":-6,\"error\":\"bad_frame_size\"}");
    }
    GsFlowTxFrame f;
    (*env)->GetByteArrayRegion(env, frameBytes, 0, (jsize)sizeof(GsFlowTxFrame), (jbyte *)&f);
    if (f.magic != 0x47504159u) {
        return (*env)->NewStringUTF(env, "{\"status\":-6,\"error\":\"bad_magic\"}");
    }

    pthread_mutex_lock(&g_live_mtx);
    ensure_inited_locked();
    uint8_t expect_sig[32];
    gs_hmac_sha256(g_live.secret_key, (const uint8_t *)&f, 128u, expect_sig);
    if (memcmp(expect_sig, f.sig_tag, 32u) != 0) {
        pthread_mutex_unlock(&g_live_mtx);
        return (*env)->NewStringUTF(env, "{\"status\":-6,\"error\":\"bad_signature\"}");
    }
    uint32_t rtt32 = (measuredRttNs > 0 && measuredRttNs < 0x7FFFFFFFLL) ? (uint32_t)measuredRttNs : 380400u;
    /* Receiver-side perspective: credit local Wallet 1 (Me) from remote peer Wallet 2 */
    GsTxReceipt rc = gs_ledger_commit_tx(
        &g_live, 2u, 1u, f.amount_units, GS_ACT_TRANSFER,
        f.tx_nonce, gs_read_hw_clock_ns(), rtt32, 1, (f.flags & 2u) ? 1 : 0, f.voucher_counter
    );
    pthread_mutex_unlock(&g_live_mtx);

    char buf[448];
    snprintf(
        buf, sizeof(buf),
        "{\"status\":%d,\"from\":%u,\"to\":%u,\"amount\":%llu,\"bonus\":%llu,\"friction\":%llu,\"receiverNet\":%llu,\"rttUs\":%.1f,\"stateX\":%.3f}",
        (int)rc.status, f.from_wallet, f.to_wallet,
        (unsigned long long)rc.frame.amount_units,
        (unsigned long long)rc.frame.bonus_units,
        (unsigned long long)rc.friction_units,
        (unsigned long long)rc.receiver_net_units,
        (double)rtt32 / 1000.0,
        rc.flow.x_next
    );
    return (*env)->NewStringUTF(env, buf);
}

JNIEXPORT jstring JNICALL
Java_ai_groundstudio_pay_GroundPayNative_nativeGetStateJson(JNIEnv *env, jclass cls) {
    (void)cls;
    char out[4096];
    pthread_mutex_lock(&g_live_mtx);
    ensure_inited_locked();
    int64_t diff = 0;
    int32_t audit_rc = gs_ledger_audit_chain(&g_live, &diff);
    uint8_t mroot[32];
    gs_ledger_merkle_root(&g_live, mroot);
    char mhex[65];
    gs_hex32(mroot, mhex);
    double gov = gs_ledger_pool_governor(&g_live);

    int pos = snprintf(
        out, sizeof(out),
        "{\"ok\":true,\"frameBytes\":%zu,\"txCount\":%u,\"auditOk\":%s,\"doubleEntryDiff\":%lld,"
        "\"totalMinted\":%llu,\"inflationMinted\":%llu,\"conservationPool\":%llu,\"poolTarget\":%llu,"
        "\"bFree\":%llu,\"governorPct\":%.1f,\"totalDemurrage\":%llu,\"totalFriction\":%llu,"
        "\"totalPoolBonus\":%llu,\"totalUbi\":%llu,\"ghostCaught\":%u,"
        "\"floorUs\":%.1f,\"relayBlocked\":%u,\"fraudSlashed\":%u,\"merkleRoot\":\"%s\",\"wallets\":[",
        sizeof(GsFlowTxFrame),
        g_live.tx_count,
        (audit_rc == 0 && diff == 0 && g_live.total_bonus_minted == 0ULL) ? "true" : "false",
        (long long)diff,
        (unsigned long long)g_live.total_minted,
        (unsigned long long)g_live.total_bonus_minted,
        (unsigned long long)g_live.conservation_pool,
        (unsigned long long)g_live.pool_target,
        (unsigned long long)g_live.b_free_threshold,
        gov * 100.0,
        (unsigned long long)g_live.total_demurrage_collected,
        (unsigned long long)g_live.total_friction_collected,
        (unsigned long long)g_live.total_pool_bonuses_paid,
        (unsigned long long)g_live.total_ubi_distributed,
        g_live.ghost_caught_count,
        g_live.dist_bound.floor_ns / 1000.0,
        g_live.dist_bound.relay_reject_count,
        g_live.fraud_slashed_count,
        mhex
    );
    for (uint32_t i = 1u; i <= 6u; ++i) {
        const GsWallet *w = &g_live.wallets[i];
        pos += snprintf(
            out + pos, sizeof(out) - (size_t)pos,
            "%s{\"id\":%u,\"bal\":%llu,\"ubi\":%llu,\"longInv\":%llu,\"x\":%.3f,\"frozen\":%s,"
            "\"merchant\":%s,\"ghost\":%s,\"strikes\":%u,\"wash\":%u,\"vc\":%u}",
            (i > 1u) ? "," : "",
            w->wallet_id,
            (unsigned long long)w->balance_units,
            (unsigned long long)w->ubi_units,
            (unsigned long long)w->long_invest_units,
            w->flow.state_x,
            w->frozen ? "true" : "false",
            w->is_verified_merchant ? "true" : "false",
            w->is_ghost_flagged ? "true" : "false",
            w->malice_strikes,
            w->flow.wash_blocked_count,
            w->last_voucher_counter
        );
    }
    snprintf(out + pos, sizeof(out) - (size_t)pos, "]}");
    pthread_mutex_unlock(&g_live_mtx);
    return (*env)->NewStringUTF(env, out);
}

JNIEXPORT jstring JNICALL
Java_ai_groundstudio_pay_GroundPayNative_nativeRunChaosBench(JNIEnv *env, jclass cls) {
    (void)cls;
    uint8_t key[32];
    fill_default_key(key);
    gs_ledger_init(&g_bench, key, 800000.0);

    uint32_t cntvct_used = 0u;
    uint64_t t_base = gs_read_hw_clock_ns();
    for (uint32_t w = 1u; w <= 52u; ++w) {
        gs_ledger_mint(&g_bench, w, 100000ULL, t_base + w * 1000ULL);
    }
    g_bench.b_free_threshold = 50000ULL;
    for (uint32_t m = 10u; m <= 19u; ++m) gs_ledger_set_merchant(&g_bench, m, 1u);
    for (uint32_t m = 40u; m <= 50u; ++m) gs_ledger_set_merchant(&g_bench, m, 1u);
    gs_ledger_set_merchant(&g_bench, 52u, 1u);
    gs_ledger_fund_pool(&g_bench, 100000ULL, 100000ULL);
    uint64_t genesis_supply = g_bench.total_minted;

    uint64_t clean_rtt = 380400ULL;
    uint64_t max_100_recv = 0ULL;
    for (int i = 0; i < 10; ++i) {
        clean_rtt = gs_capture_nfc_tap_rtt_ns(0ULL, &cntvct_used);
        GsTxReceipt r = gs_ledger_commit_tx(&g_bench, 1u, (uint32_t)(10 + i), 100ULL, GS_ACT_SERVICE,
            (uint64_t)(100 + i), t_base + (uint64_t)(i + 1) * 500000000ULL, (uint32_t)clean_rtt, 1, 0, 0u);
        if (r.receiver_net_units > max_100_recv) max_100_recv = r.receiver_net_units;
    }

    int relay_blocked = 0;
    for (int i = 0; i < 10; ++i) {
        uint64_t relay_rtt = gs_capture_nfc_tap_rtt_ns(4500000ULL, &cntvct_used);
        GsTxReceipt r = gs_ledger_commit_tx(&g_bench, 2u, 20u, 100ULL, GS_ACT_MARKET,
            (uint64_t)(200 + i), t_base + (uint64_t)(20 + i) * 500000000ULL, (uint32_t)relay_rtt, 1, 0, 0u);
        if (r.status == GS_TX_ERR_RELAY_ATTACK) relay_blocked++;
    }

    uint64_t pair_before = g_bench.wallets[3].balance_units + g_bench.wallets[4].balance_units;
    uint32_t max_pen = 0u;
    for (int i = 0; i < 50; ++i) {
        GsTxReceipt wr = gs_ledger_commit_tx(&g_bench, 3u, 4u, 100ULL, GS_ACT_SERVICE,
            (uint64_t)(300 + i), t_base + (uint64_t)(50 + i) * 500000000ULL, (uint32_t)clean_rtt, 1, 0, 0u);
        if (wr.penalty_pct > max_pen) max_pen = wr.penalty_pct;
    }
    uint64_t pair_after = g_bench.wallets[3].balance_units + g_bench.wallets[4].balance_units;
    uint32_t wash_blocked = g_bench.wallets[3].flow.wash_blocked_count;
    int wash_loses = (pair_after < pair_before && max_pen == 50u && g_bench.total_friction_collected > 0ULL);

    /* Ghost Paper-Company Merchant Attack */
    int ghost_caught = 0;
    for (int g = 0; g < 6; ++g) {
        GsTxReceipt gr = gs_ledger_commit_tx(&g_bench, 51u, 52u, 200ULL, GS_ACT_MARKET,
            (uint64_t)(66000 + g), t_base + 130000000000ULL + (uint64_t)g * 500000000ULL,
            (uint32_t)clean_rtt, 1, 0, 0u);
        if (gr.status == GS_TX_ERR_GHOST_MERCHANT || gr.ghost_detected) ghost_caught++;
    }
    int ghost_ok = (ghost_caught >= 2 && g_bench.wallets[52].frozen == 1u);

    uint64_t sybil_bonus = 0ULL;
    for (uint32_t s = 0u; s < 10u; ++s) {
        uint32_t sw = 21u + s;
        uint32_t dw = 21u + ((s + 1u) % 10u);
        g_bench.wallets[sw].flow.state_x = 2.5;
        GsTxReceipt sr = gs_ledger_commit_tx(&g_bench, sw, dw, 100ULL, GS_ACT_SERVICE,
            (uint64_t)(77000u + s), t_base + 150000000000ULL + (uint64_t)s * 500000000ULL,
            (uint32_t)clean_rtt, 1, 0, 0u);
        sybil_bonus += sr.frame.bonus_units;
    }
    int sybil_immune = (sybil_bonus == 0ULL);

    int replay_caught = 0;
    for (int i = 0; i < 10; ++i) {
        GsTxReceipt r = gs_ledger_commit_tx(&g_bench, 5u, 6u, 500ULL, GS_ACT_TRANSFER,
            999001ULL, t_base + 90000000000ULL + (uint64_t)i * 300000000ULL, (uint32_t)clean_rtt, 1, 0, 0u);
        if (r.status == GS_TX_IDEMPOTENT_REPLAY) replay_caught++;
    }

    gs_ledger_commit_tx(&g_bench, 7u, 8u, 200ULL, GS_ACT_LEARNING,
        888001ULL, t_base + 120000000000ULL, (uint32_t)clean_rtt, 1, 1, 1u);
    GsTxReceipt ds = gs_ledger_commit_tx(&g_bench, 7u, 9u, 200ULL, GS_ACT_MARKET,
        888002ULL, t_base + 121000000000ULL, (uint32_t)clean_rtt, 1, 1, 1u);
    int fraud_ok = (ds.status == GS_TX_ERR_FRAUD_DOUBLE && g_bench.wallets[7].frozen == 1u);

    gs_ledger_lock_long_invest(&g_bench, 2u, 60000ULL);
    uint64_t dem_col = gs_ledger_apply_demurrage(&g_bench, 150u);
    uint64_t ubi_col = gs_ledger_distribute_ubi(&g_bench, 39u);
    int asym_ok = (ubi_col > 0ULL && g_bench.wallets[1].ubi_units > 0ULL && g_bench.wallets[3].ubi_units == 0ULL);

    uint64_t b0 = gs_read_hw_clock_ns();
    uint32_t ok_5k = 0u;
    for (uint32_t i = 0u; i < 5000u; ++i) {
        GsTxReceipt r = gs_ledger_commit_tx(&g_bench, 10u + (i % 29u), 40u + ((i * 7u) % 10u), 100ULL, (i % 4u),
            (uint64_t)(100000u + i), b0 + (uint64_t)i * 250000000ULL, (uint32_t)clean_rtt, 1, 0, 0u);
        if (r.status == GS_TX_OK) ok_5k++;
    }
    uint64_t b1 = gs_read_hw_clock_ns();
    double bench_ms = (double)(b1 - b0) / 1e6;
    double tps = (bench_ms > 0.0) ? ((double)ok_5k * 1000.0 / bench_ms) : 0.0;
    double us_tx = (ok_5k > 0u) ? ((double)(b1 - b0) / 1000.0 / (double)ok_5k) : 0.0;

    /* Zero-Human-Trust 4-Axis Anti-Voice-Phishing Verification inside Chaos Bench */
    uint64_t ph_t = t_base + 200000000000ULL;
    GsTxReceipt ph_call = gs_ledger_send_remote_guarded(&g_bench, 1u, 55u, 50ULL, 910001ULL, ph_t, GS_SENSOR_IN_CALL);
    GsTxReceipt ph_scr  = gs_ledger_send_remote_guarded(&g_bench, 1u, 55u, 50ULL, 910002ULL, ph_t + 100ULL, GS_SENSOR_SCREEN);
    GsTxReceipt ph_cap  = gs_ledger_send_remote_guarded(&g_bench, 1u, 55u, 200ULL, 910003ULL, ph_t + 200ULL, 0u);
    int32_t ph_req = gs_ledger_request_cap_raise(&g_bench, 1u, 300ULL, ph_t + 300ULL, 0u);
    int32_t ph_early = gs_ledger_apply_cap_raise(&g_bench, 1u, ph_t + 10ULL * GS_NS_PER_HOUR, 0u);
    uint64_t v1_before = g_bench.wallets[1].balance_units;
    GsTxReceipt es1 = gs_ledger_send_remote_guarded(&g_bench, 1u, 55u, 60ULL, 910004ULL, ph_t + 400ULL, 0u);
    GsTxReceipt es2 = gs_ledger_send_remote_guarded(&g_bench, 2u, 55u, 70ULL, 910005ULL, ph_t + 500ULL, 0u);
    int32_t rec1 = gs_ledger_recall_escrow(&g_bench, es1.escrow_id, 1u, 1);
    int32_t blk2 = gs_ledger_settle_escrow(&g_bench, es2.escrow_id, ph_t + 96ULL * GS_NS_PER_HOUR);
    int phish_ok = (ph_call.status == GS_TX_ERR_SENSOR_LOCKED &&
                    ph_scr.status == GS_TX_ERR_SENSOR_LOCKED &&
                    ph_cap.status == GS_TX_ERR_VELOCITY_CAP &&
                    ph_req == 0 && ph_early == -3 &&
                    es1.status == GS_TX_ESCROW_PENDING && es2.status == GS_TX_ESCROW_PENDING &&
                    rec1 == 0 && g_bench.wallets[1].balance_units == v1_before &&
                    blk2 == -2 && g_bench.cascade_victims_protected >= 1u);

    int64_t diff = -999;
    int32_t audit_rc = gs_ledger_audit_chain(&g_bench, &diff);
    uint8_t mroot[32];
    gs_ledger_merkle_root(&g_bench, mroot);
    char mhex[65];
    gs_hex32(mroot, mhex);
    int zero_inf = (g_bench.total_minted == genesis_supply && g_bench.total_bonus_minted == 0ULL && diff == 0 && max_100_recv >= 115ULL && dem_col > 0ULL && wash_loses && sybil_immune && ghost_ok && asym_ok && phish_ok);

    char buf[864];
    snprintf(
        buf, sizeof(buf),
        "{\"ok\":%s,\"tps\":%.0f,\"usPerTx\":%.2f,\"benchMs\":%.2f,\"cntvct\":%u,"
        "\"relayBlocked\":%d,\"washBlocked\":%u,\"washLoses\":%s,\"maxPen\":%u,"
        "\"ghostOk\":%s,\"asymUbiOk\":%s,\"sybilImmune\":%s,\"sybilBonus\":%llu,"
        "\"replayCaught\":%d,\"fraudOk\":%s,\"phishShieldOk\":%s,\"cascadeSaved\":%u,"
        "\"zeroInflationOk\":%s,\"sample100ToRecv\":%llu,\"demurrage\":%llu,\"friction\":%llu,\"poolBonuses\":%llu,"
        "\"auditOk\":%s,\"diff\":%lld,\"merkleRoot\":\"%.20s\"}",
        (audit_rc == 0 && relay_blocked == 10 && fraud_ok && zero_inf && ok_5k == 5000u) ? "true" : "false",
        tps, us_tx, bench_ms, cntvct_used,
        relay_blocked, wash_blocked, wash_loses ? "true" : "false", max_pen,
        ghost_ok ? "true" : "false", asym_ok ? "true" : "false",
        sybil_immune ? "true" : "false", (unsigned long long)sybil_bonus,
        replay_caught,
        fraud_ok ? "true" : "false",
        phish_ok ? "true" : "false",
        g_bench.cascade_victims_protected,
        zero_inf ? "true" : "false",
        (unsigned long long)max_100_recv,
        (unsigned long long)dem_col,
        (unsigned long long)g_bench.total_friction_collected,
        (unsigned long long)g_bench.total_pool_bonuses_paid,
        (audit_rc == 0 && diff == 0) ? "true" : "false",
        (long long)diff,
        mhex
    );
    return (*env)->NewStringUTF(env, buf);
}
