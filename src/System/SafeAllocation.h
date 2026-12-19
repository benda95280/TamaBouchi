#ifndef SAFE_ALLOCATION_H
#define SAFE_ALLOCATION_H

#include <Arduino.h>
#include <new>
#include <esp_heap_caps.h>
#include "System/ErrorHandler.h"

/**
 * Safely allocate an object with immediate validation.
 * 
 * This macro:
 * 1. Allocates memory using new (std::nothrow) to prevent exceptions
 * 2. Checks if allocation succeeded
 * 3. If failed: logs error with diagnostics and restarts ESP
 * 4. If success: pointer is valid and safe to use immediately
 * 
 * Usage for default constructor:
 *   SAFE_ALLOC(Preferences, preferences_ptr);
 * 
 * Usage with constructor arguments:
 *   SAFE_ALLOC_ARGS(AsyncWebServer, server_ptr, 80);
 *   SAFE_ALLOC_ARGS(GPIOButton, button_ptr, GPIO_NUM_0, LOW);
 * 
 * On failure:
 *   - Logs error with type name and line number
 *   - Logs current heap status
 *   - Restarts ESP (attempting recovery)
 */

// For types with default constructor
#define SAFE_ALLOC(type, ptr_var) \
    do { \
        ptr_var = new (std::nothrow) type(); \
        if (!ptr_var) { \
            handleError(DebugFeature::SYSTEM, "Failed to allocate " #type, \
                       ErrorSeverity::REQUIRES_REBOOT, __FILE__, __LINE__); \
        } \
    } while(0)

// For types with constructor arguments
#define SAFE_ALLOC_ARGS(type, ptr_var, ...) \
    do { \
        ptr_var = new (std::nothrow) type(__VA_ARGS__); \
        if (!ptr_var) { \
            handleError(DebugFeature::SYSTEM, "Failed to allocate " #type, \
                       ErrorSeverity::REQUIRES_REBOOT, __FILE__, __LINE__); \
        } \
    } while(0)

#endif // SAFE_ALLOCATION_H
