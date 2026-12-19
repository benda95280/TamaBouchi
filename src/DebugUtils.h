#ifndef DEBUG_UTILS_H
#define DEBUG_UTILS_H

#include <Arduino.h>
#include <cstdint>
#include <string_view>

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

inline constexpr uint32_t CRITICAL_DEBUG_FLAGS =
    (1UL << static_cast<uint8_t>(DebugFeature::MASTER)) |
    (1UL << static_cast<uint8_t>(DebugFeature::SYSTEM)) |
    (1UL << static_cast<uint8_t>(DebugFeature::WIFI_MANAGER));

extern uint32_t debugFlags;

inline bool isDebugEnabled(DebugFeature feature) {
    if (!(debugFlags & (1UL << static_cast<uint8_t>(DebugFeature::MASTER)))) return false;
    return (debugFlags & (1UL << static_cast<uint8_t>(feature))) != 0;
}

void debugPrint(DebugFeature feature, std::string_view message);
inline void debugPrint(DebugFeature feature, const char* message) {
    debugPrint(feature, message ? std::string_view(message) : std::string_view{});
}
void debugPrintf(DebugFeature feature, const char* format, ...);
void debugPrint_P(DebugFeature feature, const char* pgmMessage);
void debugPrintf_P(DebugFeature feature, const char* pgmFormat, ...);
bool setDebugFlag(std::string_view feature, bool value);
inline bool setDebugFlag(const char* feature, bool value) {
    return feature ? setDebugFlag(std::string_view(feature), value) : false;
}
void printDebugConfig(Print& p);
size_t getDebugFeatureCount();
const char* getDebugFeatureName(size_t index);

// Unconditional logging for system errors (outputs to WebSerial and Hardware Serial)
void logSystemError(const char* severity, DebugFeature feature, const char* message, const char* file, int line);
// Mutex-protected follow-up action message (falls back to Serial before SerialForwarder is initialized)
void logSystemErrorAction(const char* message);

#endif
