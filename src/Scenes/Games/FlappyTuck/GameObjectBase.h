#ifndef GAME_OBJECT_BASE_H
#define GAME_OBJECT_BASE_H

#include "GameObject.h"
#include "../../../Helper/GraphicAssetTypes.h"

/**
 * Intermediate base class for sprite-based game objects that share
 * common position, asset, and animation state.
 *
 * Sits between GameObject (pure interface) and concrete types like
 * EnemyObject and CollectibleObject.
 */
class GameObjectBase : public GameObject {
public:
    GameObjectBase();
    virtual ~GameObjectBase() override = default;

    // --- Shared concrete implementations ---
    void draw(Renderer& renderer) override;
    bool collidesWith(const Geometry::Rect& birdRect) const override;
    bool isOffScreen() const override;

    // --- Getters ---
    int getX() const override { return static_cast<int>(_x); }
    int getWidth() const override { return _asset ? _asset->width : 0; }
    int getHeight() const { return _asset ? _asset->height : 0; }

protected:
    float _x, _y;
    const GraphicAssetData* _asset;
    int _currentFrame;
    unsigned long _lastFrameUpdateTime;

    /**
     * Shared sprite animation logic. Call from subclass update() if needed.
     */
    void updateAnimation();
};

#endif // GAME_OBJECT_BASE_H
