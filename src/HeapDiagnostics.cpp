#include "HeapDiagnostics.h"
#include <SerialForwarder.h>

extern SerialForwarder* forwardedSerial_ptr;

void HeapDiagnostics::printDetailedStats() {
    logHeapStats("Detailed Stats Request");
    
    // Detailed system breakdown
    printMemoryInfo(MALLOC_CAP_DEFAULT, "Default (DRAM + SPIRAM if available)");
    printMemoryInfo(MALLOC_CAP_INTERNAL, "Internal DRAM");
    
    #ifdef BOARD_HAS_PSRAM
        printMemoryInfo(MALLOC_CAP_SPIRAM, "SPIRAM");
    #endif

    if (forwardedSerial_ptr) {
        forwardedSerial_ptr->println("--------------------------------------------------");
    }
}

void HeapDiagnostics::printMemoryInfo(uint32_t caps, const char* name) {
    if (!forwardedSerial_ptr) return;

    multi_heap_info_t info;
    heap_caps_get_info(&info, caps);
    
    forwardedSerial_ptr->printf("\r\n--- Memory Region: %s ---\r\n", name);
    forwardedSerial_ptr->printf("  Total Free Bytes: %zu\r\n", info.total_free_bytes);
    forwardedSerial_ptr->printf("  Total Allocated Bytes: %zu\r\n", info.total_allocated_bytes);
    forwardedSerial_ptr->printf("  Largest Free Block: %zu\r\n", info.largest_free_block);
    forwardedSerial_ptr->printf("  Minimum Free Bytes: %zu\r\n", info.minimum_free_bytes);
    forwardedSerial_ptr->printf("  Allocated Blocks: %zu\r\n", info.allocated_blocks);
    forwardedSerial_ptr->printf("  Free Blocks: %zu\r\n", info.free_blocks);
    forwardedSerial_ptr->printf("  Total Blocks: %zu\r\n", info.total_blocks);
}

void HeapDiagnostics::logHeapStats(const char* label) {
    if (!forwardedSerial_ptr) return;

    forwardedSerial_ptr->printf("\r\n[HEAP LOG] %s\r\n", label);
    forwardedSerial_ptr->printf("  Free Heap: %lu\r\n", static_cast<unsigned long>(esp_get_free_heap_size()));
    forwardedSerial_ptr->printf("  Min Free Heap: %lu\r\n", static_cast<unsigned long>(esp_get_minimum_free_heap_size()));
    forwardedSerial_ptr->printf("  Largest Free Block: %u\r\n", heap_caps_get_largest_free_block(MALLOC_CAP_DEFAULT));
}
