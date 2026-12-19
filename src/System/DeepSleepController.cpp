#include "DeepSleepController.h"
#include "GameStats.h" // <<< ADDED THIS INCLUDE
#include "esp_sleep.h"
#include "esp_timer.h"
#include <sys/time.h> 
#include "GlobalMappings.h" 
#include <U8g2lib.h> 
#include "../System/GameContext.h" // <<< NEW INCLUDE (though not directly used by DeepSleepController methods yet)

extern RTC_DATA_ATTR uint32_t rtc_sleep_entry_epoch_sec;
extern RTC_DATA_ATTR bool wokeFromDeepSleep; 
extern RTC_DATA_ATTR int rtc_forced_sleep_duration_minutes;
extern RTC_DATA_ATTR bool rtc_was_forced_sleep_with_duration;

DeepSleepController::DeepSleepController(U8G2* display, SemaphoreHandle_t displayMutex) : // U8G2 is from GameContext in main
    _display(display), _displayMutex(displayMutex) {}

WakeUpInfo DeepSleepController::processWakeUp(GameStats* gameStats) { // GameStats still direct for now
    WakeUpInfo info{
        .wasWakeUpFromDeepSleep = false,
        .sleepDurationMinutes = 0,
        .wakeCause = esp_sleep_get_wakeup_cause(),
        .resetReason = esp_reset_reason()
    };
    debugPrintf(DebugFeature::DEEP_SLEEP,"  Reset Reason: %d\r\n", info.resetReason);

    // [FIX] If cold power-on or external reset, clear RTC data attributes 
    // to prevent garbage from previous sessions or uninitialized memory.
    if (info.resetReason == ESP_RST_POWERON || info.resetReason == ESP_RST_EXT) {
        debugPrint(DebugFeature::DEEP_SLEEP, "  Detected Cold boot / External Reset. Force-clearing RTC flags to prevent garbage data.");
        ::wokeFromDeepSleep = false;
        ::rtc_sleep_entry_epoch_sec = 0;
        ::rtc_was_forced_sleep_with_duration = false;
        ::rtc_forced_sleep_duration_minutes = 0;
    }

    debugPrint(DebugFeature::DEEP_SLEEP,"DeepSleepController: --- Wake Up Processing START ---");
    debugPrintf(DebugFeature::DEEP_SLEEP,"  RTC values PRE-check: wokeFromDeepSleep=%d, rtc_sleep_entry_epoch_sec=%u, rtc_was_forced_sleep_with_duration=%d, rtc_forced_sleep_duration_minutes=%d\r\n",
                        ::wokeFromDeepSleep, ::rtc_sleep_entry_epoch_sec, ::rtc_was_forced_sleep_with_duration, ::rtc_forced_sleep_duration_minutes);
    
    esp_sleep_wakeup_cause_t wakeup_reason = info.wakeCause;
    debugPrintf(DebugFeature::DEEP_SLEEP,"  Wakeup Cause: %d\r\n", wakeup_reason);

    if (wakeup_reason == ESP_SLEEP_WAKEUP_EXT0) {
        if (::wokeFromDeepSleep) { 
            info.wasWakeUpFromDeepSleep = true;
            debugPrint(DebugFeature::DEEP_SLEEP,"  Determined: Woke from deep sleep (EXT0 + RTC flag was true).");

            timeval tv_now;
            gettimeofday(&tv_now, nullptr);
            uint32_t current_epoch_sec = tv_now.tv_sec;
            int actualSleepSeconds = 0;

            if (::rtc_sleep_entry_epoch_sec > 0 && current_epoch_sec > ::rtc_sleep_entry_epoch_sec) {
                actualSleepSeconds = current_epoch_sec - ::rtc_sleep_entry_epoch_sec;
                debugPrintf(DebugFeature::DEEP_SLEEP,"  Epoch times: Entry=%u, Current=%u. Calculated actual sleep: %d seconds.\r\n", ::rtc_sleep_entry_epoch_sec, current_epoch_sec, actualSleepSeconds);
            } else {
                debugPrintf(DebugFeature::DEEP_SLEEP,"  Sleep entry epoch time invalid or not sensible. RTC rtc_sleep_entry_epoch_sec: %u, current_epoch_sec: %u. Defaulting actual sleep to 0 sec.\r\n", ::rtc_sleep_entry_epoch_sec, current_epoch_sec);
                actualSleepSeconds = 0;
            }
            
            // Hard limit to prevent corrupted RTC data from creating massive sleep durations
            if (actualSleepSeconds > (int)MAX_SLEEP_DURATION_SECONDS || actualSleepSeconds < 0) {
                debugPrintf(DebugFeature::DEEP_SLEEP,"  Sleep duration out of bounds (%d sec). Capping to SSOT limit (%u sec).\r\n", actualSleepSeconds, MAX_SLEEP_DURATION_SECONDS);
                actualSleepSeconds = MAX_SLEEP_DURATION_SECONDS;
            }

            int actualSleepMinutes = actualSleepSeconds / 60;

            int effectiveSleepMinutes = actualSleepMinutes;
            if (::rtc_was_forced_sleep_with_duration) {
                debugPrintf(DebugFeature::DEEP_SLEEP,"  Forced sleep duration override. Virtual: %d min, Actual: %d min.\r\n", ::rtc_forced_sleep_duration_minutes, actualSleepMinutes);
                effectiveSleepMinutes = std::max(actualSleepMinutes, ::rtc_forced_sleep_duration_minutes);
            }
            info.sleepDurationMinutes = effectiveSleepMinutes;
            debugPrintf(DebugFeature::DEEP_SLEEP,"  Effective sleep minutes for stats: %d\r\n", effectiveSleepMinutes);

            if (gameStats) {
                debugPrint(DebugFeature::DEEP_SLEEP,"  Calling gameStats->deepSleepWakeUp()...");
                gameStats->deepSleepWakeUp(effectiveSleepMinutes);
            } else {
                debugPrint(DebugFeature::DEEP_SLEEP,"  Warning: gameStats NULL during deep sleep wake up handling.");
            }
        } else {
            debugPrint(DebugFeature::DEEP_SLEEP,"  Determined: Woke via EXT0, but RTC wokeFromDeepSleep flag was false. Treating as normal boot/reset during sleep attempt.");
        }
    } else {
        debugPrintf(DebugFeature::DEEP_SLEEP,"  Determined: Boot reason %d (Not an EXT0 deep sleep reset)\r\n", wakeup_reason);
    }

    ::wokeFromDeepSleep = false;
    ::rtc_sleep_entry_epoch_sec = 0;
    ::rtc_was_forced_sleep_with_duration = false;
    ::rtc_forced_sleep_duration_minutes = 0;
    debugPrint(DebugFeature::DEEP_SLEEP,"  RTC sleep flags reset for next cycle.");
    debugPrint(DebugFeature::DEEP_SLEEP,"DeepSleepController: --- Wake Up Processing END ---");
    
    return info;
}

void DeepSleepController::goToSleep(bool forcedByCommand, int virtualDurationMin) {
    debugPrintf(DebugFeature::DEEP_SLEEP, "DeepSleepController: goToSleep called. Forced: %s, Virtual Duration: %d min\r\n",
                        forcedByCommand ? "Yes" : "No", virtualDurationMin);

    // Completely drain hardware UART transmission before deep sleep shuts down PLL
    Serial.flush();
    delay(20);

    if (_display) {
        bool tookMutex = !_displayMutex || (xSemaphoreTake(_displayMutex, pdMS_TO_TICKS(200)) == pdTRUE);
        if (tookMutex) {
            _display->setPowerSave(1);
            if (_displayMutex) xSemaphoreGive(_displayMutex);
            debugPrint(DebugFeature::DEEP_SLEEP, "  Display power save ON.");
        }
    }
    delay(50); 

    timeval tv_now_sleep;
    gettimeofday(&tv_now_sleep, nullptr);
    ::rtc_sleep_entry_epoch_sec = tv_now_sleep.tv_sec;
    debugPrintf(DebugFeature::DEEP_SLEEP, "  Setting RTC sleep entry epoch: %u\r\n", ::rtc_sleep_entry_epoch_sec);

    if (forcedByCommand && virtualDurationMin > 0) {
        ::rtc_forced_sleep_duration_minutes = virtualDurationMin;
        ::rtc_was_forced_sleep_with_duration = true;
        debugPrintf(DebugFeature::DEEP_SLEEP, "  Forced sleep with duration: %d minutes.\r\n", virtualDurationMin);
    } else {
        ::rtc_forced_sleep_duration_minutes = 0;
        ::rtc_was_forced_sleep_with_duration = false;
    }
    
    ::wokeFromDeepSleep = true; 

    esp_sleep_enable_ext0_wakeup(WAKEUP_BUTTON_PIN, 0); 
    debugPrint(DebugFeature::DEEP_SLEEP, "  Configured wake-up on GPIO 0 (LOW). Going to sleep NOW.");
    
    // Final UART drain
    Serial.flush();
    esp_deep_sleep_start();
}