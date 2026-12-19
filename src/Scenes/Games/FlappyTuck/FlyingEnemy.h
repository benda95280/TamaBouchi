#ifndef FLYING_ENEMY_H
#define FLYING_ENEMY_H

#include "EnemyObject.h"
#include "FlappyTuckGraphics.h"

class FlyingEnemy : public EnemyObject {
public:
    FlyingEnemy();
    FlyingEnemy(float x, float y, float speedX);
    ~FlyingEnemy() override = default;

    using EnemyObject::spawn;
    void spawn(float x, float y, float speedX);

    void update(int screenSpeed, unsigned long deltaTime) override;
    void setSpeedScale(float scale) { _speedScale = scale; }

private:
    float _speedScale = 1.0f;
    // Draw, isOffScreen, collidesWith, getX, getWidth inherited or use EnemyObject's
};

#endif // FLYING_ENEMY_H
