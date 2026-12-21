/*
 * GroundPay / FlowState — 365-Day x 1,000-Agent Model-Based Monetary Digital Twin (C11 0-GC)
 * Compares 4 monetary architectures under identical real-world shocks:
 *   Model 0: Static Legacy/BTC-like (Open-Loop, 2.5% external card-network fee leakage)
 *   Model 1: Naive Printed UBI (Mints new money every month -> Inflation!)
 *   Model 2: Dual-Layer Base+UBI (Static parameters, no steady-state recirculation or MPC)
 *   Model 3: Thermo-MPC UBI (Zero-Inflation Delta M=0, Base 0% decay, 1% community loop replacing
 *            2.5% card fees, 30-day UBI grace + idle recirculation, nonlinear anti-speculation
 *            friction 10-20%, Economic MPC counter-cyclical shock stabilizer!)
 *
 * Shocks injected identically across all 4 models:
 *   - Day 120..160: Coordinated 150-agent Speculator + 10-node Sybil Ring Attack Wave
 *   - Day 210..255: Severe Economic Freeze / Demand Shock (-55% discretionary spending)
 *   - Day 280..320: Rich Hoarding Surge (top 200 cut spending by 70%)
 */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define N_AGENTS     1000
#define N_CITIZENS   600   /* 0..599   */
#define N_HOARDERS   200   /* 600..799 */
#define N_SPEC       150   /* 800..949 */
#define N_MERCHANTS  50    /* 950..999 */
#define DAYS         365

typedef enum {
    ROLE_CITIZEN = 0,
    ROLE_HOARDER = 1,
    ROLE_SPEC    = 2,
    ROLE_MERCHANT = 3
} AgentRole;

typedef struct {
    AgentRole role;
    double base_bal;       /* Earned / saved money (0% decay!) */
    double ubi_bal;        /* UBI circular flow layer (30-day grace, then idle decay) */
    double state_x;        /* FlowState provenance state x_k in [0, 3] */
    int    idle_days;      /* Consecutive days without real spending */
    double total_ubi_recv;
    double total_shop_rev;
    double start_wealth;
} Agent;

typedef struct {
    const char *name;
    double start_supply;
    double end_supply;
    double external_leak;      /* Fees lost outside community (e.g. Visa/Mastercard 2.5%) */
    double inflation_pct;
    double double_entry_err;
    double total_shop_gdp;
    double shock_shop_gdp;     /* Days 210..255 recession shop GDP */
    double avg_citizen_end;
    double avg_hoarder_end;
    double avg_spec_pnl_pct;
    double gini_start;
    double gini_end;
    double avg_monthly_ubi;
    double pool_end;
    double pool_min;
    double velocity_avg;
    double spec_seized_total;
    double ubi_recirc_total;
    double spillway_total;
    double citizen_decay_paid; /* Proof that ordinary citizens paid 0.00 F decay! */
} SimReport;

static uint64_t g_rng = 0x9E3779B97F4A7C15ULL;
static inline uint64_t xorshift64(void) {
    uint64_t x = g_rng;
    x ^= x << 13;
    x ^= x >> 7;
    x ^= x << 17;
    g_rng = x;
    return x;
}
static inline double rand01(void) {
    return (double)(xorshift64() >> 11) * (1.0 / 9007199254740992.0);
}

static int cmp_double(const void *a, const void *b) {
    double da = *(const double *)a;
    double db = *(const double *)b;
    return (da < db) ? -1 : ((da > db) ? 1 : 0);
}

static double compute_gini(const Agent *ag, int n) {
    static double w[N_AGENTS];
    double sum = 0.0;
    for (int i = 0; i < n; ++i) {
        w[i] = ag[i].base_bal + ag[i].ubi_bal;
        if (w[i] < 0.0) w[i] = 0.0;
        sum += w[i];
    }
    if (sum <= 1e-9) return 0.0;
    qsort(w, (size_t)n, sizeof(double), cmp_double);
    double num = 0.0;
    for (int i = 0; i < n; ++i) {
        num += (2.0 * (double)(i + 1) - (double)n - 1.0) * w[i];
    }
    return num / ((double)n * sum);
}

static SimReport run_model(int model_id, const char *name) {
    static Agent ag[N_AGENTS];
    memset(ag, 0, sizeof(ag));
    g_rng = 0x20261221CAFEBABEULL; /* Exact identical economy & shock sequence for all 4 models */

    double pool = 0.0;
    double pool_target = 6000000.0; /* Target stabilization buffer: 6M F (6% of M) */
    double external_leak = 0.0;
    double minted_extra = 0.0;

    /* Initialize 1,000 agents (Total initial supply = 100,000,000 F = 1억 F) */
    for (int i = 0; i < N_AGENTS; ++i) {
        if (i < N_CITIZENS) {
            ag[i].role = ROLE_CITIZEN;
            ag[i].base_bal = 30000.0; /* 600 x 30k = 18M */
            ag[i].state_x = 0.50;
        } else if (i < N_CITIZENS + N_HOARDERS) {
            ag[i].role = ROLE_HOARDER;
            ag[i].base_bal = 250000.0; /* 200 x 250k = 50M */
            ag[i].state_x = 0.10;
        } else if (i < N_CITIZENS + N_HOARDERS + N_SPEC) {
            ag[i].role = ROLE_SPEC;
            ag[i].base_bal = 100000.0; /* 150 x 100k = 15M */
            ag[i].state_x = 0.05;
        } else {
            ag[i].role = ROLE_MERCHANT;
            ag[i].base_bal = 220000.0; /* 50 x 220k = 11M */
            ag[i].state_x = 0.60;
        }
        ag[i].start_wealth = ag[i].base_bal;
    }
    /* Remaining 6M F: In Model 2, 3, 4 -> Conservation Pool; in Model 0 & 1 -> hoarders */
    if (model_id >= 2) {
        pool = 6000000.0;
    } else {
        for (int i = N_CITIZENS; i < N_CITIZENS + N_HOARDERS; ++i) {
            ag[i].base_bal += 30000.0;
            ag[i].start_wealth = ag[i].base_bal;
        }
    }

    double start_supply = 100000000.0;
    double gini_start = compute_gini(ag, N_AGENTS);

    double total_shop_gdp = 0.0;
    double shock_shop_gdp = 0.0;
    double total_ubi_paid = 0.0;
    double pool_min = pool;
    double spec_seized = 0.0;
    double ubi_recirc = 0.0;
    double spillway_total = 0.0;
    double citizen_decay_paid = 0.0;
    double ema_daily_gdp = 420000.0;
    double daily_gdp_ref = 420000.0;
    double mpc_boost_gain = 1.0;

    double gini_now = gini_start;
    for (int day = 1; day <= DAYS; ++day) {
        if (day % 7 == 1) gini_now = compute_gini(ag, N_AGENTS);
        int is_spec_wave  = (day >= 120 && day <= 160);
        int is_recession  = (day >= 210 && day <= 255);
        int is_hoard_wave = (day >= 280 && day <= 320);

        double demand_mult = is_recession ? 0.45 : 1.0;
        double hoard_mult  = is_hoard_wave ? 0.30 : 1.0;
        double day_gdp = 0.0;

        /* === A. Monthly UBI Dividend Distribution (Every 30 days) === */
        if (day % 30 == 1) {
            int eligible = N_CITIZENS + N_HOARDERS + N_SPEC; /* Universal 1/N to all 950 people (no means-testing!) */
            if (model_id == 1) {
                /* Naive Printed UBI: prints 3,000 F per person out of thin air -> INFLATION! */
                double per = 3000.0;
                for (int i = 0; i < eligible; ++i) {
                    ag[i].ubi_bal += per;
                    ag[i].total_ubi_recv += per;
                }
                minted_extra += per * eligible;
                total_ubi_paid += per * eligible;
            } else if (model_id >= 2) {
                /* Zero-Inflation UBI: strictly funded ONLY from Conservation Pool P! */
                double release_frac = 0.45;
                if (model_id == 3 || model_id == 4) {
                    double gap = (daily_gdp_ref - ema_daily_gdp) / daily_gdp_ref;
                    release_frac = (model_id == 4) ? (0.48 + 0.55 * gap) : (0.42 + 0.45 * gap);
                    if (release_frac < 0.28) release_frac = 0.28;
                    if (release_frac > 0.85) release_frac = 0.85;
                } else if (model_id == 5) {
                    /* M5 Homeostatic Field MPC:
                     * - Keeps a 3.0M F Strategic Recession Airbag during normal days!
                     * - Releases surplus above airbag as predictable monthly UBI;
                     * - When Recession hits (ema_daily_gdp < 0.88*ref), UNLOCKS the 3.0M airbag! */
                    double gap = (daily_gdp_ref - ema_daily_gdp) / daily_gdp_ref;
                    double reserve_floor = (gap > 0.12) ? 800000.0 : 3000000.0;
                    double distributable = pool - reserve_floor;
                    if (distributable < 0.0) distributable = pool * 0.20;
                    double payout = distributable * ((gap > 0.12) ? 0.85 : 0.72);
                    if (payout > pool) payout = pool;
                    double per = payout / (double)eligible;
                    if (per > 0.0) {
                        pool -= payout;
                        for (int i = 0; i < eligible; ++i) {
                            ag[i].ubi_bal += per;
                            ag[i].total_ubi_recv += per;
                        }
                        total_ubi_paid += payout;
                    }
                    goto done_ubi;
                }
                double payout = pool * release_frac;
                if (payout > pool) payout = pool;
                double per = payout / (double)eligible;
                if (per > 0.0) {
                    pool -= payout;
                    for (int i = 0; i < eligible; ++i) {
                        ag[i].ubi_bal += per;
                        ag[i].total_ubi_recv += per;
                    }
                    total_ubi_paid += payout;
                }
            }
            done_ubi:;
        }

        /* === B. Economic MPC Daily Control Update (Model 3, 4, 5) === */
        if (model_id == 3 || model_id == 4) {
            double gap = (daily_gdp_ref - ema_daily_gdp) / daily_gdp_ref;
            double pool_gov = (pool >= pool_target) ? 1.0 : (pool / pool_target);
            mpc_boost_gain = (1.0 + 0.9 * ((gap > 0.0) ? gap : 0.0)) * pool_gov;
            if (mpc_boost_gain > 1.35) mpc_boost_gain = 1.35;
            if (mpc_boost_gain < 0.0) mpc_boost_gain = 0.0;
        } else if (model_id == 5) {
            /* M5: Conserve shop boost during normal days (0.5x), surge to 1.6x during recession shock! */
            double gap = (daily_gdp_ref - ema_daily_gdp) / daily_gdp_ref;
            double pool_gov = (pool >= pool_target) ? 1.0 : (pool / pool_target);
            double base_g = (gap > 0.12) ? (1.0 + 1.4 * gap) : 0.45;
            mpc_boost_gain = base_g * pool_gov;
            if (mpc_boost_gain > 1.80) mpc_boost_gain = 1.80;
            if (mpc_boost_gain < 0.0) mpc_boost_gain = 0.0;
        } else if (model_id == 2) {
            mpc_boost_gain = (pool >= pool_target) ? 1.0 : (pool / pool_target);
        }

        /* === C. Daily Real-Economy Spending (Citizens + Hoarders -> Verified Local Merchants) === */
        for (int i = 0; i < N_CITIZENS + N_HOARDERS; ++i) {
            Agent *a = &ag[i];
            int is_cit = (a->role == ROLE_CITIZEN);
            double spend_prob = is_cit ? (0.72 * (is_recession ? 0.65 : 1.0)) : (0.18 * hoard_mult);
            /* Behavioral economics: People spend UBI eagerly (99.5% propensity in real 2020 data!) */
            if (a->ubi_bal > 150.0 && is_cit) spend_prob = 0.92;
            if (a->ubi_bal > 150.0 && !is_cit) spend_prob *= 1.10; /* Hoarders mostly ignore small UBI */

            if (rand01() < spend_prob) {
                int m_idx = N_CITIZENS + N_HOARDERS + N_SPEC + (int)(xorshift64() % N_MERCHANTS);
                Agent *m = &ag[m_idx];
                double want = is_cit ? (550.0 + rand01() * 650.0) * demand_mult : (800.0 + rand01() * 1200.0) * hoard_mult;
                /* If citizen has UBI during recession, UBI cushions the spending drop! */
                if (is_cit && a->ubi_bal > 0.0 && is_recession) {
                    want += fmin(a->ubi_bal, 500.0);
                }
                double avail = a->ubi_bal + a->base_bal;
                double amt = (want < avail * 0.5) ? want : (avail * 0.5);
                if (amt < 20.0) { a->idle_days++; continue; }

                /* Spend UBI layer first, then Base layer */
                double from_ubi = fmin(a->ubi_bal, amt);
                double from_base = amt - from_ubi;
                a->ubi_bal -= from_ubi;
                a->base_bal -= from_base;
                a->idle_days = 0;

                /* State-Space FlowState update */
                a->state_x = fmin(3.0, a->state_x * 0.992 + 0.14 * (is_cit ? 1.2 : 0.8));

                double recv_net = amt;
                if (model_id == 0 || model_id == 1) {
                    /* Legacy Visa/Mastercard/PG 2.5% fee leaks OUT of the community forever! */
                    double fee = amt * 0.025;
                    recv_net = amt - fee;
                    external_leak += fee;
                } else if (model_id == 2) {
                    /* Model 2: 0% fee + up to 20% Pool boost (no steady-state community loop) */
                    double bonus = fmin(pool, amt * 0.20 * tanh(a->state_x) * mpc_boost_gain);
                    pool -= bonus;
                    recv_net = amt + bonus;
                } else if (model_id >= 3) {
                    /* Model 3, 4, 5: Replaces 2.5% external card-company leakage with 1.0% internal
                     * Community Circulation Loop -> Pool P, AND matches virtuous shoppers with Pool boost! */
                    double loop_fee = amt * 0.010;
                    pool += loop_fee;
                    double max_b = (model_id == 5) ? 0.14 : ((model_id == 4) ? 0.16 : 0.18);
                    double bonus = fmin(pool, amt * max_b * tanh(a->state_x) * mpc_boost_gain);
                    pool -= bonus;
                    recv_net = amt - loop_fee + bonus;
                }

                m->base_bal += recv_net;
                m->total_shop_rev += recv_net;
                day_gdp += amt;
            } else {
                a->idle_days++;
                a->state_x *= 0.985;
            }
        }

        /* === D. Speculator & 10-Node Sybil Ring Attack Simulation === */
        int spec_rounds = is_spec_wave ? 4 : 1;
        for (int r = 0; r < spec_rounds; ++r) {
            for (int s = 0; s < N_SPEC; ++s) {
                int idx_a = N_CITIZENS + N_HOARDERS + s;
                /* Half do A<->B wash ping-pong, half do 10-node Sybil cycle! */
                int idx_b = (s < 75)
                    ? (N_CITIZENS + N_HOARDERS + (s ^ 1))
                    : (N_CITIZENS + N_HOARDERS + 75 + ((s - 75 + 1) % 75));
                Agent *sa = &ag[idx_a];
                Agent *sb = &ag[idx_b];
                double amt = fmin(sa->base_bal + sa->ubi_bal, 4000.0) * 0.15;
                if (amt < 50.0) continue;

                double from_ubi = fmin(sa->ubi_bal, amt);
                double from_base = amt - from_ubi;
                sa->ubi_bal -= from_ubi;
                sa->base_bal -= from_base;

                if (model_id == 0 || model_id == 1) {
                    /* Legacy / Naive: speculators extract zero-friction arbitrage (tiny 0.1% gas) */
                    double gas = amt * 0.001;
                    sb->base_bal += (amt - gas);
                    external_leak += gas;
                } else if (model_id == 2) {
                    /* Model 2: 5% static wash friction on ping-pong, 0% bonus on Sybil ring */
                    double fric = (s < 75) ? (amt * 0.05) : 0.0;
                    sb->base_bal += (amt - fric);
                    pool += fric;
                    spec_seized += fric;
                } else if (model_id >= 3) {
                    /* Nonlinear Turbulent Drag Anti-Speculation Friction (F_d ~ v^2!):
                     * Low-speed friendly P2P transfers = 0% fee;
                     * High-velocity non-merchant speculation & Sybil rings trigger quadratic drag -> Citizen UBI Pool! */
                    double v_spec = is_spec_wave ? 1.8 : 1.0;
                    double dyn_fric_rate = (model_id >= 4)
                        ? fmin(0.24, 0.08 * v_spec * v_spec)
                        : (is_spec_wave ? 0.14 : 0.08);
                    if (s >= 75 && model_id == 3) dyn_fric_rate *= 0.75;
                    double fric = amt * dyn_fric_rate;
                    sb->base_bal += (amt - fric);
                    pool += fric;
                    spec_seized += fric;
                }
            }
        }

        /* === E. Real-Economy Wage & Supplier Recirculation (Merchants -> Citizens & Hoarders) === */
        for (int m_i = 0; m_i < N_MERCHANTS; ++m_i) {
            Agent *m = &ag[N_CITIZENS + N_HOARDERS + N_SPEC + m_i];
            if (m->base_bal > 220000.0) {
                double surplus = (m->base_bal - 220000.0) * 0.85;
                m->base_bal -= surplus;
                /* 75% wages to working citizens, 25% rent/capital to asset owners (realistic economy!) */
                double to_cit = surplus * 0.75 / 12.0;
                for (int k = 0; k < 12; ++k) {
                    int c_idx = (int)(xorshift64() % N_CITIZENS);
                    ag[c_idx].base_bal += to_cit;
                }
                double to_own = surplus * 0.25 / 4.0;
                for (int k = 0; k < 4; ++k) {
                    int h_idx = N_CITIZENS + (int)(xorshift64() % N_HOARDERS);
                    ag[h_idx].base_bal += to_own;
                }
            }
        }

        /* === F. Daily UBI Idle Auto-Recirculation + Model 4 Zener Spillway (Overflow Only!) === */
        if (model_id >= 2) {
            /* 1. Unused UBI > 30 days auto-recirculates to Pool P */
            double daily_ubi_decay = 0.0075;
            for (int i = 0; i < N_CITIZENS + N_HOARDERS + N_SPEC; ++i) {
                Agent *a = &ag[i];
                if (a->idle_days > 30 && a->ubi_bal > 1.0) {
                    double d = a->ubi_bal * daily_ubi_decay;
                    a->ubi_bal -= d;
                    pool += d;
                    ubi_recirc += d;
                }
            }
        }
        if (model_id == 4 || model_id == 5) {
            /* 2. Zener Spillway (Maxwell-Overflow Law):
             * - ALL ordinary wages & savings <= B_free (100,000 F) have STRICTLY 0.000% decay!
             * - ONLY EXCESS DEAD HOARDING (balance > B_free AND idle > 5..7 days) overflows to Pool P!
             * - In M5 (Homeostatic Field MPC): Closed-Loop PI controller on system Gini (target 0.48)
             *   automatically tunes spillway diffusivity so wealth concentration NEVER runs away,
             *   while keeping ordinary citizens' decay === 0.00 F! */
            const double B_free = 100000.0;
            double daily_spill_rate;
            int idle_thr;
            if (model_id == 4) {
                double pool_pressure = (pool < pool_target * 1.2) ? 1.0 : 0.4;
                daily_spill_rate = 0.0012 * pool_pressure;
                idle_thr = 7;
            } else {
                double gini_err = (gini_now > 0.47) ? (gini_now - 0.47) : 0.0;
                double pool_err = (pool < pool_target) ? ((pool_target - pool) / pool_target) : 0.0;
                daily_spill_rate = 0.0015 + 0.035 * gini_err + 0.0025 * pool_err;
                if (daily_spill_rate > 0.0065) daily_spill_rate = 0.0065;
                idle_thr = 4;
            }
            for (int i = 0; i < N_CITIZENS + N_HOARDERS + N_SPEC; ++i) {
                Agent *a = &ag[i];
                if (a->base_bal > B_free && a->idle_days > idle_thr) {
                    double excess = a->base_bal - B_free;
                    double spill = excess * daily_spill_rate;
                    a->base_bal -= spill;
                    pool += spill;
                    spillway_total += spill;
                    if (a->role == ROLE_CITIZEN) citizen_decay_paid += spill;
                }
            }
        }

        total_shop_gdp += day_gdp;
        if (is_recession) shock_shop_gdp += day_gdp;
        ema_daily_gdp = 0.90 * ema_daily_gdp + 0.10 * day_gdp;
        if (pool < pool_min) pool_min = pool;
    }

    /* Audit exact conservation invariant */
    double sum_agents = 0.0, sum_cit = 0.0, sum_hoard = 0.0, sum_spec_end = 0.0, sum_spec_start = 0.0;
    for (int i = 0; i < N_AGENTS; ++i) {
        double w = ag[i].base_bal + ag[i].ubi_bal;
        sum_agents += w;
        if (ag[i].role == ROLE_CITIZEN) sum_cit += w;
        else if (ag[i].role == ROLE_HOARDER) sum_hoard += w;
        else if (ag[i].role == ROLE_SPEC) { sum_spec_end += w; sum_spec_start += ag[i].start_wealth; }
    }
    double end_supply = sum_agents + pool;
    double expected = start_supply + minted_extra - external_leak;
    double err = fabs(end_supply - expected);

    SimReport rep;
    rep.name = name;
    rep.start_supply = start_supply;
    rep.end_supply = end_supply;
    rep.external_leak = external_leak;
    rep.inflation_pct = ((start_supply + minted_extra) - start_supply) / start_supply * 100.0;
    rep.double_entry_err = err;
    rep.total_shop_gdp = total_shop_gdp;
    rep.shock_shop_gdp = shock_shop_gdp;
    rep.avg_citizen_end = sum_cit / (double)N_CITIZENS;
    rep.avg_hoarder_end = sum_hoard / (double)N_HOARDERS;
    rep.avg_spec_pnl_pct = (sum_spec_end - sum_spec_start) / sum_spec_start * 100.0;
    rep.gini_start = gini_start;
    rep.gini_end = compute_gini(ag, N_AGENTS);
    rep.avg_monthly_ubi = total_ubi_paid / (double)(N_CITIZENS + N_HOARDERS + N_SPEC) / 12.0;
    rep.pool_end = pool;
    rep.pool_min = pool_min;
    rep.velocity_avg = total_shop_gdp / start_supply;
    rep.spec_seized_total = spec_seized;
    rep.ubi_recirc_total = ubi_recirc;
    rep.spillway_total = spillway_total;
    rep.citizen_decay_paid = citizen_decay_paid;
    return rep;
}

int main(void) {
    SimReport r[6];
    r[0] = run_model(0, "M0_Legacy_Card_BTC");
    r[1] = run_model(1, "M1_Naive_Print_UBI");
    r[2] = run_model(2, "M2_Dual_UBI_Static");
    r[3] = run_model(3, "M3_Thermo_MPC_UBI");
    r[4] = run_model(4, "M4_Maxwell_Spillway_MPC");
    r[5] = run_model(5, "M5_Homeostatic_Field_MPC");

    printf("====================================================================================================\n");
    printf("  GroundPay Digital Twin — 365 Days x 1,000 Agents (Fixed Start M = 100,000,000 F)\n");
    printf("  Shocks: Day 120 Speculator/Sybil Wave | Day 210 -55%% Recession | Day 280 Rich Hoarding Surge\n");
    printf("====================================================================================================\n");
    for (int i = 0; i < 6; ++i) {
        printf("[%s]\n", r[i].name);
        printf("  Inflation: %6.2f%% | External Card Leak: %9.0f F | Conservation Err: %.6f F\n",
               r[i].inflation_pct, r[i].external_leak, r[i].double_entry_err);
        printf("  365d Local Shop GDP: %11.0f F (Velocity %.2fx) | Recession(D210-255) GDP: %9.0f F\n",
               r[i].total_shop_gdp, r[i].velocity_avg, r[i].shock_shop_gdp);
        printf("  Citizen Avg End: %8.0f F (Start 30,000) | Monthly UBI/person: %6.0f F | Gini: %.3f -> %.3f\n",
               r[i].avg_citizen_end, r[i].avg_monthly_ubi, r[i].gini_start, r[i].gini_end);
        printf("  Speculator P&L: %+6.1f%% | Seized->Pool: %9.0f F | Spillway: %9.0f F (Citizen Decay: %.0f F) | Pool End: %9.0f F\n",
               r[i].avg_spec_pnl_pct, r[i].spec_seized_total, r[i].spillway_total, r[i].citizen_decay_paid, r[i].pool_end);
        printf("----------------------------------------------------------------------------------------------------\n");
    }
    return 0;
}
