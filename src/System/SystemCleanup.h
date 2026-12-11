#ifndef SYSTEM_CLEANUP_H
#define SYSTEM_CLEANUP_H

#include <Arduino.h>
#include "System/GameContext.h"

/**
 * SystemCleanup - Manages graceful shutdown and emergency resource cleanup
 * 
 * This module handles:
 * 1. Emergency cleanup when heap is critically low
 * 2. Graceful shutdown of all subsystems
 * 3. Resource reclamation before deep sleep
 */
class SystemCleanup {
public:
    // Emergency cleanup thresholds
    static constexpr uint32_t HEAP_CRITICAL_THRESHOLD = 8000;    // Bytes - immediate action required
    static constexpr uint32_t HEAP_WARNING_THRESHOLD = 15000;    // Bytes - skip non-critical ops
    
    /**
     * Perform emergency cleanup when heap is critically low
     * - Clears caches
     * - Reduces buffer sizes
     * - Disables non-essential features temporarily
     */
    static void performEmergencyCleanup(GameContext& context);
    
    /**
     * Check heap status and return severity level
     */
    enum class HeapStatus {
        HEALTHY,      // > 15KB free
        WARNING,      // 8-15KB free
        CRITICAL      // < 8KB free
    };
    
    [[nodiscard]] static HeapStatus checkHeapStatus();
    
    /**
     * Graceful shutdown of all subsystems
     * Call before ESP.restart() or deep sleep
     */
    static void gracefulShutdown(GameContext& context);
};

#endif // SYSTEM_CLEANUP_H
