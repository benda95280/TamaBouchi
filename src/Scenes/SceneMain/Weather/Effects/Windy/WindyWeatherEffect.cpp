#include "WindyWeatherEffect.h"
#include <U8g2lib.h>
#include <algorithm>
#include <cmath>
#include "System/GameContext.h"
#include "DebugUtils.h"
#include "SerialForwarder.h"
#include "Renderer.h"
#include "Helper/Geometry.h" // <<< NEW INCLUDE

WindyWeatherEffect::WindyWeatherEffect(GameContext& context)
    : WeatherEffectBase(context) {
    if (_context.serialForwarder) _context.serialForwarder->println("WindyWeatherEffect created");
}

WindyWeatherEffect::~WindyWeatherEffect() {
}

void WindyWeatherEffect::init(unsigned long currentTime) {
    initWindLines();
    if (_context.serialForwarder) _context.serialForwarder->println("WindyWeatherEffect init");
}

void WindyWeatherEffect::update(unsigned long currentTime) {
    updateWindLines();
}

void WindyWeatherEffect::initWindLines() {
    if (!_context.renderer || !_windLines) return;
    int screenW = _context.renderer->getWidth();
    int screenH = _context.renderer->getHeight();
    for (int i = 0; i < MAX_WIND_LINES; ++i) {
        int dx = (int)_context.rng.next(8, 20);
        int dy = (int)_context.rng.next(-3, 4);
        _windLines[i].x1 = (int)_context.rng.next(0, screenW);
        _windLines[i].y1 = (int)_context.rng.next(0, screenH);
        _windLines[i].x2 = _windLines[i].x1 - dx;
        _windLines[i].y2 = _windLines[i].y1 + dy;
    }
}

void WindyWeatherEffect::updateWindLines() {
    if (!_context.renderer || !_windLines) return;
    int screenW = _context.renderer->getWidth();
    int screenH = _context.renderer->getHeight();
    for (int i = 0; i < MAX_WIND_LINES; ++i) {
        float baseSpeed = 1.5f; // Wind on its own is gentler than in a storm
        float windEffectSpeed = baseSpeed + fabsf(_currentWindFactor) * 2.0f;
        int dy = static_cast<int>(roundf(_currentWindFactor * 0.8f));
        dy = std::max(-2, std::min(2, dy));
        int dx_magnitude = static_cast<int>(roundf(windEffectSpeed));
        dx_magnitude = std::max(2, std::min(8, dx_magnitude));
        int dx = static_cast<int>(_currentWindFactor * (float)dx_magnitude);

        if (dx == 0 && _currentWindFactor != 0.0f) dx = (_currentWindFactor < 0) ? -1 : 1;

        _windLines[i].x1 += dx;
        _windLines[i].x2 += dx;
        _windLines[i].y1 += dy;
        _windLines[i].y2 += dy;

        bool outOfBounds = (_windLines[i].x1 < -30 && _windLines[i].x2 < -30) ||
                           (_windLines[i].x1 > screenW + 30 && _windLines[i].x2 > screenW + 30) ||
                           (_windLines[i].y1 < -20 && _windLines[i].y2 < -20) ||
                           (_windLines[i].y1 > screenH + 20 && _windLines[i].y2 > screenH + 20);
        
        if (outOfBounds) {
            if (_currentWindFactor > 0.1f) _windLines[i].x1 = - (int32_t)_context.rng.next(5, 20);
            else if (_currentWindFactor < -0.1f) _windLines[i].x1 = screenW + (int32_t)_context.rng.next(5, 20);
            else _windLines[i].x1 = (int32_t)_context.rng.next(0, screenW);
            _windLines[i].y1 = (int32_t)_context.rng.next(0, screenH);
            int len_dx = (int)_context.rng.next(12, 25);
            int len_dy = (int)_context.rng.next(-3, 4);
            _windLines[i].x2 = (_currentWindFactor > 0.1f) ? (_windLines[i].x1 + len_dx) : (_windLines[i].x1 - len_dx);
            _windLines[i].y2 = _windLines[i].y1 + len_dy;
        }
    }
}

void WindyWeatherEffect::drawWindLines() {
    if (!_context.renderer) return;
    Renderer& renderer = *_context.renderer;

    for (int i = 0; i < MAX_WIND_LINES; ++i) {
        int x1 = _windLines[i].x1;
        int y1 = _windLines[i].y1;
        int x2 = _windLines[i].x2;
        int y2 = _windLines[i].y2;
        
        if (Geometry::clipLine(x1, y1, x2, y2, 0, 0, renderer.getWidth() - 1, renderer.getHeight() - 1)) {
            renderer.drawLine(x1, y1, x2, y2);
        }
    }
}


void WindyWeatherEffect::drawBackground() { }
void WindyWeatherEffect::drawForeground() {
    if (fabsf(_currentWindFactor) < 0.6f) {
        return; // Don't draw if the wind is too calm
    }

    if (!_context.display) return;
    U8G2* u8g2 = _context.display;
    uint8_t originalColor = u8g2->getDrawColor();
    u8g2->setDrawColor(2); // XOR
    drawWindLines();
    u8g2->setDrawColor(originalColor);
}

WeatherType WindyWeatherEffect::getType() const {
    return WeatherType::WINDY;
}