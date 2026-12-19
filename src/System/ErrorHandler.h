#ifndef ERROR_HANDLER_H
#define ERROR_HANDLER_H

#include <Arduino.h>
#include <esp_heap_caps.h>
#include "../DebugUtils.h"

/**
 * Error severity levels for consistent error handling throughout the codebase.
 * 
 * RECOVERABLE:    Operation failed, but system can continue normally
 * DEGRADED:       Operation failed, skip this feature but continue
 * REQUIRES_REBOOT: System is in bad state, try rebooting to recover
 * FATAL:          Cannot continue, must halt (use sparingly!)
 */
enum class ErrorSeverity {
    RECOVERABLE,
    DEGRADED,
    REQUIRES_REBOOT,
    FATAL
};

/**
 * Handle an error with appropriate action based on severity.
 * 
 * Usage:
 *   HANDLE_ERROR(DebugFeature::GAME_STATS, "Failed to load stats", ErrorSeverity::DEGRADED);
 *   HANDLE_ERROR(DebugFeature::SYSTEM, "Preferences allocation failed", ErrorSeverity::REQUIRES_REBOOT);
 * 
 * Actions:
 *   RECOVERABLE:    Log warning, continue execution
 *   DEGRADED:       Log error, continue (feature unavailable)
 *   REQUIRES_REBOOT: Log critical error, delay 1s, restart ESP
 *   FATAL:          Log fatal error, halt in infinite loop
 */
#define HANDLE_ERROR(feature, message, severity) \
    handleError(feature, message, severity, __FILE__, __LINE__)

/**
 * Assert that a pointer is not null, handle error if it is.
 * 
 * Usage:
 *   CHECK_PTR(gameStats_ptr, "GameStats not initialized", ErrorSeverity::FATAL);
 */
#define CHECK_PTR(ptr, message, severity) \
    do { \
        if (!(ptr)) { \
            handleError(DebugFeature::SYSTEM, message " (" #ptr " is null)", severity, __FILE__, __LINE__); \
        } \
    } while(0)

/**
 * Assert that a condition is true, handle error if false.
 * 
 * Usage:
 *   CHECK_RESULT(result == ESP_OK, "Event loop creation failed", ErrorSeverity::REQUIRES_REBOOT);
 */
#define CHECK_RESULT(condition, message, severity) \
    do { \
        if (!(condition)) { \
            handleError(DebugFeature::SYSTEM, message " (" #condition " failed)", severity, __FILE__, __LINE__); \
        } \
    } while(0)

/**
 * Internal implementation function - use HANDLE_ERROR macro instead.
 */
inline void handleError(DebugFeature feature, const char* message, 
                        ErrorSeverity severity, const char* file, int line) {
    
    // Format: [SEVERITY] component: message (file:line)
    const char* severityStr = "";
    switch(severity) {
        case ErrorSeverity::RECOVERABLE:    severityStr = "WARNING"; break;
        case ErrorSeverity::DEGRADED:       severityStr = "ERROR"; break;
        case ErrorSeverity::REQUIRES_REBOOT: severityStr = "CRITICAL"; break;
        case ErrorSeverity::FATAL:          severityStr = "FATAL"; break;
    }
    
    // Log to BOTH Hardware Serial and WebSerial unconditionally
    logSystemError(severityStr, feature, message, file, line);
    
    // Take action based on severity
    switch(severity) {
        case ErrorSeverity::RECOVERABLE:
            // Just log, continue
            break;
            
        case ErrorSeverity::DEGRADED:
            // Log and continue, feature unavailable
            if (Serial) Serial.println("  Action: Continuing with degraded functionality");
            break;
            
        case ErrorSeverity::REQUIRES_REBOOT:
            if (Serial) Serial.println("  Action: Attempting recovery via restart...");
            delay(1000);  // Allow time to see message
            Serial.flush();
            ESP.restart();
            // Should not reach here
            while(1) { delay(1000); }
            break;
            
        case ErrorSeverity::FATAL:
            if (Serial) Serial.println("  Action: System halted");
            // Halt - requires manual reset (do not call delay() with interrupts disabled)
            noInterrupts();
            while(1) { __asm__ __volatile__("nop"); }
            break;
    }
}

#endif // ERROR_HANDLER_H
