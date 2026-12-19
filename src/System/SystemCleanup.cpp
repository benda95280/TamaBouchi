#include "SystemCleanup.h"
#include "../DebugUtils.h"
#include "../Scenes/SceneMain/Weather/WeatherManager.h"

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
    // Use the current operational heap, not historical minimum, to allow recovery
    return HeapMonitor::classifyHeap(ESP.getFreeHeap());
}
