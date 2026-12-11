#include "GameObjectBase.h"
#include <U8g2lib.h>
#include <cmath>
#include "../../../Helper/AssetDrawer.h"
#include "../../../Helper/DrawColorGuard.h"
#include "../../../GlobalMappings.h"

GameObjectBase::GameObjectBase()
    : _x(0), _y(0), _asset(nullptr), _currentFrame(0), _lastFrameUpdateTime(0) {}

void GameObjectBase::draw(Renderer& renderer) {
    if (!_asset || !_asset->isValid()) return;

    U8G2* u8g2 = static_cast<U8G2*>(renderer.getNativeDisplay());
    if (!u8g2) return;

    DrawColorGuard colorGuard(u8g2, 1);

    int drawX = static_cast<int>(roundf(_x));
    int drawY = static_cast<int>(roundf(_y));

    AssetDrawer::draw(renderer, drawX, drawY, *_asset, _currentFrame);
}

bool GameObjectBase::collidesWith(const Geometry::Rect& birdRect) const {
    if (!_asset) return false;
    return birdRect.intersects({_x, _y, (float)_asset->width, (float)_asset->height});
}

bool GameObjectBase::isOffScreen() const {
    if (!_asset) return _x < -10;
    return (_x + _asset->width) < -10 || _y + _asset->height < -10 || _y > SCREEN_HEIGHT + 10;
}

void GameObjectBase::updateAnimation() {
    if (_asset && _asset->isSpritesheet()) {
        unsigned long currentTime = millis();
        if (currentTime - _lastFrameUpdateTime >= _asset->frameDurationMs) {
            _lastFrameUpdateTime = currentTime;
            _currentFrame = (_currentFrame + 1) % _asset->frameCount;
        }
    }
}
