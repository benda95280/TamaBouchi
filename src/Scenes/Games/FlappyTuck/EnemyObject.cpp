#include "EnemyObject.h"

EnemyObject::EnemyObject()
    : GameObjectBase(), _vx(0), _vy(0), _type(EnemyType::FLYING_BIRD) {}

EnemyObject::EnemyObject(float x, float y, EnemyType type, const GraphicAssetData* asset)
    : GameObjectBase(), _vx(0), _vy(0), _type(type) {
    _x = x;
    _y = y;
    _asset = asset;
}

void EnemyObject::spawn(float x, float y, EnemyType type, const GraphicAssetData* asset) {
    _x = x;
    _y = y;
    _vx = 0;
    _vy = 0;
    _type = type;
    _asset = asset;
    _currentFrame = 0;
    _lastFrameUpdateTime = 0;
}
