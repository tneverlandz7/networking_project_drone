#ifndef TIME_SYNC_H
#define TIME_SYNC_H

#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

// Ask the SNTP time server for the time and wait until this board's clock has
// been set. Call it after wifi_connect_psk(). The lab time server is
// "192.168.1.2". Returns ESP_OK, or ESP_ERR_TIMEOUT if no reply arrived within
// timeout_ms. The clock is then corrected again periodically in the background.
esp_err_t time_sync_start(const char *server, int timeout_ms);

// The synchronised time: microseconds since 1 January 1970 (UTC).
// Meaningful only after time_sync_start() has returned ESP_OK.
int64_t time_now_us(void);

#ifdef __cplusplus
}
#endif

#endif // TIME_SYNC_H
