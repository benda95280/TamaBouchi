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
 *   HeapMonitor::logHeapDelta("Scene transition", heapBefore);
 */
class HeapMonitor {
public:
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

    static void logHeapDelta(const char* label, uint32_t heapBefore) {
        uint32_t heapAfter = ESP.getFreeHeap();
        int32_t delta = (int32_t)heapAfter - (int32_t)heapBefore;

        debugPrintf(DebugFeature::SYSTEM, "[Heap] %s: delta=%+d bytes (before=%u, after=%u)\r\n",
                   label, delta, heapBefore, heapAfter);
    }

    /**
     * Check heap status and log warnings if needed.
     * Returns true if heap is healthy, false if warning/critical.
     */
    static bool checkHeapStatus() {
        uint32_t freeHeap = ESP.getFreeHeap();

        if (freeHeap < 8000) {  // Critical: <8KB
            debugPrintf(DebugFeature::SYSTEM, "[Heap] CRITICAL: Only %u bytes free!\r\n", freeHeap);
            return false;
        } else if (freeHeap < 15000) {  // Warning: <15KB
            debugPrintf(DebugFeature::SYSTEM, "[Heap] WARNING: Low heap - %u bytes free\r\n", freeHeap);
            return false;
        }

        return true;  // Healthy
    }

    /**
     * Throttled version of checkHeapStatus() for use in tight loops.
     * Only actually walks the heap once per THROTTLED_CHECK_INTERVAL_MS.
     * Returns the last known status between checks.
     * Pass currentMillis to avoid redundant millis() calls.
     */
    static bool checkHeapStatusThrottled(unsigned long currentMillis) {
        static uint32_t lastStatus = 0; // 0=unknown, 1=healthy, 2=warning
        static unsigned long lastCheckTime = 0;

        if (currentMillis - lastCheckTime < THROTTLED_CHECK_INTERVAL_MS) {
            return lastStatus != 2; // Return cached status
        }

        lastCheckTime = currentMillis;
        uint32_t freeHeap = ESP.getFreeHeap();

        if (freeHeap < 8000) {
            debugPrintf(DebugFeature::SYSTEM, "[Heap] CRITICAL: Only %u bytes free!\r\n", freeHeap);
            lastStatus = 2;
            return false;
        } else if (freeHeap < 15000) {
            debugPrintf(DebugFeature::SYSTEM, "[Heap] WARNING: Low heap - %u bytes free\r\n", freeHeap);
            lastStatus = 2;
            return false;
        }

        lastStatus = 1;
        return true;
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
     * Log fragmentation status.
     */
    static void logFragmentation() {
        float fragmentation = getFragmentation();
        size_t largestBlock = heap_caps_get_largest_free_block(MALLOC_CAP_8BIT);

        debugPrintf(DebugFeature::SYSTEM, "[Heap] Fragmentation: %.1f%% (largest block: %u bytes)\r\n",
                   fragmentation, largestBlock);
    }
};

#endif // HEAP_MONITOR_H