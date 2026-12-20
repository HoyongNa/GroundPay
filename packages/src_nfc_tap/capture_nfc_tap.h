#ifndef GS_NFC_TAP_H
#define GS_NFC_TAP_H
#include <stdint.h>

uint64_t gs_read_hw_clock_ns(void);
uint64_t gs_capture_nfc_tap_rtt_ns(uint64_t injected_extra_ns, uint32_t *out_cntvct_used);

#endif
