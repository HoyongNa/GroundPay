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
    /* 18 ms physical ISO-DEP reader margin (real Android HCE/card RTT ~4-14ms; remote relay adds +35-150ms) */
    gs_ledger_init(&g_live, key, 18000000.0);
    uint64_t t0 = gs_read_hw_clock_ns();
    gs_ledger_mint(&g_live, 1u, 500ULL, t0);
    gs_ledger_mint(&g_live, 2u, 500ULL, t0 + 1000ULL);
    gs_ledger_mint(&g_live, 3u, 1000ULL, t0 + 2000ULL);
    gs_ledger_mint(&g_live, 4u, 1000ULL, t0 + 3000ULL);
    gs_ledger_mint(&g_live, 5u, 1000ULL, t0 + 4000ULL);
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
    pthread_mutex_unlock(&g_live_mtx);

    char tx_hex[65];
    gs_hex32(rc.frame.tx_hash, tx_hex);
    char buf[512];
    snprintf(
        buf, sizeof(buf),
        "{\"status\":%d,\"amount\":%llu,\"bonus\":%llu,\"stateX\":%.3f,\"bonusPct\":%.1f,"
        "\"novelty\":%.2f,\"rttUs\":%.1f,\"excessUs\":%.1f,\"frameBytes\":%zu,\"txHash\":\"%.16s\"}",
        (int)rc.status,
        (unsigned long long)rc.frame.amount_units,
        (unsigned long long)rc.frame.bonus_units,
        rc.flow.x_next,
        rc.flow.bonus_ratio * 100.0,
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

    if (!has_frame) {
        return (*env)->NewByteArray(env, 0);
    }
    jbyteArray out = (*env)->NewByteArray(env, (jsize)sizeof(GsFlowTxFrame));
    if (out != NULL) {
        (*env)->SetByteArrayRegion(env, out, 0, (jsize)sizeof(GsFlowTxFrame), (const jbyte *)&copy);
    }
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
    f.version = 0x0100u;
    f.flags = 3u; /* NFC + Offline Voucher */
    f.from_wallet = (uint32_t)fromId;
    f.to_wallet = (uint32_t)toId;
    f.amount_units = (amount > 0) ? (uint64_t)amount : 20ULL;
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
    if (out != NULL) {
        (*env)->SetByteArrayRegion(env, out, 0, (jsize)sizeof(GsFlowTxFrame), (const jbyte *)&f);
    }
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
    GsTxReceipt rc = gs_ledger_commit_tx(
        &g_live,
        f.from_wallet,
        f.to_wallet,
        f.amount_units,
        f.act_kind,
        f.tx_nonce,
        gs_read_hw_clock_ns(),
        rtt32,
        1,
        (f.flags & 2u) ? 1 : 0,
        f.voucher_counter
    );
    pthread_mutex_unlock(&g_live_mtx);

    char buf[384];
    snprintf(
        buf, sizeof(buf),
        "{\"status\":%d,\"from\":%u,\"to\":%u,\"amount\":%llu,\"bonus\":%llu,\"rttUs\":%.1f,\"stateX\":%.3f}",
        (int)rc.status, f.from_wallet, f.to_wallet,
        (unsigned long long)rc.frame.amount_units,
        (unsigned long long)rc.frame.bonus_units,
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

    int pos = snprintf(
        out, sizeof(out),
        "{\"ok\":true,\"frameBytes\":%zu,\"txCount\":%u,\"auditOk\":%s,\"doubleEntryDiff\":%lld,"
        "\"totalMinted\":%llu,\"totalBonus\":%llu,\"floorUs\":%.1f,\"relayBlocked\":%u,\"fraudSlashed\":%u,"
        "\"merkleRoot\":\"%s\",\"wallets\":[",
        sizeof(GsFlowTxFrame),
        g_live.tx_count,
        (audit_rc == 0 && diff == 0) ? "true" : "false",
        (long long)diff,
        (unsigned long long)g_live.total_minted,
        (unsigned long long)g_live.total_bonus_minted,
        g_live.dist_bound.floor_ns / 1000.0,
        g_live.dist_bound.relay_reject_count,
        g_live.fraud_slashed_count,
        mhex
    );
    for (uint32_t i = 1u; i <= 5u; ++i) {
        const GsWallet *w = &g_live.wallets[i];
        pos += snprintf(
            out + pos, sizeof(out) - (size_t)pos,
            "%s{\"id\":%u,\"bal\":%llu,\"x\":%.3f,\"frozen\":%s,\"wash\":%u,\"vc\":%u}",
            (i > 1u) ? "," : "",
            w->wallet_id,
            (unsigned long long)w->balance_units,
            w->flow.state_x,
            w->frozen ? "true" : "false",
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
    for (uint32_t w = 1u; w <= 50u; ++w) {
        gs_ledger_mint(&g_bench, w, 100000ULL, t_base + w * 1000ULL);
    }

    uint64_t clean_rtt = 380400ULL;
    for (int i = 0; i < 10; ++i) {
        clean_rtt = gs_capture_nfc_tap_rtt_ns(0ULL, &cntvct_used);
        gs_ledger_commit_tx(&g_bench, 1u, (uint32_t)(10 + i), 100ULL, GS_ACT_MARKET,
            (uint64_t)(100 + i), t_base + (uint64_t)(i + 1) * 500000000ULL, (uint32_t)clean_rtt, 1, 0, 0u);
    }

    int relay_blocked = 0;
    for (int i = 0; i < 10; ++i) {
        uint64_t relay_rtt = gs_capture_nfc_tap_rtt_ns(4500000ULL, &cntvct_used);
        GsTxReceipt r = gs_ledger_commit_tx(&g_bench, 2u, 20u, 100ULL, GS_ACT_MARKET,
            (uint64_t)(200 + i), t_base + (uint64_t)(20 + i) * 500000000ULL, (uint32_t)relay_rtt, 1, 0, 0u);
        if (r.status == GS_TX_ERR_RELAY_ATTACK) relay_blocked++;
    }

    for (int i = 0; i < 50; ++i) {
        gs_ledger_commit_tx(&g_bench, 3u, 4u, 10ULL, GS_ACT_SERVICE,
            (uint64_t)(300 + i), t_base + (uint64_t)(50 + i) * 500000000ULL, (uint32_t)clean_rtt, 1, 0, 0u);
    }
    uint32_t wash_blocked = g_bench.wallets[3].flow.wash_blocked_count;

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

    uint64_t b0 = gs_read_hw_clock_ns();
    uint32_t ok_5k = 0u;
    for (uint32_t i = 0u; i < 5000u; ++i) {
        GsTxReceipt r = gs_ledger_commit_tx(&g_bench, 10u + (i % 30u), 40u + ((i * 7u) % 10u), 10ULL, (i % 4u),
            (uint64_t)(100000u + i), b0 + (uint64_t)i * 250000000ULL, (uint32_t)clean_rtt, 1, 0, 0u);
        if (r.status == GS_TX_OK) ok_5k++;
    }
    uint64_t b1 = gs_read_hw_clock_ns();
    double bench_ms = (double)(b1 - b0) / 1e6;
    double tps = (bench_ms > 0.0) ? ((double)ok_5k * 1000.0 / bench_ms) : 0.0;
    double us_tx = (ok_5k > 0u) ? ((double)(b1 - b0) / 1000.0 / (double)ok_5k) : 0.0;

    int64_t diff = -999;
    int32_t audit_rc = gs_ledger_audit_chain(&g_bench, &diff);
    uint8_t mroot[32];
    gs_ledger_merkle_root(&g_bench, mroot);
    char mhex[65];
    gs_hex32(mroot, mhex);

    char buf[512];
    snprintf(
        buf, sizeof(buf),
        "{\"ok\":%s,\"tps\":%.0f,\"usPerTx\":%.2f,\"benchMs\":%.2f,\"cntvct\":%u,"
        "\"relayBlocked\":%d,\"washBlocked\":%u,\"replayCaught\":%d,\"fraudOk\":%s,"
        "\"auditOk\":%s,\"diff\":%lld,\"merkleRoot\":\"%.20s\"}",
        (audit_rc == 0 && relay_blocked == 10 && fraud_ok && ok_5k == 5000u) ? "true" : "false",
        tps, us_tx, bench_ms, cntvct_used,
        relay_blocked, wash_blocked, replay_caught,
        fraud_ok ? "true" : "false",
        (audit_rc == 0 && diff == 0) ? "true" : "false",
        (long long)diff,
        mhex
    );
    return (*env)->NewStringUTF(env, buf);
}
