/*
 * South Korea 51,700,000-Citizen OPEN-ECONOMY 5-Year (1,825-Day) Macro Digital Twin (C11 0-GC)
 * Adds REAL International Finance & Adaptive Agents:
 *   1) USD/KRW Exchange Rate (start 1,350 KRW/USD) & BOK FX Reserves ($415B)
 *   2) US Federal Reserve Rate Shock (4.00% -> 5.50% tightening in Year 2!)
 *   3) Korea Trade Balance (Exports + Imports; FX surge causes REAL Import CPI Pass-Through Inflation!)
 *   4) Adaptive Speculators (NO dumb infinite losses: when domestic drag hurts, they quit churn
 *      and try to flee into USD or pivot to long-term KOSPI!)
 *   5) Wealthy Capital Flight Elasticity (reacts to US-KR rate gap & domestic spillway pressure!)
 *
 * Compares 3 Open-Economy Regimes under identical 5-Year Global Shocks:
 *   O0: Current Open Korea (BOK forced to chase Fed hikes -> worker debt pain, card leak, Gini drift)
 *   O1: Domestic-Only MPC WITHOUT FX Gate (exposes real capital-flight & FX inflation vulnerability!)
 *   O2: Open-Korea FX-MPC ("Viscous FX Damper + Living KOSPI Capital + Coordinated BOK"):
 *       - Normal trade/travel/long-term FX = 0.0% fee (100% open!)
 *       - Sudden speculative/panic FX outflow surge = Viscous Damper (velocity-proportional 1..8%)
 *       - Domestic KOSPI Long-Term Investment = 0.0% spillway exemption (attracts & retains capital!)
 *       - Coordinated BOK + FX Reserve Smoothing + Zero-Inflation Realistic Steady-State UBI!
 */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define N_COHORTS      10340
#define POP_PER_COHORT 5000.0
#define TOTAL_POP      51700000.0
#define DAYS           1825
#define TRILLION       1000000.0 /* 1조 원 = 1,000,000 백만 원 */

typedef enum {
    C_WORKER   = 0,
    C_MIDDLE   = 1,
    C_WEALTHY  = 2,
    C_SPEC     = 3,
    C_CORP_SMB = 4
} CohortRole;

typedef struct {
    CohortRole role;
    double cash_base;      /* Domestic KRW cash (백만 원) */
    double ubi_bal;        /* Domestic UBI circular flow */
    double kospi_long;     /* Domestic KOSPI long-term holdings */
    double usd_offshore;   /* Offshore USD assets (in Million USD -> valued at fx_rate!) */
    double debt;
    double state_x;
    double spec_appetite;  /* Adaptive speculator willingness in [0.05, 1.0] */
    int    malice_strikes; /* Asymmetric Deterrence strike counter (0 for honest citizens!) */
    int    idle_days;
} Cohort;

typedef struct {
    const char *name;
    double fx_end;
    double fx_peak;
    double fx_reserves_end_b;     /* Billion USD */
    double import_cpi_5y_pct;     /* Real inflation including FX import pass-through! */
    double bok_rate_avg_pct;
    double bok_rate_peak_pct;
    double kospi_end;
    double kospi_min;
    double kospi_vol_pct;
    double kospi_long_tril;
    double offshore_flight_b;     /* Net capital fled offshore ($ Billion) */
    double annual_real_gdp_tril;
    double recession_gdp_tril;
    double trade_surplus_5y_b;    /* 5-Year cumulative trade balance ($ Billion) */
    double worker_real_mkrw;
    double worker_interest_tril;
    double worker_decay_tril;
    double monthly_ubi_krw;       /* Realistic steady-state monthly UBI (adaptive speculators!) */
    double monthly_ubi_y5_krw;    /* Year-5 steady-state UBI after speculators adapt! */
    double gini_start;
    double gini_end;
    double pool_end_tril;
    double fx_damper_rev_tril;
    double spec_seized_tril;
    double spec_adapted_pct;      /* % of speculators who quit churn / pivoted */
    double spec_real_pnl_pct;     /* Real P&L of malicious speculators */
    double honest_worker_gain_pct;/* Honest citizen wealth gain vs start */
} OpenReport;

static uint64_t g_rng = 0x51700000F00DULL;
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

static int cmp_dbl(const void *a, const void *b) {
    double da = *(const double *)a, db = *(const double *)b;
    return (da < db) ? -1 : ((da > db) ? 1 : 0);
}

static double compute_gini(const Cohort *c, int n, double fx) {
    static double w[N_COHORTS];
    double sum = 0.0;
    for (int i = 0; i < n; ++i) {
        w[i] = c[i].cash_base + c[i].ubi_bal + c[i].kospi_long + c[i].usd_offshore * (fx / 1000.0) * 1000.0;
        if (w[i] < 0.0) w[i] = 0.0;
        sum += w[i];
    }
    if (sum <= 1e-9) return 0.0;
    qsort(w, (size_t)n, sizeof(double), cmp_dbl);
    double num = 0.0;
    for (int i = 0; i < n; ++i) num += (2.0 * (double)(i + 1) - (double)n - 1.0) * w[i];
    return num / ((double)n * sum);
}

static OpenReport run_open_korea(int mode, const char *name) {
    static Cohort c[N_COHORTS];
    memset(c, 0, sizeof(c));
    g_rng = 0x51700000BEEFCAFEULL;

    const int n_work = 6204, n_mid = 2275, n_wlth = 827, n_spec = 517, n_corp = 517;
    const int i_mid  = n_work;
    const int i_wlth = i_mid + n_mid;
    const int i_spec = i_wlth + n_wlth;
    const int i_corp = i_spec + n_spec;

    /* Initial Macro State (Real Korea Baseline) */
    double fx = 1350.0;              /* 원/달러 환율 1,350원 */
    double fx_peak = fx;
    double fx_reserves_b = 415.0;    /* 한국은행 외환보유고 $415B */
    double pool = (mode >= 1) ? (180.0 * TRILLION) : 0.0;
    double pool_target = 180.0 * TRILLION;

    double sum_m2 = pool;
    for (int i = 0; i < N_COHORTS; ++i) {
        c[i].spec_appetite = 1.0;
        if (i < i_mid) {
            c[i].role = C_WORKER;
            c[i].cash_base = 22.0 * POP_PER_COHORT;
            c[i].kospi_long = 3.0 * POP_PER_COHORT;
            c[i].debt = 35.0 * POP_PER_COHORT;
            c[i].state_x = 0.55;
        } else if (i < i_wlth) {
            c[i].role = C_MIDDLE;
            c[i].cash_base = 75.0 * POP_PER_COHORT;
            c[i].kospi_long = 48.0 * POP_PER_COHORT;
            c[i].usd_offshore = 5.0 * POP_PER_COHORT / 1350.0; /* ~500만원/인 미국주식 기존 보유 */
            c[i].debt = 45.0 * POP_PER_COHORT;
            c[i].state_x = 0.45;
        } else if (i < i_spec) {
            c[i].role = C_WEALTHY;
            double per_w = (mode >= 1) ? 296.469 : 340.0;
            c[i].cash_base = per_w * POP_PER_COHORT;
            c[i].kospi_long = 278.0 * POP_PER_COHORT;
            c[i].usd_offshore = 40.0 * POP_PER_COHORT / 1350.0; /* ~4,000만원/인 해외자산 */
            c[i].debt = 60.0 * POP_PER_COHORT;
            c[i].state_x = 0.15;
        } else if (i < i_corp) {
            c[i].role = C_SPEC;
            c[i].cash_base = 180.0 * POP_PER_COHORT;
            c[i].kospi_long = 150.0 * POP_PER_COHORT;
            c[i].usd_offshore = 25.0 * POP_PER_COHORT / 1350.0;
            c[i].debt = 40.0 * POP_PER_COHORT;
            c[i].state_x = 0.05;
        } else {
            c[i].role = C_CORP_SMB;
            c[i].state_x = 0.70;
        }
        sum_m2 += c[i].cash_base;
    }
    double corp_cash_each = (4000.0 * TRILLION - sum_m2) / (double)n_corp;
    for (int i = i_corp; i < N_COHORTS; ++i) c[i].cash_base = corp_cash_each;

    double start_offshore_b = 0.0;
    for (int i = 0; i < i_corp; ++i) start_offshore_b += c[i].usd_offshore / 1000.0; /* M USD -> B USD */

    double gini_start = compute_gini(c, N_COHORTS, fx);
    double bok_rate = 0.0300;
    double bok_sum = 0.0, bok_peak = bok_rate;
    double cpi = 1.0000;
    double kospi = 2600.0, kospi_min = kospi, kospi_prev = kospi, kospi_vol_sq = 0.0;

    double daily_gdp_ref = (1950.0 * TRILLION) / 365.0;
    double ema_daily_gdp = daily_gdp_ref;
    double total_real_gdp = 0.0, recession_real_gdp = 0.0;
    double total_ubi_5y = 0.0, total_ubi_y5 = 0.0;
    double worker_interest = 0.0, worker_decay = 0.0;
    double spec_seized = 0.0, fx_damper_rev = 0.0;
    double trade_surplus_b = 0.0;
    double ema_fx_outflow_b = 0.0; /* Daily speculative FX outflow velocity ($B/day) */
    double gini_now = gini_start;
    double mpc_boost_gain = 0.35;

    for (int day = 1; day <= DAYS; ++day) {
        if (day % 15 == 1) gini_now = compute_gini(c, N_COHORTS, fx);

        /* Global + Domestic Shocks over 5 Years:
         * - Y2 (Day 365..650): US Fed Aggressive Hike Shock (4.00% -> 5.50%!) + Speculator Wave!
         * - Y3 (Day 800..950): Domestic & Global Demand Recession (-45%)
         * - Y4 (Day 1250..1400): Rich Capital Flight & Hoarding Wave */
        double fed_rate = 0.0375;
        if (day >= 365 && day <= 650) {
            double p = (double)(day - 365) / 140.0;
            if (p > 1.0) p = 1.0;
            fed_rate = 0.0375 + 0.0175 * p; /* Peak 5.50% Powell Shock! */
        } else if (day > 650 && day <= 900) {
            double p = (double)(day - 650) / 250.0;
            fed_rate = 0.0550 - 0.0200 * p; /* Gradual cut back to 3.50% */
        } else if (day > 900) {
            fed_rate = 0.0350;
        }

        int is_spec_shock  = (day >= 400 && day <= 550);
        int is_recession   = (day >= 800 && day <= 950);
        int is_hoard_shock = (day >= 1250 && day <= 1400);

        double demand_mult = is_recession ? 0.55 : 1.0;
        double hoard_mult  = is_hoard_shock ? 0.35 : 1.0;
        double day_gdp = 0.0;
        double day_spec_turb = 0.0;
        double day_net_fx_outflow_b = 0.0; /* Positive = KRW fleeing to USD (FX weakens!) */

        /* === 1. Bank of Korea Rate Policy (Open-Economy Fed Gap + FX Defense!) === */
        if (day % 30 == 1) {
            double fx_pressure = fmax(0.0, (fx - 1380.0) / 1350.0);
            double gap = (daily_gdp_ref - ema_daily_gdp / cpi) / daily_gdp_ref;
            if (mode == 0) {
                /* O0 Current Korea: BOK forced to chase US Fed rate & defend FX -> hurts borrowers! */
                double target_r = 0.025 + 0.65 * fmax(0.0, fed_rate - 0.030) + 0.08 * fx_pressure - 0.015 * gap;
                target_r = fmin(0.0550, fmax(0.0175, target_r));
                bok_rate = 0.72 * bok_rate + 0.28 * target_r;
            } else if (mode == 1) {
                /* O1 Naive Domestic MPC (NO FX Gate): tries to keep low 2.25% ignoring Fed 5.5%! -> FX crisis! */
                bok_rate = 0.0225;
            } else {
                /* O2 & O3 Open-Korea Coordinated FX-MPC: Viscous FX Damper absorbs panic outflow,
                 * so BOK only makes gentle smoothing moves instead of crushing borrowers! */
                double target_r = 0.0225 + 0.22 * fmax(0.0, fed_rate - 0.0375) + 0.03 * fx_pressure - 0.010 * gap;
                target_r = fmin(0.0340, fmax(0.0200, target_r));
                bok_rate = 0.78 * bok_rate + 0.22 * target_r;
            }
        }
        bok_sum += bok_rate;
        if (bok_rate > bok_peak) bok_peak = bok_rate;

        /* === 2. Monthly UBI Distribution (O1, O2, O3: 0% Monetary Inflation!) === */
        if (day % 30 == 1 && mode >= 1) {
            int elig = i_corp;
            double gap = (daily_gdp_ref - ema_daily_gdp / cpi) / daily_gdp_ref;
            double reserve_floor = (gap > 0.12) ? (30.0 * TRILLION) : (95.0 * TRILLION);
            double avail = fmax(0.0, pool - reserve_floor);
            double payout = fmin(pool, avail * ((gap > 0.12) ? 0.62 : 0.42));
            if (payout > 0.0) {
                /* In O3 (Asymmetric Deterrence): Honest citizens (strikes == 0) get 100% + BONUS share;
                 * Repeat malicious actors (strikes >= 3) have UBI slashed by exp(-1.5*(strikes-2)) -> ~0! */
                double weight_sum = 0.0;
                for (int i = 0; i < elig; ++i) {
                    double w = 1.0;
                    if (mode == 3 && c[i].malice_strikes >= 3) {
                        w = exp(-1.5 * (double)(c[i].malice_strikes - 2));
                    }
                    weight_sum += w;
                }
                if (weight_sum > 0.0) {
                    pool -= payout;
                    for (int i = 0; i < elig; ++i) {
                        double w = 1.0;
                        if (mode == 3 && c[i].malice_strikes >= 3) {
                            w = exp(-1.5 * (double)(c[i].malice_strikes - 2));
                        }
                        c[i].ubi_bal += payout * (w / weight_sum);
                    }
                    total_ubi_5y += payout;
                    if (day > 1460) total_ubi_y5 += payout;
                }
            }
        }
        if (mode >= 1) {
            double gap = (daily_gdp_ref - ema_daily_gdp / cpi) / daily_gdp_ref;
            double pool_gov = (gap > 0.12)
                ? fmin(1.0, pool / (60.0 * TRILLION))
                : fmax(0.0, fmin(1.0, (pool - 85.0 * TRILLION) / (pool_target - 85.0 * TRILLION)));
            double base_g = (gap > 0.12) ? (1.0 + 1.4 * gap) : 0.25;
            mpc_boost_gain = fmin(1.50, fmax(0.0, base_g * pool_gov));
        }

        /* === 3. Daily Debt Interest Service === */
        double daily_loan_r = (bok_rate + 0.020) / 365.0;
        for (int i = 0; i < i_spec; ++i) {
            if (c[i].debt > 0.0 && c[i].cash_base > 0.0) {
                double interest = fmin(c[i].cash_base * 0.05, c[i].debt * daily_loan_r);
                c[i].cash_base -= interest;
                c[i_wlth + (i % n_wlth)].cash_base += interest;
                if (c[i].role == C_WORKER) worker_interest += interest;
            }
        }

        /* === 4. Domestic Consumption (Real Economy) === */
        double rate_drag = fmax(0.70, 1.0 - 3.5 * fmax(0.0, bok_rate - 0.025));
        for (int i = 0; i < i_spec; ++i) {
            Cohort *a = &c[i];
            double p_spend = (a->role == C_WORKER) ? 0.75 : ((a->role == C_MIDDLE) ? 0.68 : (0.28 * hoard_mult));
            if (a->ubi_bal > 10.0 && a->role != C_WEALTHY) p_spend = 0.90;
            if (rand01() < p_spend) {
                Cohort *corp = &c[i_corp + (int)(xorshift64() % (uint64_t)n_corp)];
                double base_want = (a->role == C_WORKER) ? 0.145 : ((a->role == C_MIDDLE) ? 0.220 : (0.360 * hoard_mult));
                double want = base_want * POP_PER_COHORT * demand_mult * rate_drag * (0.85 + 0.30 * rand01()) * cpi;
                if (a->role == C_WORKER && is_recession && a->ubi_bal > 0.0) {
                    want += fmin(a->ubi_bal * 0.45, 0.085 * POP_PER_COHORT);
                }
                double amt = fmin(want, (a->ubi_bal + a->cash_base) * 0.25);
                if (amt < 1.0) { a->idle_days++; continue; }

                double from_ubi = fmin(a->ubi_bal, amt);
                a->ubi_bal -= from_ubi;
                a->cash_base -= (amt - from_ubi);
                a->idle_days = 0;
                a->state_x = fmin(3.0, a->state_x * 0.992 + 0.13);

                double recv = amt;
                if (mode == 0) {
                    recv = amt * 0.980; /* 2.0% card fee leak */
                } else {
                    /* O1/O2: 0.6% loop; O3 Peace-Time Steady UBI: 1.0% internal loop (still 50% cheaper than 2.0% card fees!) */
                    double loop_rate = (mode == 3) ? 0.010 : 0.006;
                    double loop_fee = amt * loop_rate;
                    pool += loop_fee;
                    double boost_cap = (mode == 3) ? 0.045 : 0.08; /* O3 saves more for steady UBI, surges during recession! */
                    double bonus = fmin(pool, amt * boost_cap * tanh(a->state_x) * mpc_boost_gain);
                    pool -= bonus;
                    recv = amt - loop_fee + bonus;
                }
                corp->cash_base += recv;
                day_gdp += amt;
            } else {
                a->idle_days++;
                a->state_x *= 0.988;
            }
        }

        /* === 5. Open-Economy Trade Balance (Korea Exports vs Imports — 0.0% FX Fee ALWAYS!) === */
        /* Real Korea: ~$1.85B/day exports, ~$1.78B/day imports. Weak KRW helps exports slightly,
         * global recession hurts exports; trade surplus brings USD IN (strengthens KRW)! */
        double export_b = 1.85 * (is_recession ? 0.85 : 1.0) * (1.0 + 0.25 * (fx - 1350.0) / 1350.0);
        double import_b = 1.78 * (is_recession ? 0.78 : 1.0) * (1.0 - 0.10 * (fx - 1350.0) / 1350.0);
        double net_trade_b = export_b - import_b;
        trade_surplus_b += net_trade_b;
        day_net_fx_outflow_b -= net_trade_b; /* Trade surplus reduces net USD outflow! */

        /* === 6. Capital Flight (USD Outflow) vs Living KOSPI Capital Retention === */
        /* Key Real-World Test:
         * When Fed > BOK (rate gap) OR Spillway threatens idle cash, wealthy & speculators decide:
         *   Option A: Flee to USD (Capital Flight!)
         *   Option B: Move into Domestic KOSPI Long-Term Investment (0% Spillway Exemption + High Return!) */
        double rate_gap = fed_rate - bok_rate; /* Positive = US pays higher interest -> outflow pressure! */
        double fx_damper_rate = 0.0;
        if (mode == 2) {
            double surge = fmax(0.0, ema_fx_outflow_b - 0.12);
            fx_damper_rate = fmin(0.08, 0.015 * surge + 0.035 * surge * surge);
        } else if (mode == 3) {
            /* O3 Zero-Lag FX-CBF (Control Barrier Function on Speculative Capital Flight!):
             * - Normal exports/imports/travel = 0.00% ALWAYS!
             * - Speculative capital flight when FX > 1,385원 OR outflow surges -> instant quadratic barrier!
             *   Prevents 2,100원 IMF crisis completely while deterring panic flight! */
            double surge = fmax(0.0, ema_fx_outflow_b - 0.06);
            double fx_zone = fmax(0.0, (fx - 1385.0) / 100.0);
            fx_damper_rate = fmin(0.35, 0.025 * surge + 0.06 * fx_zone + 0.14 * fx_zone * fx_zone);
        }

        for (int i = i_mid; i < i_corp; ++i) {
            Cohort *a = &c[i];
            double B_free_c = 100.0 * POP_PER_COHORT;

            /* A) Capital Flight Pressure */
            double flight_drive = fmax(0.0, rate_gap - 0.005) * 0.22;
            if (is_hoard_shock) flight_drive += 0.0025;
            if (mode == 1 && a->cash_base > B_free_c) {
                flight_drive += 0.0045;
            } else if (mode == 2 && a->cash_base > B_free_c) {
                flight_drive *= fmax(0.06, 1.0 - 11.0 * fx_damper_rate);
            } else if (mode == 3) {
                /* Zero-Lag FX-CBF + Extreme Deterrence: fleeing during FX danger zone loses 10..45%,
                 * while staying in Living KOSPI earns 0% penalty + rising equity -> rational capital stays! */
                flight_drive *= fmax(0.02, exp(-14.0 * fx_damper_rate));
            }

            if (flight_drive > 0.0002 && a->cash_base > 30.0 * POP_PER_COHORT && rand01() < 0.25) {
                double want_krw = a->cash_base * fmin(0.015, flight_drive);
                double eff_damper = (mode >= 2) ? fx_damper_rate : 0.0;
                if (mode == 3 && a->malice_strikes >= 3 && fx_damper_rate > 0.01) {
                    /* Extreme FX attack deterrence on repeat malicious actors (up to 50%!) */
                    eff_damper = fmin(0.50, fx_damper_rate * 2.5);
                }
                double damper_krw = want_krw * eff_damper;
                double net_krw = want_krw - damper_krw;
                a->cash_base -= want_krw;
                if (damper_krw > 0.0) {
                    pool += damper_krw;
                    fx_damper_rev += damper_krw;
                }
                double usd_m = net_krw / fx;
                a->usd_offshore += usd_m;
                c[i_corp + (i % n_corp)].cash_base += net_krw;
                day_net_fx_outflow_b += usd_m / 1000.0;
            }

            /* B) Living KOSPI Long-Term Investment */
            if (mode >= 2 && a->cash_base > B_free_c * 1.05) {
                double invest = (a->cash_base - B_free_c) * 0.0045;
                double primary = invest * 0.20;
                double secondary = invest * 0.80;
                a->cash_base -= invest;
                a->kospi_long += invest;
                c[i_corp + (i % n_corp)].cash_base += primary;
                int s2 = i_mid + (i % n_mid);
                double s2_act = fmin(secondary, c[s2].kospi_long * 0.05);
                c[s2].kospi_long -= s2_act;
                c[s2].cash_base += s2_act;
                c[i_corp + (i % n_corp)].cash_base += (secondary - s2_act);
            } else if (mode == 1 && a->cash_base > B_free_c * 1.05) {
                /* O1: less domestic KOSPI inflow because half fled to USD! */
                double invest = (a->cash_base - B_free_c) * 0.0018;
                a->cash_base -= invest;
                a->kospi_long += invest;
                c[i_corp + (i % n_corp)].cash_base += invest * 0.20;
                int s2 = i_mid + (i % n_mid);
                double s2_act = fmin(invest * 0.80, c[s2].kospi_long * 0.05);
                c[s2].kospi_long -= s2_act;
                c[s2].cash_base += s2_act;
                c[i_corp + (i % n_corp)].cash_base += (invest * 0.80 - s2_act);
            }
        }

        /* Foreign Institutional Inflow into KOSPI when Korea is stable & low-volatility (O2/O3 bonus!) */
        if (mode >= 2 && kospi > 2800.0 && rate_gap < 0.028) {
            double foreign_in_b = 0.08 * ((kospi - 2600.0) / 1000.0);
            day_net_fx_outflow_b -= foreign_in_b;
        }

        /* === 7. ADAPTIVE Speculators + O3 Asymmetric Extreme Penalty ("Nuclear Deterrence") === */
        int spec_mult = is_spec_shock ? 3 : 1;
        for (int s = 0; s < n_spec; ++s) {
            Cohort *sa = &c[i_spec + s];
            Cohort *sb = &c[i_spec + ((s + 1) % n_spec)];
            double vol = fmin(sa->cash_base + sa->ubi_bal, 35.0 * POP_PER_COHORT) * 0.07 * (double)spec_mult * sa->spec_appetite;
            if (vol < 1.0) continue;

            double from_ubi = fmin(sa->ubi_bal, vol);
            sa->ubi_bal -= from_ubi;
            sa->cash_base -= (vol - from_ubi);

            if (mode == 0) {
                double stt = vol * 0.0018;
                sb->cash_base += (vol - stt);
                day_spec_turb += vol;
            } else {
                sa->malice_strikes++;
                double v_norm = is_spec_shock ? 1.6 : 1.0;
                double drag;
                if (mode == 3) {
                    /* ASYMMETRIC EXTREME PENALTY (Exponential Slashing on Repeat Malicious Intent!):
                     * - Honest citizens (strikes=0): 0% penalty, full UBI & boost!
                     * - 1st-2nd strike (warning): 6% friction
                     * - 3rd+ strike (confirmed malicious intent): escalates exponentially up to 50% SLASHING
                     *   + state_x reset to 0 + UBI revoked -> instant deterrence! */
                    if (sa->malice_strikes <= 2) {
                        drag = 0.06;
                    } else {
                        int k = sa->malice_strikes - 2;
                        drag = fmin(0.50, 0.12 * pow(1.45, (double)(k > 8 ? 8 : k)));
                        sa->state_x = 0.0;
                    }
                } else {
                    drag = fmin(0.16, 0.055 * v_norm * v_norm);
                }
                double seized = vol * drag;
                sb->cash_base += (vol - seized);
                pool += seized;
                spec_seized += seized;
                day_spec_turb += vol * ((mode == 3) ? 0.08 : 0.25);

                /* Adaptive Response: under O3 extreme deterrence, speculators quit 4x faster and pivot to honest KOSPI! */
                sa->spec_appetite *= (mode == 3) ? 0.965 : 0.9965;
                if (sa->spec_appetite < ((mode == 3) ? 0.01 : 0.06)) sa->spec_appetite = (mode == 3) ? 0.01 : 0.06;
                if (mode >= 2 && sa->spec_appetite < 0.25 && sa->cash_base > 80.0 * POP_PER_COHORT && rand01() < ((mode == 3) ? 0.06 : 0.03)) {
                    double piv = (sa->cash_base - 80.0 * POP_PER_COHORT) * 0.12;
                    sa->cash_base -= piv;
                    sa->kospi_long += piv;
                    c[i_corp + (s % n_corp)].cash_base += piv * 0.25;
                    int s2 = i_mid + (s % n_mid);
                    double s2a = fmin(piv * 0.75, c[s2].kospi_long * 0.05);
                    c[s2].kospi_long -= s2a;
                    c[s2].cash_base += s2a;
                    c[i_corp + (s % n_corp)].cash_base += (piv * 0.75 - s2a);
                }
            }
        }

        /* === 8. Corporate Wages & Dividends Recirculation === */
        for (int k = 0; k < n_corp; ++k) {
            Cohort *corp = &c[i_corp + k];
            if (corp->cash_base > corp_cash_each * 0.90) {
                double dist = (corp->cash_base - corp_cash_each * 0.90) * 0.85;
                corp->cash_base -= dist;
                int w1 = (int)(xorshift64() % (uint64_t)n_work);
                int w2 = (int)(xorshift64() % (uint64_t)n_work);
                int m1 = i_mid + (int)(xorshift64() % (uint64_t)n_mid);
                int h1 = i_wlth + (int)(xorshift64() % (uint64_t)n_wlth);
                c[w1].cash_base += dist * 0.30;
                c[w2].cash_base += dist * 0.30;
                c[m1].cash_base += dist * 0.22;
                c[h1].cash_base += dist * 0.18;
            }
        }

        /* === 9. Zener Spillway & UBI Auto-Recirculation (O1 & O2) === */
        if (mode >= 1) {
            const double B_free_c = 100.0 * POP_PER_COHORT;
            double gini_err = fmax(0.0, gini_now - 0.48);
            double pool_err = fmax(0.0, (pool_target - pool) / pool_target);
            double spill_rate = fmin(0.0020, 0.0004 + 0.010 * gini_err + 0.0008 * pool_err);
            for (int i = 0; i < i_corp; ++i) {
                Cohort *a = &c[i];
                if (a->idle_days > 45 && a->ubi_bal > 1.0) {
                    double d = a->ubi_bal * 0.006;
                    a->ubi_bal -= d;
                    pool += d;
                }
                if (a->cash_base > B_free_c && a->idle_days > 5) {
                    double sp = (a->cash_base - B_free_c) * spill_rate;
                    a->cash_base -= sp;
                    pool += sp;
                    if (a->role == C_WORKER) worker_decay += sp;
                }
            }
        }

        /* === 10. USD/KRW FX Dynamics + BOK FX Reserve Smoothing + Import Inflation Pass-Through === */
        ema_fx_outflow_b = 0.85 * ema_fx_outflow_b + 0.15 * fmax(0.0, day_net_fx_outflow_b);

        /* BOK FX Reserve Smoothing Intervention when FX spikes rapidly */
        double intervention_b = 0.0;
        if (fx > 1420.0 && day_net_fx_outflow_b > 0.15 && fx_reserves_b > 280.0) {
            intervention_b = fmin(day_net_fx_outflow_b * 0.45, 0.45);
            fx_reserves_b -= intervention_b;
            day_net_fx_outflow_b -= intervention_b;
        } else if (fx < 1330.0 && day_net_fx_outflow_b < -0.10 && fx_reserves_b < 460.0) {
            double buy_b = fmin(-day_net_fx_outflow_b * 0.35, 0.25);
            fx_reserves_b += buy_b;
            day_net_fx_outflow_b += buy_b;
        }

        /* FX equilibrium driven by net capital+trade flow AND US-KR interest rate differential */
        double fx_delta = day_net_fx_outflow_b * 18.0 + (fed_rate - bok_rate - 0.0075) * 42.0;
        /* Mean-reversion toward fundamental PPP (1350) when flows balance */
        fx_delta += (1350.0 - fx) * 0.0025;
        fx += fx_delta;
        if (fx < 1150.0) fx = 1150.0;
        if (fx > 2100.0) fx = 2100.0;
        if (fx > fx_peak) fx_peak = fx;

        /* REAL IMPORT INFLATION PASS-THROUGH (Even with 0% money printing, FX spike causes import CPI!) */
        double fx_import_pressure = fmax(0.0, (fx - 1350.0) / 1350.0) * 0.28; /* 28% Korea import pass-through! */
        double target_cpi = 1.0 + fx_import_pressure;
        cpi = 0.990 * cpi + 0.010 * target_cpi;

        /* KOSPI Valuation */
        double real_day_gdp = day_gdp / cpi;
        double earn_f = 0.65 + 0.35 * (ema_daily_gdp / cpi / daily_gdp_ref);
        double disc_f = (0.030 + 0.050) / (bok_rate + 0.050);
        double tot_klong = 0.0;
        for (int i = 0; i < i_corp; ++i) tot_klong += c[i].kospi_long;
        double cap_f = pow(fmax(0.5, tot_klong / (2200.0 * TRILLION)), 0.32);
        /* Severe FX crisis hurts foreign confidence in KOSPI */
        double fx_pen = 1.0 - 0.40 * fmax(0.0, (fx - 1450.0) / 1350.0);
        double spec_noise = ((rand01() - 0.5) * 2.0) * (day_spec_turb / (80.0 * TRILLION)) * 120.0;
        double k_fair = 2600.0 * earn_f * disc_f * cap_f * fx_pen;
        kospi = 0.96 * kospi + 0.04 * k_fair + spec_noise;
        if (kospi < 900.0) kospi = 900.0;
        if (kospi < kospi_min) kospi_min = kospi;
        double kr = (kospi - kospi_prev) / kospi_prev;
        kospi_vol_sq += kr * kr;
        kospi_prev = kospi;

        total_real_gdp += real_day_gdp;
        if (is_recession) recession_real_gdp += real_day_gdp;
        ema_daily_gdp = 0.94 * ema_daily_gdp + 0.06 * day_gdp;
    }

    double end_offshore_b = 0.0, sum_work_w = 0.0, sum_klong = 0.0, avg_app = 0.0;
    double sum_spec_end = 0.0, sum_spec_start = (double)n_spec * (180.0 + 150.0 + 25.0) * POP_PER_COHORT;
    for (int i = 0; i < i_corp; ++i) {
        end_offshore_b += c[i].usd_offshore / 1000.0;
        sum_klong += c[i].kospi_long;
        if (c[i].role == C_WORKER) {
            sum_work_w += c[i].cash_base + c[i].ubi_bal + c[i].kospi_long;
        }
        if (c[i].role == C_SPEC) {
            avg_app += c[i].spec_appetite;
            sum_spec_end += c[i].cash_base + c[i].ubi_bal + c[i].kospi_long + c[i].usd_offshore * fx;
        }
    }

    OpenReport rep;
    memset(&rep, 0, sizeof(rep));
    rep.name = name;
    rep.fx_end = fx;
    rep.fx_peak = fx_peak;
    rep.fx_reserves_end_b = fx_reserves_b;
    rep.import_cpi_5y_pct = (cpi - 1.0) * 100.0;
    rep.bok_rate_avg_pct = (bok_sum / (double)DAYS) * 100.0;
    rep.bok_rate_peak_pct = bok_peak * 100.0;
    rep.kospi_end = kospi;
    rep.kospi_min = kospi_min;
    rep.kospi_vol_pct = sqrt(kospi_vol_sq / (double)DAYS) * sqrt(252.0) * 100.0;
    rep.kospi_long_tril = sum_klong / TRILLION;
    rep.offshore_flight_b = end_offshore_b - start_offshore_b;
    rep.annual_real_gdp_tril = (total_real_gdp / 5.0) / TRILLION;
    rep.recession_gdp_tril = recession_real_gdp / TRILLION;
    rep.trade_surplus_5y_b = trade_surplus_b;
    rep.worker_real_mkrw = (sum_work_w / cpi) / (n_work * POP_PER_COHORT) * 100.0;
    rep.honest_worker_gain_pct = (rep.worker_real_mkrw - 2500.0) / 2500.0 * 100.0;
    rep.worker_interest_tril = worker_interest / TRILLION;
    rep.worker_decay_tril = worker_decay / TRILLION;
    rep.monthly_ubi_krw = (total_ubi_5y / 60.0) / ((double)i_corp * POP_PER_COHORT) * 1000000.0;
    rep.monthly_ubi_y5_krw = (total_ubi_y5 / 12.0) / ((double)i_corp * POP_PER_COHORT) * 1000000.0;
    rep.gini_start = gini_start;
    rep.gini_end = compute_gini(c, N_COHORTS, fx);
    rep.pool_end_tril = pool / TRILLION;
    rep.fx_damper_rev_tril = fx_damper_rev / TRILLION;
    rep.spec_seized_tril = spec_seized / TRILLION;
    rep.spec_adapted_pct = (1.0 - (avg_app / (double)n_spec)) * 100.0;
    rep.spec_real_pnl_pct = ((sum_spec_end / cpi) - sum_spec_start) / sum_spec_start * 100.0;
    return rep;
}

int main(void) {
    OpenReport r[4];
    r[0] = run_open_korea(0, "O0_Current_Open_Korea");
    r[1] = run_open_korea(1, "O1_Domestic_MPC_NoFXGate");
    r[2] = run_open_korea(2, "O2_OpenKorea_FX_MPC");
    r[3] = run_open_korea(3, "O3_ExtremeDeterrence_FX_MPC");

    printf("==========================================================================================================\n");
    printf("  OPEN-ECONOMY SOUTH KOREA (51.7M) 5-YEAR DIGITAL TWIN — USD/KRW(1350) + US Fed(5.5%%) + Extreme Deterrence\n");
    printf("==========================================================================================================\n");
    for (int i = 0; i < 4; ++i) {
        printf("[%s]\n", r[i].name);
        printf("  USD/KRW FX: End %6.0f원 (Peak %6.0f원) | FX Reserves: $%5.1fB (Start $415B) | Flight: %+6.1fB USD\n",
               r[i].fx_end, r[i].fx_peak, r[i].fx_reserves_end_b, r[i].offshore_flight_b);
        printf("  Import CPI Inflation: %5.2f%% | BOK Rate: Avg %.2f%% (Peak %.2f%%) | Trade Surplus: $%+.1fB\n",
               r[i].import_cpi_5y_pct, r[i].bok_rate_avg_pct, r[i].bok_rate_peak_pct, r[i].trade_surplus_5y_b);
        printf("  KOSPI: End %6.0f pt (Min %5.0f, Vol %4.1f%%) | KOSPI Long Capital: %6.1f조 원\n",
               r[i].kospi_end, r[i].kospi_min, r[i].kospi_vol_pct, r[i].kospi_long_tril);
        printf("  Annual Real GDP: %6.1f조/년 | Y3 Recession GDP: %5.1f조 | Worker Interest: %5.1f조 | Decay: %.3f조\n",
               r[i].annual_real_gdp_tril, r[i].recession_gdp_tril, r[i].worker_interest_tril, r[i].worker_decay_tril);
        printf("  Honest Worker Real Wealth: %5.0f만원 (%+5.1f%%) | Speculator Real P&L: %+5.1f%% | Spec Quit: %4.1f%%\n",
               r[i].worker_real_mkrw, r[i].honest_worker_gain_pct, r[i].spec_real_pnl_pct, r[i].spec_adapted_pct);
        printf("  Monthly UBI (5Y Avg / Y5 Steady): %7.0f원 / %7.0f원 | Gini: %.3f -> %.3f | Pool End: %5.1f조\n",
               r[i].monthly_ubi_krw, r[i].monthly_ubi_y5_krw, r[i].gini_start, r[i].gini_end, r[i].pool_end_tril);
        printf("  Spec Seized: %5.1f조 | FX Damper Rev: %5.1f조\n",
               r[i].spec_seized_tril, r[i].fx_damper_rev_tril);
        printf("----------------------------------------------------------------------------------------------------------\n");
    }
    return 0;
}
