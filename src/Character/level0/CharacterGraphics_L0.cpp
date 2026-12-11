#include "CharacterGraphics_L0.h"
#include "../CharacterManager.h"
#include "../../Helper/GraphicAssetTypes.h"
#include "../../Helper/GeneratedAssets.h"

namespace CharacterGraphicsL0 {

    const GraphicAssetData* getLevel0Asset(GraphicType type) {
        switch (type) {
            case GraphicType::STATIC_IDLE:       return &Asset_Oeuf_Static;
            case GraphicType::DOWNING_SHEET:     return &Asset_Oeuf_Downing;
            case GraphicType::SNOOZE_1:          return &Asset_Oeuf_Snooze1;
            case GraphicType::SNOOZE_2:          return &Asset_Oeuf_Snooze2;
            case GraphicType::SICKNESS_COLD:     return &Asset_Sick_Cold;
            case GraphicType::SICKNESS_DIARRHEA: return &Asset_Sick_Diarrhea;
            case GraphicType::SICKNESS_HEADACHE: return &Asset_Sick_Headache;
            case GraphicType::SICKNESS_HOT:      return &Asset_Sick_Hot;
            case GraphicType::FLYING_BEE:        return &Asset_Fly_Bee;
            case GraphicType::FLYING_BUTTERFLY:  return &Asset_Fly_Butterfly;
            case GraphicType::FLYING_VEHICLE:    return &Asset_Fly_Space;
            default: return nullptr;
        }
    }

} // namespace CharacterGraphicsL0