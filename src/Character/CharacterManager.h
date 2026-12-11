#ifndef CHARACTER_MANAGER_H
#define CHARACTER_MANAGER_H
#include <array>
#include <vector>
#include <cstdint>
#include "GameStats.h"
#include "../Helper/GraphicAssetTypes.h" // <<< MODIFIED: Include new path
#include "../DebugUtils.h"
// Forward declaration
class SerialForwarder;
extern SerialForwarder *forwardedSerial_ptr;

// Maximum number of character levels supported
static constexpr uint32_t MAX_CHARACTER_LEVELS = 10;
static const int MAX_GRAPHIC_TYPES = 15; // Or whatever your max enum value is

enum class GraphicType
{
    STATIC_IDLE,
    DOWNING_SHEET,
    SNOOZE_1,
    SNOOZE_2,
    SICKNESS_COLD,
    SICKNESS_HOT,
    SICKNESS_DIARRHEA,
    SICKNESS_HEADACHE,
    FLYING_BEE,
    FLYING_BUTTERFLY,
    FLYING_VEHICLE
};

struct CharacterLevelData
{
    uint32_t level = 0;
    std::vector<Sickness> availableSicknesses;
    // --- Config flags for needs ---
    bool canBeHungry = true; // Default to true for higher levels
    bool canPoop = true;     // Default to true for higher levels
};
namespace CharacterGraphicsL0
{
    const GraphicAssetData* getLevel0Asset(GraphicType type);
}
// Add namespaces for L1 etc. when they are created
// namespace CharacterGraphicsL1 { void populateLevel1AssetData(GraphicAssetData* assetArray); }
class CharacterManager
{
public:
    CharacterManager(const CharacterManager &) = delete;
    CharacterManager &operator=(const CharacterManager &) = delete;
    static CharacterManager *getInstance();
    void init(GameStats *gameStats);
    void updateLevel(uint32_t currentAge);
    [[nodiscard]] bool getGraphicAssetData(GraphicType type, GraphicAssetData &outData) const;
    [[nodiscard]] const GraphicAssetData* getGraphicAssetDataPtr(GraphicType type) const;

    // --- MOVED and new methods ---
    [[nodiscard]] bool isSicknessAvailable(Sickness sicknessToCheck) const; // Moved from CharacterConfigL0
    [[nodiscard]] bool currentLevelCanBeHungry() const;
    [[nodiscard]] bool currentLevelCanPoop() const;
    // --- End MOVED and new methods ---

    [[nodiscard]] uint32_t getCurrentManagedLevel() const;
    [[nodiscard]] const std::vector<Sickness> &getAvailableSicknesses() const;

private:
    CharacterManager();
    ~CharacterManager() = default;
    static CharacterManager *_instance;
    
    // [OPTIMIZATION] Replaced std::map with fixed-size array to reduce memory overhead
    // Using a parallel validity array instead of std::optional for C++14 compatibility
    CharacterLevelData _levelDataArray[MAX_CHARACTER_LEVELS];
    bool _levelDataValid[MAX_CHARACTER_LEVELS] = {false};
    const CharacterLevelData *_currentLevelData = nullptr;
    GameStats *_gameStats_ptr = nullptr;

    void loadAllLevelData();
    void loadLevelData(uint32_t level); // <<< MODIFIED: Generic loader
};
#endif // CHARACTER_MANAGER_H