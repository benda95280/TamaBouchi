#ifndef SYSTEM_CLEANUP_H
#define SYSTEM_CLEANUP_H

#include <Arduino.h>
#include "System/GameContext.h"
#include "System/HeapMonitor.h"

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
    // Shared thresholds (single source of truth in HeapMonitor)
    static constexpr uint32_t HEAP_CRITICAL_THRESHOLD = HeapMonitor::HEAP_CRITICAL_THRESHOLD;
    static constexpr uint32_t HEAP_WARNING_THRESHOLD  = HeapMonitor::HEAP_WARNING_THRESHOLD;
    
    /**
     * Perform emergency cleanup when heap is critically low
     * - Clears caches
     * - Reduces buffer sizes
     * - Disables non-essential features temporarily
     */
    static void performEmergencyCleanup(GameContext& context);
    
    /**
     * Check heap status and return severity level (alias to HeapMonitor::HeapStatus)
     */
    using HeapStatus = HeapMonitor::HeapStatus;
    
    [[nodiscard]] static HeapStatus checkHeapStatus();
};

#endif // SYSTEM_CLEANUP_H
