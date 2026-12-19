#include "ErrorHandler.h"

void handleError(DebugFeature feature, const char* message,
                 ErrorSeverity severity, const char* file, int line) {
    const char* severityStr = "";
    switch (severity) {
        case ErrorSeverity::RECOVERABLE:     severityStr = "WARNING";  break;
        case ErrorSeverity::DEGRADED:        severityStr = "ERROR";    break;
        case ErrorSeverity::REQUIRES_REBOOT: severityStr = "CRITICAL"; break;
        case ErrorSeverity::FATAL:           severityStr = "FATAL";    break;
    }

    // Log to BOTH Hardware Serial and WebSerial unconditionally
    logSystemError(severityStr, feature, message, file, line);

    switch (severity) {
        case ErrorSeverity::RECOVERABLE:
            break;

        case ErrorSeverity::DEGRADED:
            logSystemErrorAction("  Action: Continuing with degraded functionality");
            break;

        case ErrorSeverity::REQUIRES_REBOOT:
            logSystemErrorAction("  Action: Attempting recovery via restart...");
            delay(1000);  // Allow time to see message
            Serial.flush();
            ESP.restart();
            while (true) { delay(1000); }
            break;

        case ErrorSeverity::FATAL:
            logSystemErrorAction("  Action: System halted");
            // Halt - requires manual reset (do not call delay() with interrupts disabled)
            noInterrupts();
            while (true) { __asm__ __volatile__("nop"); }
            break;
    }
}
