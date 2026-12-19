#ifndef HEAP_MONITOR_H
#define HEAP_MONITOR_H

#include <Arduino.h>
#include <esp_heap_caps.h>
#include "../DebugUtils.h"

/**
 * Simple heap monitoring utility for debugging memory usage.
 *
 * Usage:
 *   HeapMonitor::logHeap("After scene init");
 *   HeapMonitor::checkHeapStatus();
 */
class HeapMonitor {
public:
    static constexpr uint32_t HEAP_CRITICAL_THRESHOLD = 8000;
    static constexpr uint32_t HEAP_WARNING_THRESHOLD  = 15000;

    enum class HeapStatus {
        HEALTHY,      // >= 15KB free
        WARNING,      // 8-15KB free
        CRITICAL      // < 8KB free
    };

    [[nodiscard]] static constexpr HeapStatus classifyHeap(uint32_t freeHeap) {
        if (freeHeap < HEAP_CRITICAL_THRESHOLD) return HeapStatus::CRITICAL;
        if (freeHeap < HEAP_WARNING_THRESHOLD)  return HeapStatus::WARNING;
        return HeapStatus::HEALTHY;
    }

    [[nodiscard]] static constexpr float computeFragmentation(uint32_t freeHeap, size_t largestBlock) {
        if (freeHeap == 0) return 100.0f;
        return (1.0f - (static_cast<float>(largestBlock) / static_cast<float>(freeHeap))) * 100.0f;
    }

    // Throttled check interval - heap walks are expensive
    // Debug builds: 1s for responsive debugging
    // Release builds: 5s to reduce CPU overhead (~2-5% savings)
    #ifdef DEBUG_ENABLED
        static constexpr uint32_t THROTTLED_CHECK_INTERVAL_MS = 1000;
    #else
        static constexpr uint32_t THROTTLED_CHECK_INTERVAL_MS = 5000;
    #endif

    /**
     * Log current heap status with a label.
     *
     * Usage:
     *   HeapMonitor::logHeap("Start of setup");
     *   HeapMonitor::logHeap("After WiFi init");
     */
    static void logHeap(const char* label = nullptr) {
        uint32_t freeHeap = ESP.getFreeHeap();
        uint32_t minHeap = ESP.getMinFreeHeap();
        size_t largestBlock = heap_caps_get_largest_free_block(MALLOC_CAP_8BIT);

        if (label) {
            debugPrintf(DebugFeature::SYSTEM, "[Heap] %s: Free=%u, Min=%u, LargestBlock=%u\r\n",
                       label, freeHeap, minHeap, largestBlock);
        } else {
            debugPrintf(DebugFeature::SYSTEM, "[Heap] Free=%u, Min=%u, LargestBlock=%u\r\n",
                       freeHeap, minHeap, largestBlock);
        }
    }

    /**
     * Log heap delta between two points.
     *
     * Usage:
     *   uint32_t heapBefore = HeapMonitor::getHeap();
     *   // ... do some work ...
     *   HeapMonitor::logHeapDelta("Scene transition", heapBefore);
     */
    static uint32_t getHeap() {
        return ESP.getFreeHeap();
    }

    static bool evaluateHeapStatus(uint32_t freeHeap) {
        switch (classifyHeap(freeHeap)) {
            case HeapStatus::CRITICAL:
                debugPrintf(DebugFeature::SYSTEM, "[Heap] CRITICAL: Only %u bytes free!\r\n", freeHeap);
                return false;
            case HeapStatus::WARNING:
                debugPrintf(DebugFeature::SYSTEM, "[Heap] WARNING: Low heap - %u bytes free\r\n", freeHeap);
                return false;
            case HeapStatus::HEALTHY:
            default:
                return true;
        }
    }

    /**
     * Check heap status and log warnings if needed.
     * Returns true if heap is healthy, false if warning/critical.
     */
    static bool checkHeapStatus() {
        return evaluateHeapStatus(ESP.getFreeHeap());
    }

    /**
     * Get heap fragmentation percentage.
     * Higher percentage means more fragmentation.
     */
    static float getFragmentation() {
        size_t largestBlock = heap_caps_get_largest_free_block(MALLOC_CAP_8BIT);
        return computeFragmentation(ESP.getFreeHeap(), largestBlock);
    }

    /**
     * Log fragmentation status using pre-sampled values (avoids extra heap walks).
     */
    static void logFragmentation(uint32_t freeHeap, size_t largestBlock) {
        float fragmentation = computeFragmentation(freeHeap, largestBlock);
        debugPrintf(DebugFeature::SYSTEM, "[Heap] Fragmentation: %.1f%% (largest block: %u bytes)\r\n",
                   static_cast<double>(fragmentation), largestBlock);
    }

    /**
     * Log fragmentation status (single largest-block walk).
     */
    static void logFragmentation() {
        logFragmentation(ESP.getFreeHeap(), heap_caps_get_largest_free_block(MALLOC_CAP_8BIT));
    }
};

#endif // HEAP_MONITOR_H