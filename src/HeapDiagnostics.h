#ifndef HEAP_DIAGNOSTICS_H
#define HEAP_DIAGNOSTICS_H

#include <Arduino.h>
#include "esp_heap_caps.h"

class HeapDiagnostics {
public:
    static void printDetailedStats();
    static void printMemoryInfo(uint32_t caps, const char* name);
    static void logHeapStats(const char* label);
};

#endif // HEAP_DIAGNOSTICS_H
