#include "gs_flowstate_ledger.h"
#include "../src_nfc_tap/capture_nfc_tap.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static GsFlowLedger g_ledger;

int main(int argc, char **argv) {
    uint8_t key[32];
    for (int i = 0; i < 32; ++i) key[i] = (uint8_t)(0xA5u ^ (uint8_t)(i * 13 + 7));
    gs_ledger_init(&g_ledger, key, 800000.0); /* 0.8 ms NFC distance bound */

    if (argc >= 2 && strcmp(argv[1], "--chaos-bench") == 0) {
        uint32_t cntvct_used = 0u;
        uint64_t t_base = gs_read_hw_clock_ns();
        /* Mint fixed genesis supply: 50 wallets x 100,000 + Conservation Pool 100,000 */
        for (uint32_t w = 1u; w <= 50u; ++w) {
            gs_ledger_mint(&g_ledger, w, 100000ULL, t_base + w * 1000ULL);
        }
        /* Mark wallets 40..50 & 10..19 as Verified Physical Merchants (consumers 1..9 & 20..39) */
        for (uint32_t m = 10u; m <= 19u; ++m) gs_ledger_set_merchant(&g_ledger, m, 1u);
        for (uint32_t m = 40u; m <= 50u; ++m) gs_ledger_set_merchant(&g_ledger, m, 1u);
        gs_ledger_fund_pool(&g_ledger, 100000ULL, 100000ULL);
        uint64_t genesis_supply = g_ledger.total_minted;

        /* 1. Calibrate NFC distance-bounding floor + verify 100 -> 110..120 Zero-Inflation boost */
        uint64_t clean_rtt = 0ULL;
        uint64_t sample_recv_max = 0ULL;
        for (int i = 0; i < 10; ++i) {
            clean_rtt = gs_capture_nfc_tap_rtt_ns(0ULL, &cntvct_used);
            GsTxReceipt r = gs_ledger_commit_tx(&g_ledger, 1u, (uint32_t)(10 + i), 100ULL, GS_ACT_SERVICE,
                (uint64_t)(100 + i), t_base + (uint64_t)(i + 1) * 500000000ULL, (uint32_t)clean_rtt, 1, 0, 0u);
            if (r.receiver_net_units > sample_recv_max) sample_recv_max = r.receiver_net_units;
        }

        /* 2. Relay Attack Chaos Test (+4.5ms wireless hop) -> MUST BE BLOCKED 10/10 */
        int relay_blocked = 0;
        for (int i = 0; i < 10; ++i) {
            uint64_t relay_rtt = gs_capture_nfc_tap_rtt_ns(4500000ULL, &cntvct_used);
            GsTxReceipt r = gs_ledger_commit_tx(&g_ledger, 2u, 20u, 100ULL, GS_ACT_MARKET,
                (uint64_t)(200 + i), t_base + (uint64_t)(20 + i) * 500000000ULL, (uint32_t)relay_rtt, 1, 0, 0u);
            if (r.status == GS_TX_ERR_RELAY_ATTACK) relay_blocked++;
        }

        /* 3. Wash-Trading Chaos Test (Wallet 3 <-> Wallet 4 repeated 50x) -> 5% friction into Pool P! */
        double wash_x_start = g_ledger.wallets[3].flow.state_x;
        uint64_t pair_before = g_ledger.wallets[3].balance_units + g_ledger.wallets[4].balance_units;
        for (int i = 0; i < 50; ++i) {
            gs_ledger_commit_tx(&g_ledger, 3u, 4u, 100ULL, GS_ACT_SERVICE,
                (uint64_t)(300 + i), t_base + (uint64_t)(50 + i) * 500000000ULL, (uint32_t)clean_rtt, 1, 0, 0u);
        }
        double wash_x_end = g_ledger.wallets[3].flow.state_x;
        uint32_t wash_blocked = g_ledger.wallets[3].flow.wash_blocked_count;
        uint64_t pair_after = g_ledger.wallets[3].balance_units + g_ledger.wallets[4].balance_units;
        int wash_loses_money = (pair_after < pair_before && g_ledger.total_friction_collected > 0ULL);

        /* 4. Duplicate Nonce 10x Replay -> MUST charge exactly 1x */
        uint64_t bal_before = g_ledger.wallets[5].balance_units;
        int replay_caught = 0;
        for (int i = 0; i < 10; ++i) {
            GsTxReceipt r = gs_ledger_commit_tx(&g_ledger, 5u, 6u, 500ULL, GS_ACT_TRANSFER,
                999001ULL, t_base + 90000000000ULL + (uint64_t)i * 300000000ULL, (uint32_t)clean_rtt, 1, 0, 0u);
            if (r.status == GS_TX_IDEMPOTENT_REPLAY) replay_caught++;
        }
        uint64_t bal_after = g_ledger.wallets[5].balance_units;
        int idempotent_ok = (replay_caught == 9 && (bal_before - bal_after) == 500ULL);

        /* 5. Offline Voucher Double-Spend Fraud Proof -> MUST slash state_x=0 & freeze wallet 7 */
        gs_ledger_commit_tx(&g_ledger, 7u, 8u, 200ULL, GS_ACT_LEARNING,
            888001ULL, t_base + 120000000000ULL, (uint32_t)clean_rtt, 1, 1, 1u);
        GsTxReceipt ds = gs_ledger_commit_tx(&g_ledger, 7u, 9u, 200ULL, GS_ACT_MARKET,
            888002ULL, t_base + 121000000000ULL, (uint32_t)clean_rtt, 1, 1, 1u);
        int fraud_slashed_ok = (ds.status == GS_TX_ERR_FRAUD_DOUBLE && g_ledger.wallets[7].frozen == 1u && g_ledger.wallets[7].flow.state_x == 0.0);

        /* 6. Idle Demurrage Recirculation (1.5% -> Conservation Pool P, Delta M === 0!) */
        uint64_t dem_collected = gs_ledger_apply_demurrage(&g_ledger, 150u);

        /* 7. Anti-Sybil 10-Account Ring Cycle Attack (W21->W22->...->W30->W21): MUST extract 0 bonus! */
        uint64_t sybil_bonus_sum = 0ULL;
        for (uint32_t s = 0u; s < 10u; ++s) {
            uint32_t sw = 21u + s;
            uint32_t dw = 21u + ((s + 1u) % 10u);
            g_ledger.wallets[sw].flow.state_x = 2.5; /* Even with maxed state_x! */
            GsTxReceipt sr = gs_ledger_commit_tx(&g_ledger, sw, dw, 100ULL, GS_ACT_SERVICE,
                (uint64_t)(77000u + s), t_base + 150000000000ULL + (uint64_t)s * 500000000ULL,
                (uint32_t)clean_rtt, 1, 0, 0u);
            sybil_bonus_sum += sr.frame.bonus_units;
        }
        int sybil_ring_immune = (sybil_bonus_sum == 0ULL);

        /* 8. High-Throughput 5,000 TX Native C11 0-GC Benchmark */
        uint64_t b0 = gs_read_hw_clock_ns();
        uint32_t ok_5k = 0u;
        for (uint32_t i = 0u; i < 5000u; ++i) {
            uint32_t src_w = 10u + (i % 30u);
            uint32_t dst_w = 40u + ((i * 7u) % 10u);
            GsTxReceipt r = gs_ledger_commit_tx(&g_ledger, src_w, dst_w, 100ULL, (i % 4u),
                (uint64_t)(100000u + i), b0 + (uint64_t)i * 250000000ULL, (uint32_t)clean_rtt, 1, 0, 0u);
            if (r.status == GS_TX_OK) ok_5k++;
        }
        uint64_t b1 = gs_read_hw_clock_ns();
        double bench_ms = (double)(b1 - b0) / 1e6;
        double tps = (bench_ms > 0.0) ? ((double)ok_5k * 1000.0 / bench_ms) : 0.0;
        double us_per_tx = (ok_5k > 0u) ? ((double)(b1 - b0) / 1000.0 / (double)ok_5k) : 0.0;

        /* 8. Full SHA-256 Chain + Zero-Inflation Conservation Audit + Merkle Root */
        uint64_t a0 = gs_read_hw_clock_ns();
        int64_t de_diff = -999;
        int32_t audit_rc = gs_ledger_audit_chain(&g_ledger, &de_diff);
        uint8_t mroot[32];
        gs_ledger_merkle_root(&g_ledger, mroot);
        uint64_t a1 = gs_read_hw_clock_ns();
        char mhex[65];
        gs_hex32(mroot, mhex);
        int zero_inflation_ok = (g_ledger.total_minted == genesis_supply && g_ledger.total_bonus_minted == 0ULL && de_diff == 0 && sample_recv_max >= 115ULL && dem_collected > 0ULL && wash_loses_money && sybil_ring_immune);

        printf(
            "{\"ok\":%s,\"frameBytes\":%zu,\"cntvctHwClock\":%u,\"cleanNfcRttUs\":%.1f,"
            "\"relayBlocked\":%d,\"relayTotal\":10,"
            "\"washStartX\":%.3f,\"washEndX\":%.3f,\"washBlocked\":%u,\"washLosesMoney\":%s,"
            "\"sybilRingImmune\":%s,\"sybilRingBonus\":%llu,"
            "\"idempotentOk\":%s,\"replayCaught\":%d,"
            "\"fraudSlashedOk\":%s,\"fraudSlashedCount\":%u,"
            "\"zeroInflationOk\":%s,\"inflationMinted\":%llu,\"sample100ToRecv\":%llu,"
            "\"conservationPool\":%llu,\"demurrageCollected\":%llu,\"frictionCollected\":%llu,\"poolBonusesPaid\":%llu,"
            "\"benchTxOk\":%u,\"benchMs\":%.2f,\"tps\":%.0f,\"usPerTx\":%.2f,"
            "\"auditOk\":%s,\"doubleEntryDiff\":%lld,\"auditAndMerkleMs\":%.2f,"
            "\"totalLedgerTx\":%u,\"merkleRoot\":\"%s\"}\n",
            (audit_rc == 0 && relay_blocked == 10 && wash_blocked >= 45u && idempotent_ok && fraud_slashed_ok && zero_inflation_ok && ok_5k == 5000u) ? "true" : "false",
            sizeof(GsFlowTxFrame),
            cntvct_used,
            (double)clean_rtt / 1000.0,
            relay_blocked,
            wash_x_start, wash_x_end, wash_blocked, wash_loses_money ? "true" : "false",
            sybil_ring_immune ? "true" : "false", (unsigned long long)sybil_bonus_sum,
            idempotent_ok ? "true" : "false", replay_caught,
            fraud_slashed_ok ? "true" : "false", g_ledger.fraud_slashed_count,
            zero_inflation_ok ? "true" : "false",
            (unsigned long long)g_ledger.total_bonus_minted,
            (unsigned long long)sample_recv_max,
            (unsigned long long)g_ledger.conservation_pool,
            (unsigned long long)dem_collected,
            (unsigned long long)g_ledger.total_friction_collected,
            (unsigned long long)g_ledger.total_pool_bonuses_paid,
            ok_5k, bench_ms, tps, us_per_tx,
            (audit_rc == 0 && de_diff == 0) ? "true" : "false",
            (long long)de_diff,
            (double)(a1 - a0) / 1e6,
            g_ledger.tx_count,
            mhex
        );
        return (audit_rc == 0 && relay_blocked == 10 && idempotent_ok && fraud_slashed_ok && zero_inflation_ok) ? 0 : 1;
    }

    if (argc >= 2 && strcmp(argv[1], "--tap-rtt") == 0) {
        uint64_t extra = (argc >= 3) ? strtoull(argv[2], NULL, 10) : 0ULL;
        uint32_t cntvct_used = 0u;
        uint64_t rtt = gs_capture_nfc_tap_rtt_ns(extra, &cntvct_used);
        uint64_t now_ns = gs_read_hw_clock_ns();
        printf("{\"ok\":true,\"cntvctHwClock\":%u,\"hwNowNs\":%llu,\"rttNs\":%llu,\"frameBytes\":%zu}\n",
            cntvct_used, (unsigned long long)now_ns, (unsigned long long)rtt, sizeof(GsFlowTxFrame));
        return 0;
    }

    printf("{\"ok\":true,\"usage\":\"--chaos-bench | --tap-rtt [extra_ns]\",\"frameBytes\":%zu}\n", sizeof(GsFlowTxFrame));
    return 0;
}
