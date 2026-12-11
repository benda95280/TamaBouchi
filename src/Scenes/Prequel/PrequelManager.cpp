#include "PrequelManager.h"
// #include "SerialForwarder.h" // Access via context if GameContext were passed
#include "../../System/GameContext.h" // <<< NEW INCLUDE
#include "../../DebugUtils.h"


PrequelManager::PrequelManager(GameContext& context) : // Takes GameContext
    _context(context) // Store context reference
{
    debugPrint(DebugFeature::SCENES,"PrequelManager Initialized with GameContext.");
}

const char* PrequelManager::getNextSceneNameAfterBootOrPrequel() { 
    if (!_context.gameStats) { // Access via context
        debugPrint(DebugFeature::SCENES,"PrequelManager Error: GameStats (via context) is null! Defaulting to MAIN scene.");
        return "MAIN"; 
    }
    GameStats* gameStats = _context.gameStats; // Convenience pointer

    if (gameStats->selectedLanguage == LANGUAGE_UNINITIALIZED) {
        debugPrint(DebugFeature::SCENES,"PrequelManager: Language not set. -> LANGUAGE_SELECT_PREQUEL");
        return "LANGUAGE_SELECT_PREQUEL";
    }

    if (gameStats->completedPrequelStage == PrequelStage::PREQUEL_FINISHED) {
        debugPrint(DebugFeature::SCENES,"PrequelManager: Prequel finished. -> MAIN");
        return "MAIN";
    }

    const char* nextPrequelSceneName = "MAIN"; 
    switch (gameStats->completedPrequelStage) {
        case PrequelStage::NONE: 
        case PrequelStage::LANGUAGE_SELECTED:
            nextPrequelSceneName = "PREQUEL_STAGE_1";
            debugPrint(DebugFeature::SCENES,"PrequelManager: Language selected or NONE. -> PREQUEL_STAGE_1");
            break;
        case PrequelStage::STAGE_1_AWAKENING_COMPLETE:
            nextPrequelSceneName = "PREQUEL_STAGE_2";
            debugPrint(DebugFeature::SCENES,"PrequelManager: Stage 1 complete. -> PREQUEL_STAGE_2");
            break;
        case PrequelStage::STAGE_2_CONGLOMERATE_COMPLETE:
            nextPrequelSceneName = "PREQUEL_STAGE_3";
            debugPrint(DebugFeature::SCENES,"PrequelManager: Stage 2 complete. -> PREQUEL_STAGE_3");
            break;
        case PrequelStage::STAGE_3_JOURNEY_COMPLETE:
            nextPrequelSceneName = "PREQUEL_STAGE_4";
            debugPrint(DebugFeature::SCENES,"PrequelManager: Stage 3 complete. -> PREQUEL_STAGE_4");
            break;
        case PrequelStage::STAGE_4_SHELLWEAVE_COMPLETE:
            debugPrint(DebugFeature::SCENES,"PrequelManager: Stage 4 complete. Marking prequel as finished. -> MAIN.");
            gameStats->setCompletedPrequelStage(PrequelStage::PREQUEL_FINISHED); 
            gameStats->save();
            nextPrequelSceneName = "MAIN";
            break;
        default:
            debugPrintf(DebugFeature::SCENES,"PrequelManager: Unknown prequel stage %d. Defaulting to MAIN.\r\n", (int)gameStats->completedPrequelStage);
            nextPrequelSceneName = "MAIN";
            break;
    }
    return nextPrequelSceneName;
}