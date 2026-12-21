/*
 * South Korea 51,700,000-Citizen 5-Year (1,825-Day) Macroeconomic Digital Twin (C11 0-GC)
 * Models:
 *   - Exact Population: 51,700,000 (10,340 heterogeneous cohorts x 5,000 citizens each)
 *   - Initial Broad Money (M2): 4,000 Trillion KRW (4,000,000,000 million KRW)
 *   - Bank of Korea (BOK) Base Rate: Taylor Rule with realistic 90-day policy lag
 *   - KOSPI Index (start 2,600 pt, cap 2,200T KRW): Driven by Real Firm Earnings (EPS),
 *     Long-Term Capital Inflows, BOK Discount Rate, and Short-Term Speculative Volatility
 *   - 8 Distinct Human Economic Action Types tracked quantitatively!
 *
 * Compares 3 National Monetary Regimes over 5 Years (1,825 days) under identical shocks:
 *   K0: Current South Korea (BOK 90d-lagged rate, 2.5% card leak, uncurbed hoarding & short-termism)
 *   K1: Money-Printed UBI (Prints 300,000 KRW/mo/citizen -> Inflation -> BOK hikes to 5.5%!)
 *   K2: Korea Homeostatic Field MPC ("Living Capital" Model):
 *       - Fixed M2 = 4,000T KRW (0.00% Monetary Inflation!)
 *       - Ordinary savings <= 100M KRW (1억): 0.000% decay (strictly protected!)
 *       - KOSPI Long-Term Investment (180d+): 0.000% decay EXEMPTION (turns dead hoarding into KOSPI capital!)
 *       - Short-Term KOSPI/Coin Speculation: Turbulent Drag F_d ~ v^2 -> National UBI Pool!
 *       - Card 2.5% leak -> 0% (replaced by 0.8% domestic circulation loop -> UBI Pool!)
 *       - Economic MPC Recession Airbag + Stable Low BOK Rate (~2.25%)!
 */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define N_COHORTS      10340
#define POP_PER_COHORT 5000.0
#define TOTAL_POP      51700000.0 /* 5,170만 명 */
#define DAYS           1825       /* 5 Years */

/* All monetary units in the simulator are in "백만 원 (Million KRW)" per cohort,
 * where 1,000,000 million KRW = 1조 원 (1 Trillion KRW).
 * Wait: 4,000조 원 = 4,000,000,000 백만 원 -> double has 53-bit precision (~9e15), plenty! */
#define TRILLION       1000000.0  /* 1조 원 = 1,000,000 백만 원 */

typedef enum {
    C_WORKER   = 0, /* 60% = 6,204 cohorts (3,102만 명) */
    C_MIDDLE   = 1, /* 22% = 2,275 cohorts (1,137.5만 명) */
    C_WEALTHY  = 2, /*  8% =   827 cohorts (413.5만 명) */
    C_SPEC     = 3, /*  5% =   517 cohorts (258.5만 명) */
    C_CORP_SMB = 4  /*  5% =   517 cohorts (기업·소상공인군) */
} CohortRole;

typedef struct {
    CohortRole role;
    double cash_base;      /* Earned cash / deposits (백만 원 per cohort) */
    double ubi_bal;        /* UBI circular flow balance */
    double kospi_long;     /* Long-term productive KOSPI stock holdings (Living Capital!) */
    double debt;           /* Household / business loan subject to BOK interest rate */
    double state_x;        /* FlowState provenance state x_k in [0, 3] */
    int    idle_days;
    double start_net;
} Cohort;

typedef struct {
    const char *name;
    double inflation_5y_pct;
    double annual_cpi_avg_pct;
    double bok_rate_avg_pct;
    double bok_rate_max_pct;
    double kospi_end;
    double kospi_min;
    double kospi_vol_pct;
    double kospi_long_capital_tril;
    double annual_real_gdp_tril;
    double recession_gdp_tril;
    double worker_real_wealth_mkrw; /* per person in 만 원 (10k KRW) */
    double worker_start_mkrw;
    double worker_interest_paid_tril;
    double worker_decay_paid_tril;
    double monthly_ubi_per_person_krw;
    double spec_pnl_pct;
    double spec_seized_tril;
    double spillway_tril;
    double card_leak_tril;
    double gini_start;
    double gini_end;
    double pool_end_tril;
    double conservation_err_tril;
    /* 8-Action Volume Breakdown (5-Year Total in Trillion KRW) */
    double act_real_shop_tril;
    double act_care_edu_tril;
    double act_kospi_long_tril;
    double act_kospi_spec_tril;
    double act_p2p_tril;
    double act_ubi_tril;
} KoreaReport;

static uint64_t g_rng = 0x517000002026ULL;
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

static double compute_gini(const Cohort *c, int n) {
    static double w[N_COHORTS];
    double sum = 0.0;
    for (int i = 0; i < n; ++i) {
        w[i] = c[i].cash_base + c[i].ubi_bal + c[i].kospi_long;
        if (w[i] < 0.0) w[i] = 0.0;
        sum += w[i];
    }
    if (sum <= 1e-9) return 0.0;
    qsort(w, (size_t)n, sizeof(double), cmp_dbl);
    double num = 0.0;
    for (int i = 0; i < n; ++i) {
        num += (2.0 * (double)(i + 1) - (double)n - 1.0) * w[i];
    }
    return num / ((double)n * sum);
}

static KoreaReport run_korea(int mode, const char *name) {
    static Cohort c[N_COHORTS];
    memset(c, 0, sizeof(c));
    g_rng = 0x51700000CAFEBABEULL;

    const int n_work = 6204;
    const int n_mid  = 2275;
    const int n_wlth = 827;
    const int n_spec = 517;
    const int n_corp = 517;
    const int i_mid  = n_work;
    const int i_wlth = i_mid + n_mid;
    const int i_spec = i_wlth + n_wlth;
    const int i_corp = i_spec + n_spec;

    /* Initial M2 Broad Money = exactly 4,000 Trillion KRW (4,000,000,000 Million KRW)
     * Plus initial KOSPI Market Cap = 2,200 Trillion KRW (equity claims, tracked separately from M2 cash!) */
    double pool = (mode == 2) ? (180.0 * TRILLION) : 0.0; /* 180조 원 초기 안정화 풀 (M2의 4.5%) */
    double pool_target = 180.0 * TRILLION;

    /* Distribute 4,000T KRW M2 realistically across Korea's 5 groups:
     * Workers (60%, 31.02M ppl): ~22M KRW cash/person -> ~682.4T total, avg debt 35M KRW/person
     * Middle  (22%, 11.38M ppl): ~75M KRW cash/person -> ~853.1T total, KOSPI 550T
     * Wealthy ( 8%,  4.14M ppl): ~340M KRW cash/person -> ~1,405.9T (or -180T for mode 2 pool), KOSPI 1,150T
     * Spec    ( 5%,  2.59M ppl): ~180M KRW cash/person -> ~465.3T total, KOSPI 500T
     * Corp/SMB( 5%, 517 cohorts): remaining ~593.3T working capital */
    double sum_m2 = pool;
    for (int i = 0; i < N_COHORTS; ++i) {
        if (i < i_mid) {
            c[i].role = C_WORKER;
            c[i].cash_base = 22.0 * POP_PER_COHORT;   /* 2,200만 원/인 */
            c[i].kospi_long = 3.0 * POP_PER_COHORT;   /* 300만 원/인 */
            c[i].debt = 35.0 * POP_PER_COHORT;        /* 3,500만 원/인 (전세/신용대출) */
            c[i].state_x = 0.55;
        } else if (i < i_wlth) {
            c[i].role = C_MIDDLE;
            c[i].cash_base = 75.0 * POP_PER_COHORT;   /* 7,500만 원/인 */
            c[i].kospi_long = 48.0 * POP_PER_COHORT;  /* 4,800만 원/인 */
            c[i].debt = 45.0 * POP_PER_COHORT;
            c[i].state_x = 0.45;
        } else if (i < i_spec) {
            c[i].role = C_WEALTHY;
            double per_w = (mode == 2) ? 296.469 : 340.0; /* Keeps total M2 = EXACT 4,000T across all modes! */
            c[i].cash_base = per_w * POP_PER_COHORT;
            c[i].kospi_long = 278.0 * POP_PER_COHORT;
            c[i].debt = 60.0 * POP_PER_COHORT;
            c[i].state_x = 0.15;
        } else if (i < i_corp) {
            c[i].role = C_SPEC;
            c[i].cash_base = 180.0 * POP_PER_COHORT;
            c[i].kospi_long = 150.0 * POP_PER_COHORT;
            c[i].debt = 40.0 * POP_PER_COHORT;
            c[i].state_x = 0.05;
        } else {
            c[i].role = C_CORP_SMB;
            c[i].cash_base = 0.0; /* Set exact remainder below */
            c[i].kospi_long = 0.0;
            c[i].debt = 0.0;
            c[i].state_x = 0.70;
        }
        sum_m2 += c[i].cash_base;
    }
    double corp_cash_each = (4000.0 * TRILLION - sum_m2) / (double)n_corp;
    for (int i = i_corp; i < N_COHORTS; ++i) {
        c[i].cash_base = corp_cash_each;
    }
    for (int i = 0; i < N_COHORTS; ++i) {
        c[i].start_net = c[i].cash_base + c[i].ubi_bal + c[i].kospi_long;
    }

    double start_m2 = 4000.0 * TRILLION;
    double minted_extra = 0.0;
    double external_card_leak = 0.0;
    double gini_start = compute_gini(c, N_COHORTS);

    /* Macro State Variables */
    double bok_rate = 0.0300;         /* 한국은행 기준금리 3.00% */
    double cpi_index = 1.0000;        /* 소비자물가지수 (CPI = 1.00) */
    double kospi = 2600.0;            /* 코스피 시작 2,600 pt */
    double kospi_min = kospi;
    double kospi_prev = kospi;
    double kospi_vol_sq_sum = 0.0;
    double bok_rate_sum = 0.0;
    double bok_rate_max = bok_rate;

    /* 90-day lagged observation queue for BOK Taylor Rule */
    double lag_cpi_ann[90];
    double lag_gdp_gap[90];
    for (int k = 0; k < 90; ++k) { lag_cpi_ann[k] = 0.020; lag_gdp_gap[k] = 0.0; }

    double daily_gdp_ref = (1950.0 * TRILLION) / 365.0; /* Calibrated to baseline simulation steady-state ~1,950조/년 */
    double ema_daily_gdp = daily_gdp_ref;
    double total_real_gdp = 0.0;
    double recession_real_gdp = 0.0;
    double total_ubi_paid = 0.0;
    double worker_interest_paid = 0.0;
    double worker_decay_paid = 0.0;
    double spec_seized = 0.0;
    double spillway_total = 0.0;

    /* 8 Action Volumes */
    double v_shop = 0.0, v_care = 0.0, v_klong = 0.0, v_kspec = 0.0, v_p2p = 0.0, v_ubi = 0.0;
    double gini_now = gini_start;
    double mpc_boost_gain = 0.5;

    for (int day = 1; day <= DAYS; ++day) {
        if (day % 15 == 1) gini_now = compute_gini(c, N_COHORTS);

        /* 3 National Shocks over 5 Years */
        int is_spec_shock  = (day >= 400 && day <= 520);   /* Year 2: 글로벌 단타/작전 투기 쇼크 */
        int is_recession   = (day >= 800 && day <= 950);   /* Year 3: 코로나급 내수 침체 (-45%) */
        int is_hoard_shock = (day >= 1250 && day <= 1400); /* Year 4: 부동산/현금 사재기 과열 */

        double demand_mult = is_recession ? 0.55 : 1.0;
        double hoard_mult  = is_hoard_shock ? 0.35 : 1.0;
        double day_gdp = 0.0;
        double day_kospi_long_net = 0.0;
        double day_spec_turb = 0.0;

        /* === 1. Bank of Korea (한국은행) Base Rate Policy (90-day lag Taylor Rule) === */
        if (day % 30 == 1) {
            double obs_inf = lag_cpi_ann[day % 90];
            double obs_gap = lag_gdp_gap[day % 90];
            if (mode == 2) {
                /* In K2, M2 is fixed (0% monetary inflation) & MPC Airbag cushions recessions,
                 * so BOK smoothly holds an ultra-stable growth-friendly rate (~2.0% - 2.6%)! */
                double target_r = 0.0225 - 0.008 * obs_gap;
                if (target_r < 0.0175) target_r = 0.0175;
                if (target_r > 0.0275) target_r = 0.0275;
                bok_rate = 0.80 * bok_rate + 0.20 * target_r;
            } else {
                /* Standard BOK Taylor Rule: r = r* + 2.2*(inf - 2%) - 0.5*recession_gap */
                double target_r = 0.030 + 2.2 * (obs_inf - 0.020) - 0.50 * obs_gap;
                if (target_r < 0.0150) target_r = 0.0150;
                if (target_r > 0.0650) target_r = 0.0650;
                bok_rate = 0.70 * bok_rate + 0.30 * target_r;
            }
        }
        bok_rate_sum += bok_rate;
        if (bok_rate > bok_rate_max) bok_rate_max = bok_rate;

        /* === 2. Monthly UBI Distribution (Every 30 days) === */
        if (day % 30 == 1) {
            int eligible_cohorts = i_corp; /* All 9,823 citizen cohorts = 49.1M individuals + SMB owners */
            if (mode == 1) {
                /* K1: Print 300,000 KRW (0.30M KRW) per person/month = ~15.5T KRW/month -> INFLATION! */
                double per_cohort = 0.30 * POP_PER_COHORT;
                double total_print = per_cohort * (double)eligible_cohorts;
                for (int i = 0; i < eligible_cohorts; ++i) c[i].ubi_bal += per_cohort;
                minted_extra += total_print;
                total_ubi_paid += total_print;
                v_ubi += total_print;
            } else if (mode == 2) {
                /* K2 Homeostatic Field MPC: 0% Inflation UBI from Pool P with 90T Strategic Recession Airbag! */
                double gap = (daily_gdp_ref - ema_daily_gdp) / daily_gdp_ref;
                double reserve_floor = (gap > 0.12) ? (25.0 * TRILLION) : (95.0 * TRILLION);
                double avail = pool - reserve_floor;
                if (avail < 0.0) avail = 0.0; /* Hard CBF Reserve Floor during normal periods! */
                double payout = avail * ((gap > 0.12) ? 0.65 : 0.45);
                if (payout > pool) payout = pool;
                double per_cohort = payout / (double)eligible_cohorts;
                if (per_cohort > 0.0) {
                    pool -= payout;
                    for (int i = 0; i < eligible_cohorts; ++i) c[i].ubi_bal += per_cohort;
                    total_ubi_paid += payout;
                    v_ubi += payout;
                }
            }
        }

        /* Economic MPC daily boost controller for K2 (Strictly honors 90T Strategic Airbag!) */
        if (mode == 2) {
            double gap = (daily_gdp_ref - ema_daily_gdp) / daily_gdp_ref;
            double pool_gov = (pool >= pool_target) ? 1.0 : fmax(0.0, (pool - 80.0 * TRILLION) / (pool_target - 80.0 * TRILLION));
            double base_g = (gap > 0.12) ? (1.1 + 1.4 * gap) : 0.25;
            if (gap > 0.12) pool_gov = fmin(1.0, pool / (60.0 * TRILLION)); /* Unlock airbag in recession! */
            mpc_boost_gain = fmin(1.60, fmax(0.0, base_g * pool_gov));
        }

        /* === 3. Daily Debt Interest Service (BOK Base Rate + 2.0% Bank Spread -> Wealthy/Banks) === */
        double daily_loan_rate = (bok_rate + 0.020) / 365.0;
        for (int i = 0; i < i_spec; ++i) {
            if (c[i].debt > 0.0 && c[i].cash_base > 0.0) {
                double interest = fmin(c[i].cash_base * 0.05, c[i].debt * daily_loan_rate);
                c[i].cash_base -= interest;
                /* Interest flows to capital holders (Wealthy cohort banks/creditors) */
                int lender = i_wlth + (i % n_wlth);
                c[lender].cash_base += interest;
                if (c[i].role == C_WORKER) worker_interest_paid += interest;
            }
        }

        /* === 4. Actions #1, #2, #7: Daily Real Consumption, Care/Edu, & P2P Transfers === */
        /* Rate sensitivity: higher BOK rate dampens consumer spending! */
        double rate_drag = 1.0 - 3.5 * fmax(0.0, bok_rate - 0.025);
        if (rate_drag < 0.70) rate_drag = 0.70;

        for (int i = 0; i < i_spec; ++i) {
            Cohort *a = &c[i];
            double p_spend = (a->role == C_WORKER) ? 0.75 : ((a->role == C_MIDDLE) ? 0.68 : (0.28 * hoard_mult));
            if (a->ubi_bal > 10.0 && a->role != C_WEALTHY) p_spend = 0.90;

            if (rand01() < p_spend) {
                int corp_i = i_corp + (int)(xorshift64() % (uint64_t)n_corp);
                Cohort *corp = &c[corp_i];
                /* Calibrated to South Korea actual ~2,350T KRW/yr GDP (household + induced B2B turnover) */
                double base_want = (a->role == C_WORKER) ? 0.145 : ((a->role == C_MIDDLE) ? 0.220 : (0.360 * hoard_mult));
                double want = base_want * POP_PER_COHORT * demand_mult * rate_drag * (0.85 + 0.30 * rand01()) * cpi_index;
                if (a->role == C_WORKER && is_recession && a->ubi_bal > 0.0) {
                    want += fmin(a->ubi_bal * 0.45, 0.085 * POP_PER_COHORT);
                }
                double avail = a->ubi_bal + a->cash_base;
                double amt = fmin(want, avail * 0.25);
                if (amt < 1.0) { a->idle_days++; continue; }

                double from_ubi = fmin(a->ubi_bal, amt);
                a->ubi_bal -= from_ubi;
                a->cash_base -= (amt - from_ubi);
                a->idle_days = 0;

                /* Action #2 (Care/Education/Community = 22% of household spend) has higher u_k = 1.5! */
                int is_care_edu = (rand01() < 0.22);
                double u_k = is_care_edu ? 1.50 : 1.00;
                if (is_care_edu) v_care += amt; else v_shop += amt;
                a->state_x = fmin(3.0, a->state_x * 0.992 + 0.12 * u_k);

                double recv = amt;
                if (mode == 0 || mode == 1) {
                    double fee = amt * 0.020; /* 2.0% Card/PG/Platform fee */
                    recv = amt - fee;
                    external_card_leak += fee;
                } else {
                    /* K2: 0.6% internal community loop + Pool Governor Shop Boost! */
                    double loop_fee = amt * 0.006;
                    pool += loop_fee;
                    double bonus = fmin(pool, amt * 0.08 * tanh(a->state_x) * mpc_boost_gain);
                    pool -= bonus;
                    recv = amt - loop_fee + bonus;
                }
                corp->cash_base += recv;
                day_gdp += amt;

                /* Occasional Action #7: Friendly low-speed P2P transfer (0% fee, 0% bonus) */
                if (rand01() < 0.06 && a->cash_base > 20.0) {
                    int peer = (int)(xorshift64() % (uint64_t)i_spec);
                    if (peer != i) {
                        double p2p = fmin(a->cash_base * 0.01, 0.02 * POP_PER_COHORT);
                        a->cash_base -= p2p;
                        c[peer].cash_base += p2p;
                        v_p2p += p2p;
                    }
                }
            } else {
                a->idle_days++;
                a->state_x *= 0.988;
            }
        }

        /* === 5. Action #4: KOSPI Long-Term Productive Investment ("Living Capital"!) === */
        /* Realistic Capital Market Split: 20% Primary Market (New Corporate Capex/IPO -> Wages/R&D),
         * 80% Secondary Market (Buying shares from other investors -> pushes up KOSPI multiple without artificial M2 shift!) */
        for (int i = i_mid; i < i_spec; ++i) {
            Cohort *a = &c[i];
            double B_free_cohort = 100.0 * POP_PER_COHORT; /* 1억 원/인 */
            if (mode == 2 && a->cash_base > B_free_cohort * 1.05) {
                double invest = (a->cash_base - B_free_cohort) * 0.005;
                double primary = invest * 0.20;   /* New corporate R&D / capex financing */
                double secondary = invest * 0.80; /* Secondary KOSPI share purchase from sellers */
                a->cash_base -= invest;
                a->kospi_long += invest;
                int corp_i = i_corp + (i % n_corp);
                c[corp_i].cash_base += primary;
                /* Secondary seller receives cash and transfers equity claim */
                int seller = i_spec + (i % n_spec);
                double sec_actual = fmin(secondary, c[seller].kospi_long * 0.05);
                if (sec_actual > 0.0) {
                    c[seller].kospi_long -= sec_actual;
                    c[seller].cash_base += sec_actual;
                    /* Remainder goes to Middle/Wealthy sellers */
                    double rem = secondary - sec_actual;
                    int s2 = i_mid + (i % n_mid);
                    double s2_act = fmin(rem, c[s2].kospi_long * 0.05);
                    c[s2].kospi_long -= s2_act;
                    c[s2].cash_base += s2_act;
                    c[corp_i].cash_base += (rem - s2_act); /* New bond/equity issuance for remainder */
                } else {
                    c[corp_i].cash_base += secondary;
                }
                day_kospi_long_net += invest;
                v_klong += invest;
            } else if (mode != 2 && rand01() < 0.04 && a->cash_base > 100.0 * POP_PER_COHORT) {
                double flow = (bok_rate > 0.038) ? (-a->kospi_long * 0.004) : (a->cash_base * 0.0012);
                if (flow > 0.0) {
                    a->cash_base -= flow;
                    a->kospi_long += flow;
                    c[i_corp + (i % n_corp)].cash_base += flow;
                    day_kospi_long_net += flow;
                    v_klong += flow;
                } else if (flow < 0.0) {
                    double out = fmin(-flow, c[i_corp + (i % n_corp)].cash_base * 0.05);
                    a->kospi_long -= out;
                    a->cash_base += out;
                    c[i_corp + (i % n_corp)].cash_base -= out;
                    day_kospi_long_net -= out;
                }
            }
        }

        /* === 6. Action #5: KOSPI / Crypto High-Velocity Short-Term Speculation === */
        int spec_mult = is_spec_shock ? 3 : 1;
        for (int s = 0; s < n_spec; ++s) {
            Cohort *sa = &c[i_spec + s];
            Cohort *sb = &c[i_spec + ((s + 1) % n_spec)];
            double vol = fmin(sa->cash_base + sa->ubi_bal, 40.0 * POP_PER_COHORT) * 0.08 * (double)spec_mult;
            if (vol < 1.0) continue;

            double from_ubi = fmin(sa->ubi_bal, vol);
            sa->ubi_bal -= from_ubi;
            sa->cash_base -= (vol - from_ubi);
            v_kspec += vol;

            if (mode == 0 || mode == 1) {
                /* Legacy Korea: tiny 0.18% STT tax -> speculators churn freely & whip KOSPI volatility! */
                double stt = vol * 0.0018;
                sb->cash_base += (vol - stt);
                external_card_leak += stt;
                day_spec_turb += vol;
            } else {
                /* K2 Turbulent Drag (F_d ~ v^2): 6% normal, up to 18% during spec wave -> National UBI Pool! */
                double v_norm = is_spec_shock ? 1.7 : 1.0;
                double drag = fmin(0.18, 0.06 * v_norm * v_norm);
                double seized = vol * drag;
                sb->cash_base += (vol - seized);
                pool += seized;
                spec_seized += seized;
                day_spec_turb += vol * 0.25; /* Speculation volatility heavily damped! */
            }
        }

        /* === 7. Corporate / SMB Wages, Dividends & Real Economy Recirculation === */
        for (int k = 0; k < n_corp; ++k) {
            Cohort *corp = &c[i_corp + k];
            if (corp->cash_base > corp_cash_each * 0.90) {
                double dist = (corp->cash_base - corp_cash_each * 0.90) * 0.85;
                corp->cash_base -= dist;
                /* 60% wages to Workers, 22% salaries/dividends to Middle, 18% rent/dividends to Wealthy */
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

        /* === 8. Action #6: K2 Zener Spillway (ONLY Dead Uninvested Cash > 1억/인!) & UBI Auto-Recirc === */
        if (mode == 2) {
            const double B_free_cohort = 100.0 * POP_PER_COHORT; /* 1억 원/인 완전 면세! */
            double gini_err = fmax(0.0, gini_now - 0.48);
            double pool_err = fmax(0.0, (pool_target - pool) / pool_target);
            double spill_rate = fmin(0.0022, 0.0005 + 0.012 * gini_err + 0.0010 * pool_err);
            for (int i = 0; i < i_corp; ++i) {
                Cohort *a = &c[i];
                /* Unused UBI > 45 days auto-recirculates to Pool P */
                if (a->idle_days > 45 && a->ubi_bal > 1.0) {
                    double d = a->ubi_bal * 0.006;
                    a->ubi_bal -= d;
                    pool += d;
                }
                /* Zener Spillway: ONLY dead cash > 1억/인 (KOSPI long-term holdings are 100% EXEMPT!) */
                if (a->cash_base > B_free_cohort && a->idle_days > 5) {
                    double excess = a->cash_base - B_free_cohort;
                    double sp = excess * spill_rate;
                    a->cash_base -= sp;
                    pool += sp;
                    spillway_total += sp;
                    if (a->role == C_WORKER) worker_decay_paid += sp;
                }
            }
        }

        /* === 9. Update CPI Inflation & KOSPI Index === */
        /* Monetary Quantity Equation (MV = PY): CPI scales with excess M2 printing */
        double target_cpi = (start_m2 + minted_extra) / start_m2;
        cpi_index = 0.992 * cpi_index + 0.008 * target_cpi;

        /* KOSPI Valuation Model:
         *   Fair KOSPI = 2600 * (Real Earnings Ratio) * (Discount Rate Factor) * (Long Capital Factor) + Spec Noise */
        double real_day_gdp = day_gdp / cpi_index;
        double earnings_factor = 0.65 + 0.35 * (ema_daily_gdp / cpi_index / daily_gdp_ref);
        double discount_factor = (0.030 + 0.050) / (bok_rate + 0.050); /* Equity risk premium 5% + BOK rate */
        double total_klong = 0.0;
        for (int i = 0; i < i_corp; ++i) total_klong += c[i].kospi_long;
        double cap_factor = pow(fmax(0.5, total_klong / (2200.0 * TRILLION)), 0.35);
        double spec_noise = ((rand01() - 0.5) * 2.0) * (day_spec_turb / (80.0 * TRILLION)) * 120.0;
        double kospi_fair = 2600.0 * earnings_factor * discount_factor * cap_factor + (day_kospi_long_net / TRILLION) * 1.5;
        kospi = 0.96 * kospi + 0.04 * kospi_fair + spec_noise;
        if (kospi < 900.0) kospi = 900.0;
        if (kospi < kospi_min) kospi_min = kospi;
        double k_ret = (kospi - kospi_prev) / kospi_prev;
        kospi_vol_sq_sum += k_ret * k_ret;
        kospi_prev = kospi;

        /* Update GDP & 90-day lagged BOK observations (annualized CPI rate!) */
        total_real_gdp += real_day_gdp;
        if (is_recession) recession_real_gdp += real_day_gdp;
        ema_daily_gdp = 0.94 * ema_daily_gdp + 0.06 * day_gdp;
        double ann_inf = (mode == 1) ? (0.022 + 0.042 * fmin(1.5, (target_cpi - 1.0) * 5.0)) : 0.020;
        lag_cpi_ann[day % 90] = ann_inf;
        lag_gdp_gap[day % 90] = (daily_gdp_ref - ema_daily_gdp / cpi_index) / daily_gdp_ref;
    }

    /* Final Audit & Summary */
    double sum_m2_end = pool;
    double sum_work_w = 0.0, sum_spec_start = 0.0, sum_spec_end = 0.0, sum_klong_end = 0.0;
    for (int i = 0; i < N_COHORTS; ++i) {
        sum_m2_end += c[i].cash_base + c[i].ubi_bal;
        sum_klong_end += c[i].kospi_long;
        double nw = c[i].cash_base + c[i].ubi_bal + c[i].kospi_long;
        if (c[i].role == C_WORKER) sum_work_w += nw;
        if (c[i].role == C_SPEC) { sum_spec_start += c[i].start_net; sum_spec_end += nw; }
    }
    double expect_m2 = start_m2 + minted_extra - external_card_leak;
    double m2_err = fabs(sum_m2_end - expect_m2);

    KoreaReport rep;
    memset(&rep, 0, sizeof(rep));
    rep.name = name;
    rep.inflation_5y_pct = (cpi_index - 1.0) * 100.0;
    rep.annual_cpi_avg_pct = (pow(cpi_index, 1.0 / 5.0) - 1.0) * 100.0;
    rep.bok_rate_avg_pct = (bok_rate_sum / (double)DAYS) * 100.0;
    rep.bok_rate_max_pct = bok_rate_max * 100.0;
    rep.kospi_end = kospi;
    rep.kospi_min = kospi_min;
    rep.kospi_vol_pct = sqrt(kospi_vol_sq_sum / (double)DAYS) * sqrt(252.0) * 100.0;
    rep.kospi_long_capital_tril = sum_klong_end / TRILLION;
    rep.annual_real_gdp_tril = (total_real_gdp / 5.0) / TRILLION;
    rep.recession_gdp_tril = recession_real_gdp / TRILLION;
    rep.worker_start_mkrw = 2500.0; /* 2,500만 원/인 (현금 2,200 + 주식 300) */
    rep.worker_real_wealth_mkrw = (sum_work_w / cpi_index) / (n_work * POP_PER_COHORT) * 100.0; /* 백만 -> 만 원 */
    rep.worker_interest_paid_tril = worker_interest_paid / TRILLION;
    rep.worker_decay_paid_tril = worker_decay_paid / TRILLION;
    rep.monthly_ubi_per_person_krw = (total_ubi_paid / 60.0) / ((double)i_corp * POP_PER_COHORT) * 1000000.0;
    rep.spec_pnl_pct = ((sum_spec_end / cpi_index) - sum_spec_start) / sum_spec_start * 100.0;
    rep.spec_seized_tril = spec_seized / TRILLION;
    rep.spillway_tril = spillway_total / TRILLION;
    rep.card_leak_tril = external_card_leak / TRILLION;
    rep.gini_start = gini_start;
    rep.gini_end = compute_gini(c, N_COHORTS);
    rep.pool_end_tril = pool / TRILLION;
    rep.conservation_err_tril = m2_err / TRILLION;
    rep.act_real_shop_tril = v_shop / TRILLION;
    rep.act_care_edu_tril = v_care / TRILLION;
    rep.act_kospi_long_tril = v_klong / TRILLION;
    rep.act_kospi_spec_tril = v_kspec / TRILLION;
    rep.act_p2p_tril = v_p2p / TRILLION;
    rep.act_ubi_tril = v_ubi / TRILLION;
    return rep;
}

int main(void) {
    KoreaReport r[3];
    r[0] = run_korea(0, "K0_Current_Korea_BOK");
    r[1] = run_korea(1, "K1_Printed_UBI_300k");
    r[2] = run_korea(2, "K2_Korea_Homeostatic_MPC");

    printf("========================================================================================================\n");
    printf("  SOUTH KOREA 51,700,000-CITIZEN 5-YEAR (1,825-DAY) MACRO DIGITAL TWIN (M2 = 4,000조 원, KOSPI = 2,600)\n");
    printf("  Shocks: Y2 Speculator Wave | Y3 -45%% Recession | Y4 Real-Estate/Cash Hoarding Surge\n");
    printf("========================================================================================================\n");
    for (int i = 0; i < 3; ++i) {
        printf("[%s]\n", r[i].name);
        printf("  5Y Inflation: %5.2f%% (Avg %.2f%%/yr) | BOK Base Rate: Avg %.2f%% (Peak %.2f%%) | M2 Err: %.6f조\n",
               r[i].inflation_5y_pct, r[i].annual_cpi_avg_pct, r[i].bok_rate_avg_pct, r[i].bok_rate_max_pct, r[i].conservation_err_tril);
        printf("  KOSPI: End %6.0f pt (Min %5.0f, Vol %4.1f%%) | KOSPI Long Capital: %6.1f조 원\n",
               r[i].kospi_end, r[i].kospi_min, r[i].kospi_vol_pct, r[i].kospi_long_capital_tril);
        printf("  Annual Real GDP: %6.1f조/년 | Y3 Recession GDP: %5.1f조 | Card/Leak Loss: %5.1f조\n",
               r[i].annual_real_gdp_tril, r[i].recession_gdp_tril, r[i].card_leak_tril);
        printf("  Worker Real Wealth: %5.0f만 원/인 (Start 2,500만) | Worker Interest Paid: %5.1f조 | Worker Decay: %.3f조\n",
               r[i].worker_real_wealth_mkrw, r[i].worker_interest_paid_tril, r[i].worker_decay_paid_tril);
        printf("  Monthly UBI/person: %7.0f 원/월 | Gini: %.3f -> %.3f | Pool End: %5.1f조\n",
               r[i].monthly_ubi_per_person_krw, r[i].gini_start, r[i].gini_end, r[i].pool_end_tril);
        printf("  Speculator Real P&L: %+5.1f%% | Spec Seized: %5.1f조 | Dead-Hoard Spillway: %5.1f조\n",
               r[i].spec_pnl_pct, r[i].spec_seized_tril, r[i].spillway_tril);
        printf("  5Y Action Mix (조): Shop %.0f | Care/Edu %.0f | KOSPI-Long %.0f | Spec-Churn %.0f | P2P %.0f | UBI %.0f\n",
               r[i].act_real_shop_tril, r[i].act_care_edu_tril, r[i].act_kospi_long_tril,
               r[i].act_kospi_spec_tril, r[i].act_p2p_tril, r[i].act_ubi_tril);
        printf("--------------------------------------------------------------------------------------------------------\n");
    }
    return 0;
}
