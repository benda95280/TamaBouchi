#ifndef DEEP_SLEEP_CONTROLLER_H
#define DEEP_SLEEP_CONTROLLER_H

#include <Arduino.h>
#include <freertos/semphr.h>
#include "../DebugUtils.h"
#include "WakeUpInfo.h" // <<< INCLUDE NEW HEADER

// Forward declarations
class GameStats; 
struct GameContext; 
class U8G2;

// The WakeUpInfo struct is now defined in WakeUpInfo.h

class DeepSleepController {
public:
    static const uint32_t MAX_SLEEP_DURATION_SECONDS = 96 * 3600; // 96 Hours (Single Source of Truth)

    DeepSleepController(U8G2* display, SemaphoreHandle_t displayMutex); // U8G2 from context in Main.ino

    [[nodiscard]] WakeUpInfo processWakeUp(GameStats* gameStats); // GameStats passed directly for now
    void goToSleep(bool forcedByCommand, int virtualDurationMin = 0);

private:
    U8G2* _display; 
    SemaphoreHandle_t _displayMutex;
};

#endif // DEEP_SLEEP_CONTROLLER_H