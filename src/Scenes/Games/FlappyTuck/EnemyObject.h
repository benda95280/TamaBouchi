#ifndef ENEMY_OBJECT_H
#define ENEMY_OBJECT_H

#include "GameObjectBase.h"

enum class EnemyType {
    FLYING_BIRD
    // Add more enemy types here
};

class EnemyObject : public GameObjectBase {
public:
    EnemyObject();
    EnemyObject(float x, float y, EnemyType type, const GraphicAssetData* asset);
    virtual ~EnemyObject() override = default;

    virtual void spawn(float x, float y, EnemyType type, const GraphicAssetData* asset);

    virtual void update(int speed, unsigned long deltaTime) override = 0;

    // draw(), collidesWith(), isOffScreen(), getX(), getWidth() inherited from GameObjectBase

    EnemyType getEnemyType() const { return _type; }
    GameObjectType getGameObjectType() const override { return GameObjectType::ENEMY; }

protected:
    float _vx, _vy;
    EnemyType _type;
};

#endif // ENEMY_OBJECT_H
