#include "EnemyObject.h"

EnemyObject::EnemyObject()
    : GameObjectBase(), _vx(0), _vy(0), _type(EnemyType::FLYING_BIRD) {}

EnemyObject::EnemyObject(float initX, float y, EnemyType type, const GraphicAssetData* asset)
    : GameObjectBase(), _vx(0), _vy(0), _type(type) {
    _x = initX;
    _y = y;
    _asset = asset;
}

void EnemyObject::spawn(float spawnX, float y, EnemyType type, const GraphicAssetData* asset) {
    _x = spawnX;
    _y = y;
    _vx = 0;
    _vy = 0;
    _type = type;
    _asset = asset;
    _currentFrame = 0;
    _lastFrameUpdateTime = 0;
}
