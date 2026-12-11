#ifndef COLLECTIBLE_OBJECT_H
#define COLLECTIBLE_OBJECT_H

#include "GameObjectBase.h"

enum class CollectibleType {
    COIN,
    POWERUP_GHOST,
    POWERUP_SLOWMO
    // Add more power-up types here
};

class CollectibleObject : public GameObjectBase {
public:
    CollectibleObject();
    CollectibleObject(float x, float y, CollectibleType type, const GraphicAssetData* asset);
    virtual ~CollectibleObject() override = default;

    virtual void spawn(float x, float y, CollectibleType type, const GraphicAssetData* asset);

    void update(int speed, unsigned long deltaTime) override;

    // draw(), collidesWith(), isOffScreen(), getX(), getWidth() inherited from GameObjectBase

    CollectibleType getCollectibleType() const { return _type; }
    GameObjectType getGameObjectType() const override { return GameObjectType::COLLECTIBLE; }

protected:
    CollectibleType _type;
};

#endif // COLLECTIBLE_OBJECT_H
