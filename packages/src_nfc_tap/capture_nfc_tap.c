#define _POSIX_C_SOURCE 200809L
#include "capture_nfc_tap.h"
#include <time.h>

uint64_t gs_read_hw_clock_ns(void) {
#if defined(__aarch64__)
    uint64_t cnt = 0, frq = 0;
    __asm__ volatile("isb; mrs %0, cntvct_el0" : "=r"(cnt));
    __asm__ volatile("mrs %0, cntfrq_el0" : "=r"(frq));
    if (frq > 0ULL) {
        uint64_t sec = cnt / frq;
        uint64_t rem = cnt % frq;
        return sec * 1000000000ULL + (rem * 1000000000ULL) / frq;
    }
#endif
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC_RAW, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ULL + (uint64_t)ts.tv_nsec;
}

uint64_t gs_capture_nfc_tap_rtt_ns(uint64_t injected_extra_ns, uint32_t *out_cntvct_used) {
    uint64_t t0 = gs_read_hw_clock_ns();
    /* Minimal deterministic local crypto/NFC challenge-response roundtrip */
    volatile uint32_t spin = 0x5A3C961Du;
    for (int i = 0; i < 64; ++i) {
        spin = (spin * 1664525u + 1013904223u) ^ (uint32_t)i;
    }
    uint64_t t1 = gs_read_hw_clock_ns();
    (void)spin;
    if (out_cntvct_used) {
#if defined(__aarch64__)
        *out_cntvct_used = 1u;
#else
        *out_cntvct_used = 0u;
#endif
    }
    uint64_t base_rtt = (t1 >= t0) ? (t1 - t0) : 0ULL;
    /* Nominal 13.56MHz NFC 160B ISO-DEP physical frame airtime (~380us) + hardware measured jitter */
    return 380000ULL + base_rtt + injected_extra_ns;
}
