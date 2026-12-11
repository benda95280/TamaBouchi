#include "DebugUtils.h"
#include <SerialForwarder.h>
#include <cstring>
#include <algorithm> // For std::min
#include <pgmspace.h>

extern SerialForwarder* forwardedSerial_ptr;

uint32_t debugFlags = 0xFFFFFFFF;

struct FeatureEntry {
    const char* name;
    DebugFeature feature;
};

static const FeatureEntry featureMap[] = {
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

static DebugFeature lookupFeature(const char* name) {
    for (size_t i = 0; i < featureMapSize; ++i) {
        if (strcmp(name, featureMap[i].name) == 0) return featureMap[i].feature;
    }
    return DebugFeature::COUNT;
}

bool isDebugEnabled(const char* feature) {
    DebugFeature f = lookupFeature(feature);
    if (f == DebugFeature::COUNT) return false;
    return isDebugEnabled(f);
}

// Internal helper to guarantee clean \r\n line endings without double-newlines or buffer overruns
static void enforceLineEndingAndSend(char* buffer, int len, size_t maxCapacity) {
    if (len <= 0 || forwardedSerial_ptr == nullptr) return;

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

void debugPrint(DebugFeature feature, const char* message) {
    if (isDebugEnabled(feature) && forwardedSerial_ptr != nullptr) {
        const char* featName = "UNKNOWN";
        for (size_t i = 0; i < featureMapSize; ++i) {
            if (featureMap[i].feature == feature) {
                featName = featureMap[i].name;
                break;
            }
        }
        
        // Assemble FULL string before calling write() to prevent interleaving
        char fullMsg[512];
        int len = snprintf(fullMsg, sizeof(fullMsg) - 3, "[DEBUG:%s] %s", featName, message ? message : "");
        enforceLineEndingAndSend(fullMsg, len, sizeof(fullMsg));
    }
}

void debugPrintf(DebugFeature feature, const char* format, ...) {
    if (isDebugEnabled(feature) && forwardedSerial_ptr != nullptr) {
        const char* featName = "UNKNOWN";
        for (size_t i = 0; i < featureMapSize; ++i) {
            if (featureMap[i].feature == feature) {
                featName = featureMap[i].name;
                break;
            }
        }
        
        char fullMsg[512];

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
    if (isDebugEnabled(feature) && forwardedSerial_ptr != nullptr) {
        const char* featName = "UNKNOWN";
        for (size_t i = 0; i < featureMapSize; ++i) {
            if (featureMap[i].feature == feature) {
                featName = featureMap[i].name;
                break;
            }
        }
        
        // Assemble FULL string before calling write() to prevent interleaving
        char fullMsg[512];
        int prefixLen = snprintf(fullMsg, sizeof(fullMsg) - 3, "[DEBUG:%s] ", featName);
        
        // Copy PROGMEM string to RAM buffer
        int i = 0;
        while (i < (int)sizeof(fullMsg) - prefixLen - 4) {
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
    if (isDebugEnabled(feature) && forwardedSerial_ptr != nullptr) {
        const char* featName = "UNKNOWN";
        for (size_t i = 0; i < featureMapSize; ++i) {
            if (featureMap[i].feature == feature) {
                featName = featureMap[i].name;
                break;
            }
        }
        
        char fullMsg[512];

        // 1. Write the prefix first
        int prefixLen = snprintf(fullMsg, sizeof(fullMsg) - 3, "[DEBUG:%s] ", featName);

        // 2. Copy PROGMEM format string to RAM buffer
        char formatBuf[256];
        int fmtLen = 0;
        while (fmtLen < (int)sizeof(formatBuf) - 1) {
            char c = pgm_read_byte(&pgmFormat[fmtLen]);
            if (c == '\0') break;
            formatBuf[fmtLen++] = c;
        }
        formatBuf[fmtLen] = '\0';

        // 3. Append the variadic arguments directly into the remaining space
        va_list args;
        va_start(args, pgmFormat);
        int len = prefixLen;
        if (prefixLen > 0 && prefixLen < (int)sizeof(fullMsg) - 3) {
            len += vsnprintf(fullMsg + prefixLen, sizeof(fullMsg) - prefixLen - 3, formatBuf, args);
        }
        va_end(args);
        
        enforceLineEndingAndSend(fullMsg, len, sizeof(fullMsg));
    }
}

bool setDebugFlag(const char* feature, bool value) {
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
        if (strcmp(featureMap[i].name, "ALL") == 0) continue;
        bool on = (debugFlags & (1UL << static_cast<uint8_t>(featureMap[i].feature))) != 0;
        p.print(featureMap[i].name);
        p.print(": ");
        p.println(on ? "ON" : "OFF");
    }
}

void logSystemError(const char* severity, DebugFeature feature, const char* message, const char* file, int line) {
    const char* featName = "UNKNOWN";
    for (size_t i = 0; i < featureMapSize; ++i) {
        if (featureMap[i].feature == feature) {
            featName = featureMap[i].name;
            break;
        }
    }
    
    char fullMsg[512];
    int len = snprintf(fullMsg, sizeof(fullMsg) - 3, "[%s][Feature:%s] %s (%s:%d)\r\n  Free Heap: %u bytes, Min: %u bytes", 
        severity, featName, message, file, line, ESP.getFreeHeap(), ESP.getMinFreeHeap());
        
    enforceLineEndingAndSend(fullMsg, len, sizeof(fullMsg));
}