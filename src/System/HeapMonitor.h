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
        if (freeHeap < HEAP_CRITICAL_THRESHOLD) {
            debugPrintf(DebugFeature::SYSTEM, "[Heap] CRITICAL: Only %u bytes free!\r\n", freeHeap);
            return false;
        }
        if (freeHeap < HEAP_WARNING_THRESHOLD) {
            debugPrintf(DebugFeature::SYSTEM, "[Heap] WARNING: Low heap - %u bytes free\r\n", freeHeap);
            return false;
        }
        return true;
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
        uint32_t freeHeap = ESP.getFreeHeap();

        if (freeHeap == 0) return 100.0f;

        float fragmentation = 1.0f - ((float)largestBlock / (float)freeHeap);
        return fragmentation * 100.0f;
    }

    /**
     * Log fragmentation status using pre-sampled values (avoids extra heap walks).
     */
    static void logFragmentation(uint32_t freeHeap, size_t largestBlock) {
        float fragmentation = (freeHeap == 0) ? 100.0f : (1.0f - (static_cast<float>(largestBlock) / static_cast<float>(freeHeap))) * 100.0f;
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