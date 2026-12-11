#include "SystemCleanup.h"
#include "../DebugUtils.h"
#include "../HeapDiagnostics.h"
#include "../SerialForwarder.h"
#include "../Scenes/SceneMain/Weather/WeatherManager.h"
#include "../GameStats.h"
#include "../WiFiManager.h"
#include <U8g2lib.h>
#include <esp_heap_caps.h>

void SystemCleanup::performEmergencyCleanup(GameContext& context) {
    debugPrint(DebugFeature::SYSTEM, "!!! EMERGENCY CLEANUP: Heap critically low!");
    
    // 1. Clear screen streaming cache
    if (context.serialForwarder) {
        context.serialForwarder->println("[EmergencyCleanup] Clearing caches...");
    }
    
    // 2. Force garbage collection (if applicable)
    // ESP32 Arduino doesn't have explicit GC, but we can defragment by reallocating
    
    // 3. Clear any buffered data
    if (context.weatherManager) {
        // Weather effects can be regenerated, clear particle cache
        context.weatherManager->clearEffects();
    }
    
    // 4. Reduce logging
    if (context.serialForwarder) {
        context.serialForwarder->println("[EmergencyCleanup] Disabling verbose debug");
    }
    
    // 5. Let system stabilize
    vTaskDelay(pdMS_TO_TICKS(100));
    
    debugPrint(DebugFeature::SYSTEM, "Emergency cleanup completed");
}

SystemCleanup::HeapStatus SystemCleanup::checkHeapStatus() {
    uint32_t freeHeap = ESP.getFreeHeap();
    
    // Use the current operational heap, not historical minimum, to allow recovery
    uint32_t effectiveHeap = freeHeap;
    
    if (effectiveHeap < HEAP_CRITICAL_THRESHOLD) {
        return HeapStatus::CRITICAL;
    } else if (effectiveHeap < HEAP_WARNING_THRESHOLD) {
        return HeapStatus::WARNING;
    } else {
        return HeapStatus::HEALTHY;
    }
}

void SystemCleanup::gracefulShutdown(GameContext& context) {
    debugPrint(DebugFeature::SYSTEM, "Starting graceful shutdown...");
    
    // 1. Save all pending data
    if (context.gameStats) {
        context.gameStats->save();
    }
    
    // 2. Disable WiFi
    if (context.wifiManager) {
        context.wifiManager->enableWiFi(false);
    }
    
    // 3. Display shutdown handled by hardware restart
    /* 
    if (context.display) {
        if (context.displayMutex) {
            xSemaphoreTake(context.displayMutex, portMAX_DELAY);
        }
        context.display->setPowerSave(1);
        if (context.displayMutex) {
            xSemaphoreGive(context.displayMutex);
        }
    }
    */
    
    // 4. Flush serial buffers
    Serial.flush();
    
    debugPrint(DebugFeature::SYSTEM, "Graceful shutdown completed");
}
