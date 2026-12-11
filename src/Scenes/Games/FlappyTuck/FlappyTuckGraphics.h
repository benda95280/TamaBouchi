#ifndef FLAPPY_BIRD_GRAPHICS_H
#define FLAPPY_BIRD_GRAPHICS_H

#include "../../../Helper/GraphicAssetTypes.h" // For GraphicAssetData
#include "../../../Helper/GeneratedAssets.h"

namespace FlappyTuckGraphics {
    // Helper to get GraphicAssetData instances from GeneratedAssets
    inline const GraphicAssetData* getCoinAsset() { return &Asset_Flappy_Coin; }
    inline const GraphicAssetData* getPowerUpGhostAsset() { return &Asset_Flappy_Ghost; }
    inline const GraphicAssetData* getPowerUpSlowMoAsset() { return &Asset_Flappy_Slowmo; }
    inline const GraphicAssetData* getEnemyBirdAsset() { return &Asset_Flappy_Enemy; }
    inline const GraphicAssetData* getPipeHazardAsset() { return &Asset_Flappy_Hazard; }
}

#endif