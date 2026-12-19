#include "FlyingEnemy.h"

FlyingEnemy::FlyingEnemy()
    : EnemyObject(0, 0, EnemyType::FLYING_BIRD, nullptr) {
    _vx = 0;
    _vy = 0;
}

FlyingEnemy::FlyingEnemy(float initX, float y, float speedX)
    : EnemyObject(initX, y, EnemyType::FLYING_BIRD, FlappyTuckGraphics::getEnemyBirdAsset()) {
    _vx = speedX; // Flying enemy has a horizontal speed
    _vy = 0;      // No vertical speed unless implemented
}

void FlyingEnemy::spawn(float spawnX, float y, float speedX) {
    EnemyObject::spawn(spawnX, y, EnemyType::FLYING_BIRD, FlappyTuckGraphics::getEnemyBirdAsset());
    _vx = speedX;
    _vy = 0;
    _speedScale = 1.0f;
}

void FlyingEnemy::update(int screenSpeed, unsigned long deltaTime) {
    // screenSpeed is the general speed of pipes, etc.
    // _speedScale applies active modifiers (e.g., slow-motion power-up).
    _x += _vx * _speedScale; 
    // _x -= screenSpeed; // If enemy should move with screen + its own speed

    // Animation
    updateAnimation();
}
