#include "CollectibleObject.h"

CollectibleObject::CollectibleObject()
    : GameObjectBase(), _type(CollectibleType::COIN) {}

CollectibleObject::CollectibleObject(float initX, float y, CollectibleType type, const GraphicAssetData* asset)
    : GameObjectBase(), _type(type) {
    _x = initX;
    _y = y;
    _asset = asset;
}

void CollectibleObject::spawn(float spawnX, float y, CollectibleType type, const GraphicAssetData* asset) {
    _x = spawnX;
    _y = y;
    _type = type;
    _asset = asset;
    _currentFrame = 0;
    _lastFrameUpdateTime = 0;
}

void CollectibleObject::update(int speed, unsigned long deltaTime) {
    _x -= speed;
    updateAnimation();
}
