// --- START OF FILE src/character/CharacterManager.cpp ---
#include "CharacterManager.h"
#include "SerialForwarder.h"
#include "../Helper/GraphicAssetTypes.h" // <<< MODIFIED: Include new path for GraphicAssetData
#include "../DebugUtils.h"
#include "level0/CharacterGraphics_L0.h"
#include "level0/CharacterConfig_L0.h"

CharacterManager *CharacterManager::_instance = nullptr;
CharacterManager::CharacterManager()
{
    debugPrint(DebugFeature::CHARACTER_MANAGER, "CharacterManager constructing...");
    loadAllLevelData();
    debugPrint(DebugFeature::CHARACTER_MANAGER, "CharacterManager construction complete.");
}
CharacterManager *CharacterManager::getInstance()
{
    if (_instance == nullptr)
    {
        _instance = new CharacterManager();
    }
    return _instance;
}
void CharacterManager::init(GameStats *gameStats)
{
    _gameStats_ptr = gameStats;
    if (_gameStats_ptr)
    {
        updateLevel(_gameStats_ptr->age);
        debugPrintf(DebugFeature::CHARACTER_MANAGER, "CharacterManager initialized. Active level data: %u\r\n", getCurrentManagedLevel());
    }
    else
    {
        debugPrint(DebugFeature::CHARACTER_MANAGER, "CharacterManager Error: GameStats pointer is null during init!");
        updateLevel(0);
        if (_currentLevelData)
        {
            debugPrint(DebugFeature::CHARACTER_MANAGER, "CharacterManager Warning: Defaulting to Level 0 data due to missing GameStats.");
        }
        else
        {
            debugPrint(DebugFeature::CHARACTER_MANAGER, "CharacterManager FATAL Error: Level 0 data could not be loaded!");
        }
    }
}
void CharacterManager::loadAllLevelData()
{
    // This function will call loadLevelData for each implemented level
    loadLevelData(0);
    // When Level 1 is added, uncomment:
    // loadLevelData(1);
    // etc.
}
void CharacterManager::loadLevelData(uint32_t level)
{
    // [OPTIMIZATION] Check bounds and if already loaded
    if (level >= MAX_CHARACTER_LEVELS) {
        debugPrintf(DebugFeature::CHARACTER_MANAGER, "Error: Level %u exceeds maximum supported level %u.\r\n", level, MAX_CHARACTER_LEVELS - 1);
        return;
    }
    
    if (_levelDataValid[level])
    {
        debugPrintf(DebugFeature::CHARACTER_MANAGER, "Level %u data already loaded.\r\n", level);
        return;
    }
    
    debugPrintf(DebugFeature::CHARACTER_MANAGER, "Loading character data for Level %u...\r\n", level);
    CharacterLevelData data{ .level = level };

    switch (level)
    {
    case 0:
    {
        data.availableSicknesses = CharacterConfigL0::availableSicknesses;
        data.canBeHungry = CharacterConfigL0::canBeHungry;
        data.canPoop = CharacterConfigL0::canPoop;
        break;
    }
    // --- Example for future Level 1 ---
    // case 1:
    // {
    //     data.availableSicknesses = CharacterConfigL1::availableSicknessesL1;
    //     data.canBeHungry = CharacterConfigL1::canBeHungryL1;
    //     data.canPoop = CharacterConfigL1::canPoopL1;
    //     break;
    // }
    // --- End Example for Level 1 ---
    default:
        debugPrintf(DebugFeature::CHARACTER_MANAGER, "Error: No data loader defined for level %u. Cannot load.\r\n", level);
        return; // Do not add incomplete data to the array
    }

    _levelDataArray[level] = data;
    _levelDataValid[level] = true;
    debugPrintf(DebugFeature::CHARACTER_MANAGER, "Successfully loaded data for Level %u.\r\n", level);
}
void CharacterManager::updateLevel(uint32_t currentAge)
{
    uint32_t targetLevel = 0;
    const CharacterLevelData *foundData = nullptr;

    // [OPTIMIZATION] Find the highest level definition that is less than or equal to currentAge
    // Using array iteration instead of map iteration
    uint32_t highestMatchingLevel = 0;
    bool aMatchWasFound = false;

    for (uint32_t lvl = 0; lvl <= currentAge && lvl < MAX_CHARACTER_LEVELS; ++lvl)
    {
        if (_levelDataValid[lvl])
        {
            const CharacterLevelData& levelData = _levelDataArray[lvl];
            if (lvl >= highestMatchingLevel)
            { // And it's the highest such level found so far
                highestMatchingLevel = lvl;
                foundData = &levelData;
                aMatchWasFound = true;
            }
        }
    }

    // If no level matched (e.g., currentAge is less than the lowest defined level, or array is empty)
    // default to trying to load/use level 0.
    if (!aMatchWasFound)
    {
        if (_levelDataValid[0])
        {
            foundData = &_levelDataArray[0];
            highestMatchingLevel = 0;
            debugPrintf(DebugFeature::CHARACTER_MANAGER, "CharacterManager: No direct level match for age %u. Defaulting to Level 0.\r\n", currentAge);
        }
        else
        {
            // This case should be rare if Level 0 is always loaded.
            debugPrintf(DebugFeature::CHARACTER_MANAGER, "CharacterManager Error: No level data found for age %u or lower, AND Level 0 data is missing!\r\n", currentAge);
            _currentLevelData = nullptr; // Ensure no stale data is used
            return;
        }
    }

    if (foundData != nullptr)
    {
        if (_currentLevelData == nullptr || _currentLevelData->level != highestMatchingLevel)
        {
            _currentLevelData = foundData;
            debugPrintf(DebugFeature::CHARACTER_MANAGER, "CharacterManager: Set active character level data to %u (for age %u).\r\n", highestMatchingLevel, currentAge);
        }
    }
    else
    { // This block should ideally not be reached if Level 0 is always available
        if (_currentLevelData == nullptr)
        { // Only print error if we truly have no current level set
            debugPrintf(DebugFeature::CHARACTER_MANAGER, "CharacterManager Error: No suitable level data found for age %u. _currentLevelData remains null.\r\n", currentAge);
        }
    }
}
bool CharacterManager::getGraphicAssetData(GraphicType type, GraphicAssetData &outData) const
{
    const GraphicAssetData* asset = getGraphicAssetDataPtr(type);
    if (asset && asset->isValid())
    {
        outData = *asset;
        return true;
    }
    debugPrintf(DebugFeature::CHARACTER_MANAGER, "CharacterManager::getGraphicAssetData Error: GraphicType %d not found/valid in current level data.\r\n", (int)type);
    return false;
}
const GraphicAssetData* CharacterManager::getGraphicAssetDataPtr(GraphicType type) const
{
    uint32_t lvl = getCurrentManagedLevel();
    switch (lvl)
    {
    case 0:
        return CharacterGraphicsL0::getLevel0Asset(type);
    default:
        return nullptr;
    }
}
// --- Implementation for new/moved methods ---
bool CharacterManager::isSicknessAvailable(Sickness sicknessToCheck) const
{
    if (!_currentLevelData)
    {
        debugPrint(DebugFeature::CHARACTER_MANAGER, "CharacterManager::isSicknessAvailable Error: No current level data.");
        return false; // Or default to true/false based on desired behavior
    }
    for (const auto &available : _currentLevelData->availableSicknesses)
    {
        if (sicknessToCheck == available)
        {
            return true;
        }
    }
    return false;
}
bool CharacterManager::currentLevelCanBeHungry() const
{
    if (!_currentLevelData)
    {
        debugPrint(DebugFeature::CHARACTER_MANAGER, "CharacterManager::currentLevelCanBeHungry Error: No current level data.");
        return true; // Default to true if no data
    }
    return _currentLevelData->canBeHungry;
}
bool CharacterManager::currentLevelCanPoop() const
{
    if (!_currentLevelData)
    {
        debugPrint(DebugFeature::CHARACTER_MANAGER, "CharacterManager::currentLevelCanPoop Error: No current level data.");
        return true; // Default to true if no data
    }
    return _currentLevelData->canPoop;
}
// --- End Implementation ---
uint32_t CharacterManager::getCurrentManagedLevel() const
{
    return (_currentLevelData) ? _currentLevelData->level : 0; // Default to 0 if no data
}
const std::vector<Sickness> &CharacterManager::getAvailableSicknesses() const
{
    static const std::vector<Sickness> emptyVector;
    if (!_currentLevelData)
    {
        debugPrint(DebugFeature::CHARACTER_MANAGER, "CharacterManager::getAvailableSicknesses Warning: No current level data!");
        return emptyVector;
    }
    return _currentLevelData->availableSicknesses;
}
// --- END OF FILE src/character/CharacterManager.cpp ---
