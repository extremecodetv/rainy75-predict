#pragma once

#include <stdbool.h>
#include <stdint.h>

enum rp_output { RP_NONE, RP_USB, RP_BLE, RP_RF };

struct rp_delivery {
    enum rp_output output;
    uint32_t token;
};

/* Consume a fresh suggestion under the session lock, or return 0 for normal Tab.
 * The caller supplies 17 bytes. The session returns at most 16 suffix letters. */
unsigned rp_accept(char *out, struct rp_delivery *delivery);
bool rp_keyboard_idle(void);
bool rp_delivery_valid(uint32_t token);

/* Drivers copy the physical HID usages before returning. A rejected or
 * interrupted transfer must never fall back to another output. */
bool rp_ble_ready(void);
bool rp_ble_start(const uint8_t *keys, unsigned n, uint32_t token);
#ifdef CONFIG_RAINY75_RF_24G
bool rp_rf_ready(void);
bool rp_rf_start(const uint8_t *keys, unsigned n, uint32_t token);
#endif
