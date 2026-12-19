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

    if (context.weatherManager) {
        context.weatherManager->clearEffects();
    }

    // Preserve only critical SYSTEM and WIFI_MANAGER debug flags
    debugFlags &= CRITICAL_DEBUG_FLAGS;

    debugPrint(DebugFeature::SYSTEM, "Emergency cleanup completed (caches cleared, verbose debug masked)");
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
