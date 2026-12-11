#ifndef ICON_INFO_H
#define ICON_INFO_H

#include <stdint.h>
#include "../../Helper/GraphicAssetTypes.h" // For GraphicAssetData

// --- MOVED IconAction enum definition HERE ---
enum class IconAction {
    NONE,
    GOTO_STATS,
    GOTO_PARAMS,
    GOTO_ACTION_MENU,
    ACTION_ICON1, 
    ACTION_ICON2,
    ACTION_ICON3,
    ACTION_ICON4,
    ACTION_ICON5,
    ACTION_ICON6,
    ACTION_SLEEP 
};
// --- END MOVED ---

struct IconInfo {
    const GraphicAssetData* asset = nullptr;
    IconAction action; 
    int x; // X position on screen
    int y; // Y position RELATIVE TO THE TOP OF ITS MENU BAR

    IconInfo(const GraphicAssetData* assetData = nullptr, IconAction act = IconAction::NONE, int iconX = -1, int iconY = -1)
        : asset(assetData), action(act), x(iconX), y(iconY) {}
};

#endif // ICON_INFO_H