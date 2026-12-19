#include "DebugUtils.h"
#include "GlobalMappings.h"
#include <SerialForwarder.h>
#include <cstring>
#include <algorithm> // For std::min
#include <pgmspace.h>

extern SerialForwarder* forwardedSerial_ptr;

#ifdef DEBUG_ENABLED
uint32_t debugFlags = 0xFFFFFFFF;
#else
uint32_t debugFlags = CRITICAL_DEBUG_FLAGS;
#endif

#define DEBUG_FEATURE_LIST(X) \
    X(MASTER) \
    X(ANIMATOR) \
    X(GAME_STATS) \
    X(DIALOG_BOX) \
    X(PATH_GENERATOR) \
    X(CHARACTER_MANAGER) \
    X(SCENES) \
    X(WIFI_MANAGER) \
    X(SLEEP_CONTROLLER) \
    X(HARDWARE_INPUT) \
    X(SYSTEM) \
    X(EFFECTS_MANAGER) \
    X(WEATHER) \
    X(PARTICLE_SYSTEM) \
    X(TASK) \
    X(DEEP_SLEEP) \
    X(U8G2_WEBSTREAM) \
    X(EDGE)

struct FeatureEntry {
    std::string_view name;
    DebugFeature feature;
};

static constexpr const char* featureNameTable[static_cast<size_t>(DebugFeature::COUNT)] = {
#define X_NAME(name) #name,
    DEBUG_FEATURE_LIST(X_NAME)
#undef X_NAME
};

static constexpr FeatureEntry featureAliases[] = {
    {"ALL",      DebugFeature::MASTER},
    {"STREAMER", DebugFeature::U8G2_WEBSTREAM},
};

static DebugFeature lookupFeature(std::string_view name) {
    for (size_t i = 0; i < static_cast<size_t>(DebugFeature::COUNT); ++i) {
        if (GameMath::iequals(name, featureNameTable[i])) {
            return static_cast<DebugFeature>(i);
        }
    }
    for (const auto& alias : featureAliases) {
        if (GameMath::iequals(name, alias.name)) {
            return alias.feature;
        }
    }
    return DebugFeature::COUNT;
}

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

static void vdebugPrintf(DebugFeature feature, const char* format, va_list args) {
    if (!format || !isDebugEnabled(feature) || forwardedSerial_ptr == nullptr) return;
    const char* featName = getFeatureName(feature);

    char fullMsg[256];
    int prefixLen = snprintf(fullMsg, sizeof(fullMsg) - 3, "[DEBUG:%s] ", featName);
    if (prefixLen < 0) prefixLen = 0;

    int len = prefixLen;
    if (prefixLen < static_cast<int>(sizeof(fullMsg) - 3)) {
        int written = vsnprintf(fullMsg + prefixLen, sizeof(fullMsg) - prefixLen - 3, format, args);
        if (written > 0) len += written;
    }
    enforceLineEndingAndSend(fullMsg, len, sizeof(fullMsg));
}

void debugPrintf(DebugFeature feature, const char* format, ...) {
    if (!format || !isDebugEnabled(feature) || forwardedSerial_ptr == nullptr) return;
    va_list args;
    va_start(args, format);
    vdebugPrintf(feature, format, args);
    va_end(args);
}

void debugPrint_P(DebugFeature feature, const char* pgmMessage) {
    // ESP32 flash/PSTR is memory-mapped; no byte-by-byte pgm_read_byte copy needed.
    if (pgmMessage) debugPrint(feature, std::string_view(pgmMessage));
}

void debugPrintf_P(DebugFeature feature, const char* pgmFormat, ...) {
    if (!pgmFormat || !isDebugEnabled(feature) || forwardedSerial_ptr == nullptr) return;
    va_list args;
    va_start(args, pgmFormat);
    vdebugPrintf(feature, pgmFormat, args);
    va_end(args);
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
    for (size_t i = 0; i < static_cast<size_t>(DebugFeature::COUNT); ++i) {
        bool on = (debugFlags & (1UL << i)) != 0;
        p.print(featureNameTable[i]);
        p.print(": ");
        p.println(on ? "ON" : "OFF");
    }
}

size_t getDebugFeatureCount() {
    return static_cast<size_t>(DebugFeature::COUNT);
}

const char* getDebugFeatureName(size_t index) {
    return (index < static_cast<size_t>(DebugFeature::COUNT)) ? featureNameTable[index] : nullptr;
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

void logSystemErrorAction(const char* message) {
    if (!message) return;
    if (forwardedSerial_ptr) {
        forwardedSerial_ptr->println(message);
    } else if (Serial) {
        Serial.println(message);
    }
}