/**
 * Memory Test for TamaBouchi
 * 
 * Simple test to validate heap usage patterns and detect memory leaks.
 * Run with: pio test -f test_memory
 */

#include <Arduino.h>
#include <unity.h>
#include <esp_heap_caps.h>

// Test heap allocation and deallocation
void test_heap_allocation() {
    // Get initial heap
    uint32_t initialHeap = ESP.getFreeHeap();
    TEST_ASSERT_GREATER_THAN(10000, initialHeap);  // Should have at least 10KB free
    
    // Allocate some memory
    void* ptr1 = malloc(1000);
    void* ptr2 = malloc(2000);
    void* ptr3 = malloc(500);
    
    TEST_ASSERT_NOT_NULL(ptr1);
    TEST_ASSERT_NOT_NULL(ptr2);
    TEST_ASSERT_NOT_NULL(ptr3);
    
    // Check heap decreased
    uint32_t afterAlloc = ESP.getFreeHeap();
    TEST_ASSERT_LESS_THAN(initialHeap, afterAlloc);
    
    // Free memory
    free(ptr1);
    free(ptr2);
    free(ptr3);
    
    // Check heap recovered (approximately)
    uint32_t afterFree = ESP.getFreeHeap();
    // Allow some tolerance for fragmentation
    TEST_ASSERT_GREATER_THAN(initialHeap - 1000, afterFree);
}

// Test string allocation patterns
void test_string_allocation() {
    uint32_t initialHeap = ESP.getFreeHeap();
    
    // Allocate and free strings
    for (int i = 0; i < 10; i++) {
        char* str = (char*)malloc(100);
        if (str) {
            snprintf(str, 100, "Test string %d", i);
            free(str);
        }
    }
    
    // Check heap didn't leak significantly
    uint32_t afterTest = ESP.getFreeHeap();
    TEST_ASSERT_GREATER_THAN(initialHeap - 500, afterTest);
}

// Test fragmentation resistance
void test_fragmentation() {
    uint32_t initialHeap = ESP.getFreeHeap();
    size_t initialLargestBlock = heap_caps_get_largest_free_block(MALLOC_CAP_8BIT);
    
    // Allocate and free in different patterns to create fragmentation
    void* ptrs[20];
    for (int i = 0; i < 20; i++) {
        ptrs[i] = malloc(100 + i * 10);
    }
    
    // Free every other pointer to create holes
    for (int i = 0; i < 20; i += 2) {
        free(ptrs[i]);
    }
    
    // Allocate smaller blocks to fill holes
    for (int i = 0; i < 10; i++) {
        ptrs[i] = malloc(50);
    }
    
    // Free remaining
    for (int i = 1; i < 20; i += 2) {
        free(ptrs[i]);
    }
    for (int i = 0; i < 10; i++) {
        free(ptrs[i]);
    }
    
    // Check fragmentation didn't get too bad
    size_t finalLargestBlock = heap_caps_get_largest_free_block(MALLOC_CAP_8BIT);
    float fragmentation = 1.0f - ((float)finalLargestBlock / (float)ESP.getFreeHeap());
    
    // Allow up to 50% fragmentation
    TEST_ASSERT_LESS_THAN(0.5f, fragmentation);
}

// Test memory monitoring
void test_memory_monitoring() {
    uint32_t heap1 = ESP.getFreeHeap();
    uint32_t heap2 = ESP.getFreeHeap();
    
    // Heap should be consistent when nothing is happening
    // Allow small tolerance for background tasks
    TEST_ASSERT_GREATER_THAN(heap1 - 100, heap2);
    TEST_ASSERT_LESS_THAN(heap1 + 100, heap2);
}

void setup() {
    delay(1000);  // Wait for serial monitor
    
    UNITY_BEGIN();
    
    RUN_TEST(test_heap_allocation);
    RUN_TEST(test_string_allocation);
    RUN_TEST(test_fragmentation);
    RUN_TEST(test_memory_monitoring);
    
    UNITY_END();
}

void loop() {
    // Nothing to do here
}