#ifndef DEBUG_UTILS_H
#define DEBUG_UTILS_H

#include <Arduino.h>
#include <cstdint>

enum class DebugFeature : uint8_t {
    MASTER = 0,
    ANIMATOR,
    GAME_STATS,
    DIALOG_BOX,
    PATH_GENERATOR,
    CHARACTER_MANAGER,
    SCENES,
    WIFI_MANAGER,
    SLEEP_CONTROLLER,
    HARDWARE_INPUT,
    SYSTEM,
    EFFECTS_MANAGER,
    WEATHER,
    PARTICLE_SYSTEM,
    TASK,
    DEEP_SLEEP,
    U8G2_WEBSTREAM,
    EDGE,
    COUNT
};

extern uint32_t debugFlags;

inline bool isDebugEnabled(DebugFeature feature) {
    if (!(debugFlags & (1UL << static_cast<uint8_t>(DebugFeature::MASTER)))) return false;
    return (debugFlags & (1UL << static_cast<uint8_t>(feature))) != 0;
}

bool isDebugEnabled(const char* feature);
void debugPrint(DebugFeature feature, const char* message);
void debugPrintf(DebugFeature feature, const char* format, ...);
void debugPrint_P(DebugFeature feature, const char* pgmMessage);
void debugPrintf_P(DebugFeature feature, const char* pgmFormat, ...);
bool setDebugFlag(const char* feature, bool value);
void printDebugConfig(Print& p);

// Unconditional logging for system errors (outputs to WebSerial and Hardware Serial)
void logSystemError(const char* severity, DebugFeature feature, const char* message, const char* file, int line);

#endif
