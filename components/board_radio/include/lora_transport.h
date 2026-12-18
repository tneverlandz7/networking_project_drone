#pragma once

#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    uint32_t frequency_hz;
    uint32_t bandwidth_hz;
    uint16_t preamble_symbols;
    uint8_t spreading_factor;
    uint8_t coding_rate_denominator;  // 5 for 4/5 through 8 for 4/8
    uint8_t sync_word;
    int8_t tx_power_dbm;
} lora_config_t;

// All calls belong to one task. Initialization starts continuous receive with
// an explicit header, normal IQ and payload CRC.
esp_err_t lora_transport_init(const lora_config_t *config);

// On success, frame and length contain a complete CRC-checked radio frame.
// rssi_dbm may be NULL. A zero timeout polls once. Timeout leaves RX active;
// CRC/header errors and oversized frames are consumed and discarded.
esp_err_t lora_transport_receive(uint8_t *frame, size_t capacity, size_t *length,
                                 int16_t *rssi_dbm, uint32_t timeout_ms);

// For the station's challenge response path. Caller reserves airtime before
// invoking this function, including on TX failure. RX is rearmed after a TX attempt.
esp_err_t lora_transport_send(const uint8_t *frame, size_t length, uint32_t timeout_ms);

// Time on air for a frame, in microseconds, under the active PHY configuration.
// Returns zero if the transport is not usable or the length is out of range.
uint32_t lora_transport_airtime_us(size_t length);

#ifdef __cplusplus
}
#endif
