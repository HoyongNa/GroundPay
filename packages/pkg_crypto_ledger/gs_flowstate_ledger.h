#ifndef GS_FLOWSTATE_LEDGER_H
#define GS_FLOWSTATE_LEDGER_H
#include <stdint.h>
#include <stddef.h>
#include "../pkg_hw_distance_bound/gs_distance_bound.h"
#include "../pkg_flowstate_coin/gs_flowstate_core.h"

#define GS_MAX_WALLETS       256u
#define GS_MAX_TX_LOG        8192u
#define GS_NONCE_RING_CAP    1024u
#define GS_BUYER_RING_CAP    8u
#define GS_MAX_ESCROW        64u
#define GS_NS_PER_HOUR       3600000000000ULL
#define GS_SENSOR_IN_CALL    1u
#define GS_SENSOR_SCREEN     2u

typedef enum {
    GS_TX_OK                  = 0,
    GS_TX_IDEMPOTENT_REPLAY   = 1,
    GS_TX_ESCROW_PENDING      = 2, /* 72h cooling-off vault (1-tap 100% recallable) */
    GS_TX_ERR_RELAY_ATTACK    = -1,
    GS_TX_ERR_INSUFFICIENT    = -2,
    GS_TX_ERR_WALLET_FROZEN   = -3,
    GS_TX_ERR_BAD_WALLET      = -4,
    GS_TX_ERR_FRAUD_DOUBLE    = -5,
    GS_TX_ERR_BAD_SIG         = -6,
    GS_TX_ERR_GHOST_MERCHANT  = -7, /* Ghost / Paper-Company collusion caught & slashed! */
    GS_TX_ERR_SENSOR_LOCKED   = -8, /* Active voice call or screen-share/remote-control */
    GS_TX_ERR_VELOCITY_CAP    = -9  /* Exceeds sober-self remote unknown daily cap */
} GsTxStatus;

typedef enum {
    GS_ESCROW_EMPTY        = 0,
    GS_ESCROW_ACTIVE       = 1,
    GS_ESCROW_SETTLED      = 2,
    GS_ESCROW_RECALLED     = 3,
    GS_ESCROW_CASCADE_HELD = 4
} GsEscrowState;

typedef struct {
    uint32_t escrow_id;
    uint32_t state;
    uint32_t from_wallet;
    uint32_t to_wallet;
    uint64_t amount_units;
    uint64_t created_ns;
    uint64_t unlock_ns;
} GsEscrowSlot;

/* Exactly 160-byte Fixed-Size NFC/Wire Payment Frame (Zero-Copy, 8-byte aligned) */
typedef struct {
    uint32_t magic;              /* 0x47504159 ('GPAY')        [0..3] */
    uint16_t version;            /* 0x0200 (v2.0 Homeostatic)  [4..5] */
    uint16_t flags;              /* bit0:nfc, bit1:offline     [6..7] */
    uint32_t from_wallet;        /* 0 = Treasury Mint          [8..11] */
    uint32_t to_wallet;          /* 0 = Burn/Redeem            [12..15] */
    uint64_t amount_units;       /* Sender debit               [16..23] */
    uint64_t bonus_units;        /* Pool P -> Receiver boost   [24..31] */
    uint64_t tx_nonce;           /* Unique idempotency nonce   [32..39] */
    uint64_t hw_monotonic_ns;    /* ARMv8 CNTVCT_EL0 ns        [40..47] */
    uint32_t rtt_ns;             /* Measured NFC RTT ns        [48..51] */
    uint32_t act_kind;           /* GsActivityKind             [52..55] */
    uint32_t voucher_counter;    /* Offline hardware counter   [56..59] */
    uint32_t state_x_milli;      /* Fixed-point x*1000         [60..63] */
    uint8_t  prev_hash[32];      /* Previous block SHA-256     [64..95] */
    uint8_t  tx_hash[32];        /* This tx SHA-256            [96..127] */
    uint8_t  sig_tag[32];        /* HMAC-SHA256 / Ed25519 tag  [128..159] */
} GsFlowTxFrame;

_Static_assert(sizeof(GsFlowTxFrame) == 160u, "GsFlowTxFrame must be exactly 160 bytes");

typedef struct {
    uint32_t wallet_id;
    uint32_t active;
    uint32_t frozen;
    uint32_t is_verified_merchant; /* 1 = Physical Merchant/Booth */
    uint32_t is_ghost_flagged;     /* 1 = Caught as Paper-Company / Ghost Merchant */
    uint32_t malice_strikes;       /* Asymmetric Extreme Deterrence counter (0 for honest!) */
    uint32_t last_voucher_counter;
    uint32_t in_person_nfc_count;
    uint32_t mule_fraud_reports;
    uint64_t balance_units;        /* Base Earned Cash (0.00% decay <= B_free!) */
    uint64_t ubi_units;            /* UBI Circular Flow Layer (auto-recirc if idle) */
    uint64_t long_invest_units;    /* Long-Term Productive Capital (0.00% Spillway Exemption!) */
    uint64_t remote_daily_cap;
    uint64_t remote_spent_window;
    uint64_t pending_cap_raise;
    uint64_t cap_raise_unlock_ns;
    uint32_t recent_buyers[GS_BUYER_RING_CAP]; /* Proof-of-Commerce buyer diversity ring */
    uint32_t buyer_head;
    uint32_t buyer_count;
    GsCoinFlowState flow;
} GsWallet;

typedef struct {
    GsWallet wallets[GS_MAX_WALLETS];
    GsFlowTxFrame tx_log[GS_MAX_TX_LOG];
    GsEscrowSlot escrows[GS_MAX_ESCROW];
    uint32_t escrow_count;
    uint64_t remote_unknown_cap_units;
    uint64_t escrow_delay_ns;
    uint32_t phishing_escrows_recalled;
    uint32_t cascade_victims_protected;
    uint64_t nonce_ring[GS_NONCE_RING_CAP];
    uint32_t nonce_head;
    uint32_t nonce_count;
    uint32_t tx_count;
    uint64_t total_minted;             /* Fixed Genesis M_fixed (NEVER inflated on tx!) */
    uint64_t total_burned;
    uint64_t total_bonus_minted;       /* Always 0 in Zero-Inflation mode! */
    uint64_t conservation_pool;        /* Shared Zero-Inflation Pool P & Recession Airbag */
    uint64_t pool_target;              /* Pool Governor target P_target */
    uint64_t b_free_threshold;         /* Zener Spillway exemption floor (citizens <= B_free pay 0!) */
    uint64_t total_demurrage_collected;/* Spillway + Idle UBI -> Pool P */
    uint64_t total_friction_collected; /* Malicious/Wash/Ghost extreme slashing -> Pool P */
    uint64_t total_pool_bonuses_paid;  /* Pool P -> Virtuous merchants */
    uint64_t total_ubi_distributed;    /* Pool P -> Honest citizens (0% inflation UBI!) */
    uint32_t fraud_slashed_count;
    uint32_t ghost_caught_count;
    uint8_t  head_hash[32];
    uint8_t  secret_key[32];
    GsDistanceBoundState dist_bound;
} GsFlowLedger;

typedef struct {
    GsTxStatus status;
    GsFlowTxFrame frame;
    GsDistanceBoundOut dist;
    GsFlowStateStepOut flow;
    uint64_t friction_units;
    uint64_t receiver_net_units;
    double governor_gain;
    uint32_t penalty_pct;
    int32_t ghost_detected;
    uint32_t escrow_id;
    uint64_t escrow_unlock_ns;
} GsTxReceipt;

void gs_sha256(const uint8_t *data, size_t len, uint8_t out[32]);
void gs_hmac_sha256(const uint8_t key[32], const uint8_t *data, size_t len, uint8_t out[32]);
void gs_hex32(const uint8_t in[32], char out[65]);

void gs_ledger_init(GsFlowLedger *lg, const uint8_t secret_key[32], double max_relay_excess_ns);
int32_t gs_ledger_mint(GsFlowLedger *lg, uint32_t to_wallet, uint64_t amount_units, uint64_t now_ns);
int32_t gs_ledger_set_merchant(GsFlowLedger *lg, uint32_t wallet_id, uint32_t is_merchant);
int32_t gs_ledger_fund_pool(GsFlowLedger *lg, uint64_t amount_units, uint64_t target_units);
int32_t gs_ledger_lock_long_invest(GsFlowLedger *lg, uint32_t wallet_id, uint64_t amount_units);
uint64_t gs_ledger_distribute_ubi(GsFlowLedger *lg, uint32_t max_wallet_id);
uint64_t gs_ledger_apply_demurrage(GsFlowLedger *lg, uint32_t rate_bps);
double gs_ledger_pool_governor(const GsFlowLedger *lg);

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
);
int32_t gs_ledger_request_cap_raise(GsFlowLedger *lg, uint32_t wallet_id, uint64_t new_cap, uint64_t now_ns, uint32_t sensor_hazards);
int32_t gs_ledger_apply_cap_raise(GsFlowLedger *lg, uint32_t wallet_id, uint64_t now_ns, uint32_t sensor_hazards);
GsTxReceipt gs_ledger_send_remote_guarded(
    GsFlowLedger *lg, uint32_t from_wallet, uint32_t to_wallet,
    uint64_t amount_units, uint64_t tx_nonce, uint64_t hw_now_ns, uint32_t sensor_hazards
);
int32_t gs_ledger_recall_escrow(GsFlowLedger *lg, uint32_t escrow_id, uint32_t caller_wallet, int32_t report_fraud);
int32_t gs_ledger_settle_escrow(GsFlowLedger *lg, uint32_t escrow_id, uint64_t now_ns);

int32_t gs_ledger_audit_chain(const GsFlowLedger *lg, int64_t *out_double_entry_diff);
void gs_ledger_merkle_root(const GsFlowLedger *lg, uint8_t out_root[32]);

#endif
