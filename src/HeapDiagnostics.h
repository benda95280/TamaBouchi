#ifndef HEAP_DIAGNOSTICS_H
#define HEAP_DIAGNOSTICS_H

#include <Arduino.h>
#include "esp_heap_caps.h"
#include "esp_heap_trace.h"

class HeapDiagnostics {
public:
    static void printDetailedStats();
    static void printMemoryInfo(uint32_t caps, const char* name);
    static void logHeapStats(const char* label);

    // Tracing (Commented out due to build issues in Arduino framework)
    /*
    static void startTracing();
    static void stopTracing();
    static void dumpTrace();
    */

private:
    /*
    static const size_t TRACE_ENTRIES = 50;
    static heap_trace_record_t _trace_records[TRACE_ENTRIES];
    static bool _is_tracing;
    */
};

#endif // HEAP_DIAGNOSTICS_H
