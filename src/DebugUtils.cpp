#include "DebugUtils.h"
#include "GlobalMappings.h"
#include <SerialForwarder.h>
#include <cctype>
#include <cstring>
#include <algorithm> // For std::min
#include <pgmspace.h>

extern SerialForwarder* forwardedSerial_ptr;

#ifdef DEBUG_ENABLED
uint32_t debugFlags = 0xFFFFFFFF;
#else
uint32_t debugFlags = CRITICAL_DEBUG_FLAGS;
#endif

struct FeatureEntry {
    std::string_view name;
    DebugFeature feature;
};

static constexpr FeatureEntry featureMap[] = {
    {"MASTER",            DebugFeature::MASTER},
    {"ALL",               DebugFeature::MASTER},
    {"ANIMATOR",          DebugFeature::ANIMATOR},
    {"GAME_STATS",        DebugFeature::GAME_STATS},
    {"DIALOG_BOX",        DebugFeature::DIALOG_BOX},
    {"PATH_GENERATOR",    DebugFeature::PATH_GENERATOR},
    {"CHARACTER_MANAGER", DebugFeature::CHARACTER_MANAGER},
    {"SCENES",            DebugFeature::SCENES},
    {"WIFI_MANAGER",      DebugFeature::WIFI_MANAGER},
    {"SLEEP_CONTROLLER",  DebugFeature::SLEEP_CONTROLLER},
    {"HARDWARE_INPUT",    DebugFeature::HARDWARE_INPUT},
    {"SYSTEM",            DebugFeature::SYSTEM},
    {"EFFECTS_MANAGER",   DebugFeature::EFFECTS_MANAGER},
    {"WEATHER",           DebugFeature::WEATHER},
    {"PARTICLE_SYSTEM",   DebugFeature::PARTICLE_SYSTEM},
    {"TASK",              DebugFeature::TASK},
    {"DEEP_SLEEP",        DebugFeature::DEEP_SLEEP},
    {"U8G2_WEBSTREAM",    DebugFeature::U8G2_WEBSTREAM},
    {"STREAMER",          DebugFeature::U8G2_WEBSTREAM},
    {"EDGE",              DebugFeature::EDGE},
};

static constexpr size_t featureMapSize = sizeof(featureMap) / sizeof(featureMap[0]);

static DebugFeature lookupFeature(std::string_view name) {
    for (size_t i = 0; i < featureMapSize; ++i) {
        if (GameMath::iequals(name, featureMap[i].name)) return featureMap[i].feature;
    }
    return DebugFeature::COUNT;
}

static constexpr const char* featureNameTable[static_cast<size_t>(DebugFeature::COUNT)] = {
    "MASTER",            // MASTER = 0
    "ANIMATOR",          // ANIMATOR = 1
    "GAME_STATS",        // GAME_STATS = 2
    "DIALOG_BOX",        // DIALOG_BOX = 3
    "PATH_GENERATOR",    // PATH_GENERATOR = 4
    "CHARACTER_MANAGER", // CHARACTER_MANAGER = 5
    "SCENES",            // SCENES = 6
    "WIFI_MANAGER",      // WIFI_MANAGER = 7
    "SLEEP_CONTROLLER",  // SLEEP_CONTROLLER = 8
    "HARDWARE_INPUT",    // HARDWARE_INPUT = 9
    "SYSTEM",            // SYSTEM = 10
    "EFFECTS_MANAGER",   // EFFECTS_MANAGER = 11
    "WEATHER",           // WEATHER = 12
    "PARTICLE_SYSTEM",   // PARTICLE_SYSTEM = 13
    "TASK",              // TASK = 14
    "DEEP_SLEEP",        // DEEP_SLEEP = 15
    "U8G2_WEBSTREAM",    // U8G2_WEBSTREAM = 16
    "EDGE",              // EDGE = 17
};

static const char* getFeatureName(DebugFeature feature) {
    size_t idx = static_cast<size_t>(feature);
    return (idx < static_cast<size_t>(DebugFeature::COUNT)) ? featureNameTable[idx] : "UNKNOWN";
}

// Internal helper to guarantee clean \r\n line endings without double-newlines or buffer overruns
static void enforceLineEndingAndSend(char* buffer, int len, size_t maxCapacity) {
    if (len <= 0 || maxCapacity < 4 || forwardedSerial_ptr == nullptr) return;

    // Clamp to actual written length when snprintf/vsnprintf truncated, leaving space for "\r\n\0"
    if (len >= static_cast<int>(maxCapacity) - 2) {
        buffer[maxCapacity - 3] = '\0';
        len = static_cast<int>(strnlen(buffer, maxCapacity - 3));
    }

    // Check if buffer already ends in \r\n, \n, or nothing
    if (len >= 2 && buffer[len - 2] == '\r' && buffer[len - 1] == '\n') {
        // Already perfectly terminated
    } else if (len >= 1 && buffer[len - 1] == '\n') {
        // Ends in \n only, replace with \r\n safely if space permits
        if (len + 1 < (int)maxCapacity) {
            buffer[len - 1] = '\r';
            buffer[len] = '\n';
            len++;
            buffer[len] = '\0';
        }
    } else {
        // Missing newline completely, append \r\n safely
        if (len + 2 < (int)maxCapacity) {
            buffer[len++] = '\r';
            buffer[len++] = '\n';
            buffer[len] = '\0';
        }
    }
    forwardedSerial_ptr->write((const uint8_t*)buffer, len);
}

void debugPrint(DebugFeature feature, std::string_view message) {
    if (isDebugEnabled(feature) && forwardedSerial_ptr != nullptr) {
        const char* featName = getFeatureName(feature);
        
        // Assemble FULL string before calling write() to prevent interleaving
        char fullMsg[256];
        int len = snprintf(fullMsg, sizeof(fullMsg) - 3, "[DEBUG:%s] %.*s",
                           featName, static_cast<int>(message.size()), message.data() ? message.data() : "");
        enforceLineEndingAndSend(fullMsg, len, sizeof(fullMsg));
    }
}

void debugPrintf(DebugFeature feature, const char* format, ...) {
    if (isDebugEnabled(feature) && forwardedSerial_ptr != nullptr) {
        const char* featName = getFeatureName(feature);
        
        char fullMsg[256];

        // 1. Write the prefix first (reserving space for \r\n)
        int prefixLen = snprintf(fullMsg, sizeof(fullMsg) - 3, "[DEBUG:%s] ", featName);

        // 2. Append the variadic arguments directly into the remaining space
        va_list args;
        va_start(args, format);
        int len = prefixLen;
        if (prefixLen > 0 && prefixLen < (int)sizeof(fullMsg) - 3) {
            len += vsnprintf(fullMsg + prefixLen, sizeof(fullMsg) - prefixLen - 3, format, args);
        }
        va_end(args);
        
        enforceLineEndingAndSend(fullMsg, len, sizeof(fullMsg));
    }
}

void debugPrint_P(DebugFeature feature, const char* pgmMessage) {
    if (pgmMessage && isDebugEnabled(feature) && forwardedSerial_ptr != nullptr) {
        const char* featName = getFeatureName(feature);
        
        // Assemble FULL string before calling write() to prevent interleaving
        char fullMsg[256];
        int prefixLen = snprintf(fullMsg, sizeof(fullMsg) - 3, "[DEBUG:%s] ", featName);
        if (prefixLen < 0) prefixLen = 0;
        if (prefixLen > static_cast<int>(sizeof(fullMsg) - 4)) prefixLen = static_cast<int>(sizeof(fullMsg) - 4);
        
        // Copy PROGMEM string to RAM buffer
        int i = 0;
        while (i < static_cast<int>(sizeof(fullMsg)) - prefixLen - 4) {
            char c = pgm_read_byte(&pgmMessage[i]);
            if (c == '\0') break;
            fullMsg[prefixLen + i] = c;
            i++;
        }
        int len = prefixLen + i;
        fullMsg[len] = '\0';
        
        enforceLineEndingAndSend(fullMsg, len, sizeof(fullMsg));
    }
}

void debugPrintf_P(DebugFeature feature, const char* pgmFormat, ...) {
    if (pgmFormat && isDebugEnabled(feature) && forwardedSerial_ptr != nullptr) {
        const char* featName = getFeatureName(feature);
        
        char fullMsg[256];

        // 1. Write the prefix first
        int prefixLen = snprintf(fullMsg, sizeof(fullMsg) - 3, "[DEBUG:%s] ", featName);
        if (prefixLen < 0) prefixLen = 0;

        // 2. Append variadic arguments directly (ESP32 flash / PSTR is memory-mapped, no RAM copy needed)
        va_list args;
        va_start(args, pgmFormat);
        int len = prefixLen;
        if (prefixLen < static_cast<int>(sizeof(fullMsg) - 3)) {
            int written = vsnprintf(fullMsg + prefixLen, sizeof(fullMsg) - prefixLen - 3, pgmFormat, args);
            if (written > 0) len += written;
        }
        va_end(args);
        
        enforceLineEndingAndSend(fullMsg, len, sizeof(fullMsg));
    }
}

bool setDebugFlag(std::string_view feature, bool value) {
    DebugFeature f = lookupFeature(feature);
    if (f == DebugFeature::COUNT) return false;
    if (value) {
        debugFlags |= (1UL << static_cast<uint8_t>(f));
    } else {
        debugFlags &= ~(1UL << static_cast<uint8_t>(f));
    }
    return true;
}

void printDebugConfig(Print& p) {
    p.println("Debug Configuration:");
    for (size_t i = 0; i < featureMapSize; ++i) {
        if (featureMap[i].name == "ALL") continue;
        bool on = (debugFlags & (1UL << static_cast<uint8_t>(featureMap[i].feature))) != 0;
        p.print(featureMap[i].name.data());
        p.print(": ");
        p.println(on ? "ON" : "OFF");
    }
}

void logSystemError(const char* severity, DebugFeature feature, const char* message, const char* file, int line) {
    const char* featName = getFeatureName(feature);
    
    char fullMsg[256];
    int len = snprintf(fullMsg, sizeof(fullMsg) - 3, "[%s][Feature:%s] %s (%s:%d)\r\n  Free Heap: %lu bytes, Min: %lu bytes", 
        severity ? severity : "ERROR",
        featName,
        message ? message : "(null)",
        file ? file : "unknown",
        line,
        static_cast<unsigned long>(ESP.getFreeHeap()), static_cast<unsigned long>(ESP.getMinFreeHeap()));
        
    enforceLineEndingAndSend(fullMsg, len, sizeof(fullMsg));
}