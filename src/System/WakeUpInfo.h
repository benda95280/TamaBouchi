#ifndef WAKE_UP_INFO_H
#define WAKE_UP_INFO_H

#include <stdint.h>
#include "esp_sleep.h"
#include "esp_system.h"

struct WakeUpInfo {
    bool wasWakeUpFromDeepSleep = false;
    int sleepDurationMinutes = 0;
    esp_sleep_wakeup_cause_t wakeCause = ESP_SLEEP_WAKEUP_UNDEFINED;
    esp_reset_reason_t resetReason = ESP_RST_UNKNOWN;
};

#endif // WAKE_UP_INFO_H