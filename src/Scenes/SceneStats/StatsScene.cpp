#include "StatsScene.h"
#include "GlobalMappings.h"
#include "SceneManager.h"
#include "InputManager.h"
#include "Renderer.h"
#include "../../GameStats.h"
#include "../../Localization.h"
#include "../../character/CharacterManager.h"
#include "../../DebugUtils.h"
#include "../../Helper/Geometry.h"
#include "../../Helper/TrigUtils.h"
#include "../../Helper/CircleLUT.h"
#include "../../Helper/FastDraw.h"
#include "../../Transitions/PageFlipTransition.h"
#include <U8g2lib.h>
#include <cmath>
#include <stdio.h>
#include <algorithm>

// ============================================================================
// PERFECTLY CENTERED 12x12 PIXEL ICONS (XBM Format)
// ============================================================================

// Heart (Perfectly Centered)
static const unsigned char icon_heart_12x12[] PROGMEM = {
  0x00, 0x00, 0x00, 0x00, 0x1c, 0x01, 0xfe, 0x03, 0xfe, 0x03, 0xfe, 0x03, 
  0xfc, 0x01, 0xf8, 0x00, 0x70, 0x00, 0x20, 0x00, 0x00, 0x00, 0x00, 0x00 };

// Lightning Bolt / Energy (Perfectly Centered)
static const unsigned char icon_energy_12x12[] PROGMEM = {
  0x00, 0x00, 0x60, 0x00, 0x70, 0x00, 0x38, 0x00, 0x7c, 0x00, 0xf0, 0x01, 
  0x70, 0x00, 0x60, 0x00, 0x20, 0x00, 0x10, 0x00, 0x00, 0x00, 0x00, 0x00 };

// Measuring Ruler / Age (NEW)
static const unsigned char icon_ruler_12x12[] PROGMEM = {
  0x00, 0x00, 0xf8, 0x01, 0x08, 0x01, 0x38, 0x01, 0x08, 0x01, 0x18, 0x01, 
  0x08, 0x01, 0x38, 0x01, 0x08, 0x01, 0x18, 0x01, 0xf8, 0x01, 0x00, 0x00 };

// Bowl / Food (Centered)
static const unsigned char icon_food_12x12[] PROGMEM = {
  0x00, 0x00, 0x90, 0x00, 0x20, 0x01, 0x90, 0x00, 0x00, 0x00, 0xfe, 0x07, 
  0xfe, 0x07, 0xfc, 0x03, 0xf8, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 };

// Bubbles / Clean (Centered)
static const unsigned char icon_clean_12x12[] PROGMEM = {
  0x00, 0x00, 0x18, 0x00, 0x24, 0x01, 0x64, 0x02, 0x98, 0x02, 0x80, 0x01, 
  0x30, 0x00, 0x48, 0x00, 0x48, 0x00, 0x30, 0x00, 0x00, 0x00, 0x00, 0x00 };

// Weight Scale (Centered)
static const unsigned char icon_scale_12x12[] PROGMEM = {
  0x00, 0x00, 0x60, 0x00, 0x60, 0x00, 0xfc, 0x03, 0x64, 0x02, 0x62, 0x04, 
  0xf6, 0x06, 0x60, 0x00, 0x60, 0x00, 0xf8, 0x01, 0x00, 0x00, 0x00, 0x00 };

// Poop (Centered)
static const unsigned char icon_poop_12x12[] PROGMEM = {
  0x00, 0x00, 0x60, 0x00, 0x90, 0x00, 0xf0, 0x00, 0x48, 0x01, 0xfc, 0x03, 
  0x04, 0x02, 0xfc, 0x03, 0xfe, 0x07, 0xfc, 0x03, 0x00, 0x00, 0x00, 0x00 };

// Medical Cross (Centered)
static const unsigned char icon_cross_12x12[] PROGMEM = {
  0x00, 0x00, 0x00, 0x00, 0xf0, 0x00, 0xf0, 0x00, 0xfc, 0x03, 0xfc, 0x03, 
  0xfc, 0x03, 0xfc, 0x03, 0xf0, 0x00, 0xf0, 0x00, 0x00, 0x00, 0x00, 0x00 };


// ============================================================================
// SCENE IMPLEMENTATION
// ============================================================================

StatsScene::StatsScene() {
    debugPrint(DebugFeature::SCENES, "StatsScene (Steampunk 2.0) created.");
}

StatsScene::~StatsScene() { 
    debugPrint(DebugFeature::SCENES, "StatsScene destroyed."); 
}

void StatsScene::onSceneInit() { 
    u8g2_ptr = _gameContext->display; 
}

void StatsScene::registerSceneInputs() {
    registerInput(EDGE_Button::LEFT, EDGE_Event::CLICK, [this](){ this->onLeftClick(); });
    registerInput(EDGE_Button::RIGHT, EDGE_Event::CLICK, [this](){ this->onRightClick(); });
    registerInput(EDGE_Button::OK, EDGE_Event::LONG_PRESS, [this](){ this->onButtonOkLongPress(); }, DLG_KEY_CANCEL);
}

void StatsScene::onSceneEnter() {
    _currentPage = 0;
    _lastPage = 0;
    _transitionOffsetX = 0.0f;
    _gearRotationAngle = 0.0f;
}

void StatsScene::onSceneExit() {
}

void StatsScene::onSceneUpdate(unsigned long deltaTime) {
    // Continuously rotate the mechanical gear
    _gearRotationAngle += (deltaTime / 1000.0f) * 1.5f;
    if (_gearRotationAngle > 2 * PI_F) _gearRotationAngle -= 2 * PI_F;

    // Animate page slide offset towards 0
    if (_transitionOffsetX != 0.0f) {
        float damp = std::min(1.0f, (deltaTime / 1000.0f) * 12.0f);
        _transitionOffsetX += (0.0f - _transitionOffsetX) * damp;
        if (fabsf(_transitionOffsetX) < 1.0f) _transitionOffsetX = 0.0f;
    }
}

void StatsScene::onLeftClick() {
    _lastPage = _currentPage;
    _currentPage = (_currentPage - 1 + MAX_PAGES) % MAX_PAGES;
    _transitionOffsetX = -(float)SCREEN_WIDTH; // Slide from left
}

void StatsScene::onRightClick() {
    _lastPage = _currentPage;
    _currentPage = (_currentPage + 1) % MAX_PAGES;
    _transitionOffsetX = (float)SCREEN_WIDTH; // Slide from right
}

void StatsScene::onButtonOkLongPress() { 
    if (_gameContext && _gameContext->sceneManager) { 
        _gameContext->sceneManager->requestSetCurrentScene("MAIN", nullptr, &_gameContext->pageFlipTransition);
    }
}

void StatsScene::onSceneDraw(Renderer& renderer) {
    GameStats* gs = _gameContext->gameStats;

    // Force top-left alignment for reliable cross-platform text drawing
    u8g2_ptr->setFontPosTop();
    u8g2_ptr->setDrawColor(1);

    drawMechanicalBorders(renderer);

    // Draw current page sliding in
    drawPage(renderer, gs, _currentPage, static_cast<int>(_transitionOffsetX));

    // Draw previous page sliding out
    if (_transitionOffsetX != 0.0f) {
        int oldPageOffset = _transitionOffsetX > 0 ? _transitionOffsetX - SCREEN_WIDTH : _transitionOffsetX + SCREEN_WIDTH;
        drawPage(renderer, gs, _lastPage, oldPageOffset);
    }

    drawPaginationDots(renderer);
    u8g2_ptr->setFontPosBaseline();
}

void StatsScene::drawPage(Renderer& renderer, GameStats* gs, int pageIndex, int offsetX) {
    switch (pageIndex) {
        case 0: drawPage0(renderer, gs, offsetX); break;
        case 1: drawPage1(renderer, gs, offsetX); break;
        case 2: drawPage2(renderer, gs, offsetX); break;
    }
}

// ============================================================================
// PROCEDURAL DRAWING HELPERS
// ============================================================================

void StatsScene::drawMechanicalBorders(Renderer& renderer) {
    int w = renderer.getWidth();
    int h = renderer.getHeight();
    int rX = renderer.getXOffset();
    int rY = renderer.getYOffset();

    // Dotted lines top and bottom
    for (int x = 10; x < w - 10; x += 4) {
        u8g2_ptr->drawPixel(rX + x, rY + 1);
        u8g2_ptr->drawPixel(rX + x, rY + h - 2);
    }

    // Corner Rivets (2x2 boxes)
    u8g2_ptr->drawBox(rX + 2, rY + 2, 2, 2);
    u8g2_ptr->drawBox(rX + w - 4, rY + 2, 2, 2);
    u8g2_ptr->drawBox(rX + 2, rY + h - 4, 2, 2);
    u8g2_ptr->drawBox(rX + w - 4, rY + h - 4, 2, 2);

    // Procedural Rotating Gear in top middle
    drawRotatingGear(rX + w / 2, rY + 0, _gearRotationAngle);
}

void StatsScene::drawRotatingGear(int cx, int cy, float angle) {
    // FIX: Elevated magic number to identifiable constexpr definition
    constexpr int GEAR_RADIUS = 6;
    int radius = GEAR_RADIUS;
    u8g2_ptr->drawCircle(cx, cy, radius);
    
    int w = u8g2_ptr->getDisplayWidth();
    int h = u8g2_ptr->getDisplayHeight();

    constexpr float COS60 = 0.5f;
    constexpr float SIN60 = 0.86602540f;
    float c = TrigUtils::fastCos(angle);
    float s = TrigUtils::fastSin(angle);
    float rIn = static_cast<float>(radius);
    float rOut = static_cast<float>(radius + 2);

    for (int i = 0; i < 6; i++) {
        int x1 = cx + static_cast<int>(c * rIn);
        int y1 = cy + static_cast<int>(s * rIn);
        int x2 = cx + static_cast<int>(c * rOut);
        int y2 = cy + static_cast<int>(s * rOut);

        float nc = c * COS60 - s * SIN60;
        float ns = s * COS60 + c * SIN60;
        c = nc;
        s = ns;
        
        int cx1 = x1, cy1 = y1, cx2 = x2, cy2 = y2;
        // Clip to avoid vertical overflow artifacts
        if (Geometry::clipLine(cx1, cy1, cx2, cy2, 0, 0, w - 1, h - 1)) {
            u8g2_ptr->drawLine(cx1, cy1, cx2, cy2);
        }
        
        // Draw the second pixel width for the thick tooth
        cx1 = x1 + 1; cy1 = y1; cx2 = x2 + 1; cy2 = y2;
        if (Geometry::clipLine(cx1, cy1, cx2, cy2, 0, 0, w - 1, h - 1)) {
            u8g2_ptr->drawLine(cx1, cy1, cx2, cy2);
        }
    }

    // Hollow out the center of the gear
    u8g2_ptr->setDrawColor(0);
    u8g2_ptr->drawDisc(cx, cy, 3);
    u8g2_ptr->setDrawColor(1);
}

namespace {
    inline int floorDivPos(int num, int den) {
        return (num >= 0) ? (num / den) : -((-num + den - 1) / den);
    }

    inline int ceilDivPos(int num, int den) {
        return (num >= 0) ? ((num + den - 1) / den) : -((-num) / den);
    }

    inline void emitGaugeSpanClipped(int cx, int y, int spanL, int spanR,
                                     int dy, bool full, bool gtHalf, int32_t qx, int32_t qy) {
        if (spanL > spanR) return;
        if (full) {
            FastDraw::drawHLine(cx + spanL, y, (spanR - spanL) + 1, DrawMode::Solid);
            return;
        }

        auto clipHalfPlane2 = [&](int l, int r) {
            if (l > r) return;
            const int32_t rhs = static_cast<int32_t>(dy) * qx;
            if (qy > 0) {
                const int minX = ceilDivPos(rhs, qy);
                if (minX > l) l = minX;
            } else if (qy < 0) {
                const int maxX = floorDivPos(-rhs, -qy);
                if (maxX < r) r = maxX;
            } else if (rhs > 0) {
                return;
            }
            if (l <= r) {
                FastDraw::drawHLine(cx + l, y, (r - l) + 1, DrawMode::Solid);
            }
        };

        if (!gtHalf) {
            clipHalfPlane2(std::max(spanL, 0), spanR);
        } else {
            const int posL = std::max(spanL, 0);
            if (posL <= spanR) {
                FastDraw::drawHLine(cx + posL, y, (spanR - posL) + 1, DrawMode::Solid);
            }
            clipHalfPlane2(spanL, std::min(spanR, -1));
        }
    }
}

void StatsScene::drawCircularGauge(int cx, int cy, int radius, int value, int maxVal, const unsigned char* icon) {
    FastDraw::init(u8g2_ptr);

    // 1. Procedural Dashed Outer Track (12 dots via 30-degree incremental rotation: 2 trig calls total)
    const int outerRadius = radius + 3;
    constexpr float COS30 = 0.86602540f;
    constexpr float SIN30 = 0.5f;
    float trackC = TrigUtils::fastCos(_gearRotationAngle * 0.2f);
    float trackS = TrigUtils::fastSin(_gearRotationAngle * 0.2f);
    const float fOuterR = static_cast<float>(outerRadius);
    for (int i = 0; i < 12; ++i) {
        FastDraw::drawPixel(cx + static_cast<int>(trackC * fOuterR),
                            cy + static_cast<int>(trackS * fOuterR), DrawMode::Solid);
        const float nextC = trackC * COS30 - trackS * SIN30;
        const float nextS = trackS * COS30 + trackC * SIN30;
        trackC = nextC;
        trackS = nextS;
    }

    // 2. Thick Solid Arc via CircleLUT Annulus Spans + Q14 Half-Plane Wedge Clip
    if (value > 0 && maxVal > 0 && radius > 2) {
        float fillRatio = static_cast<float>(value) / static_cast<float>(maxVal);
        if (fillRatio > 1.0f) fillRatio = 1.0f;

        constexpr int32_t Q14_ONE = 16384;
        const bool full = (fillRatio >= 1.0f);
        const bool gtHalf = (fillRatio > 0.5f);
        int32_t qx = 0;
        int32_t qy = 0;
        if (!full) {
            const float endAngle = -HALF_PI_F + (fillRatio * TWO_PI_F);
            qx = static_cast<int32_t>(TrigUtils::fastCos(endAngle) * static_cast<float>(Q14_ONE));
            qy = static_cast<int32_t>(TrigUtils::fastSin(endAngle) * static_cast<float>(Q14_ONE));
        }

        const int rHole = radius - 3;
        const int fbH = FastDraw::getHeight();
        const bool useLut = (radius <= 16);
        for (int dy = -radius; dy <= radius; ++dy) {
            const int drawY = cy + dy;
            if (drawY < 0 || drawY >= fbH) continue;

            const int wOut = useLut
                ? CIRCLE_WIDTHS.widths[radius][dy + radius]
                : static_cast<int>(TrigUtils::fastSqrt(static_cast<float>(radius * radius - dy * dy)));
            if (abs(dy) > rHole) {
                emitGaugeSpanClipped(cx, drawY, -wOut, wOut, dy, full, gtHalf, qx, qy);
            } else {
                const int wHole = useLut
                    ? CIRCLE_WIDTHS.widths[rHole][dy + rHole]
                    : static_cast<int>(TrigUtils::fastSqrt(static_cast<float>(rHole * rHole - dy * dy)));
                emitGaugeSpanClipped(cx, drawY, -wOut, -wHole - 1, dy, full, gtHalf, qx, qy);
                emitGaugeSpanClipped(cx, drawY, wHole + 1, wOut, dy, full, gtHalf, qx, qy);
            }
        }
    }

    // 3. Inner ring
    u8g2_ptr->drawCircle(cx, cy, radius - 4);

    // 4. Draw Centered Icon
    if (icon) {
        u8g2_ptr->setBitmapMode(1);
        u8g2_ptr->drawXBM(cx - 6, cy - 6, 12, 12, icon);
        u8g2_ptr->setBitmapMode(0);
    }

    // 5. Draw numeric percentage below (fast integer conversion, no snprintf overhead)
    const int pct = (maxVal > 0) ? ((value * 100) / maxVal) : 0;
    char tmp[12];
    size_t n = 0;
    const bool neg = (pct < 0);
    unsigned int u = neg ? static_cast<unsigned int>(-pct) : static_cast<unsigned int>(pct);
    do {
        tmp[n++] = static_cast<char>('0' + (u % 10u));
        u /= 10u;
    } while (u > 0u);
    char pctBuf[14];
    size_t pos = 0;
    if (neg) pctBuf[pos++] = '-';
    while (n > 0) pctBuf[pos++] = tmp[--n];
    pctBuf[pos++] = '%';
    pctBuf[pos] = '\0';

    u8g2_ptr->setFont(FONT_SMALL);
    const int txtW = u8g2_ptr->getStrWidth(pctBuf);
    u8g2_ptr->drawStr(cx - (txtW / 2), cy + radius + 5, pctBuf); // Offset adjusted for setFontPosTop
}

void StatsScene::drawTextStat(int x, int y, const char* label, const char* value, const unsigned char* icon) {
    if (icon) {
        u8g2_ptr->setBitmapMode(1);
        u8g2_ptr->drawXBM(x, y - 2, 12, 12, icon);
        u8g2_ptr->setBitmapMode(0);
    }
    
    u8g2_ptr->setFont(FONT_SMALL);
    int textOffsetX = icon ? 16 : 0; 
    u8g2_ptr->drawStr(x + textOffsetX, y, label);
    u8g2_ptr->drawStr(x + textOffsetX, y + 8, value);
}

void StatsScene::drawPaginationDots(Renderer& renderer) {
    int dotSpacing = 8;
    int totalWidth = (MAX_PAGES - 1) * dotSpacing;
    int startX = renderer.getXOffset() + (renderer.getWidth() - totalWidth) / 2;
    int startY = renderer.getYOffset() + renderer.getHeight() - 4;

    for (int i = 0; i < MAX_PAGES; ++i) {
        if (i == _currentPage) {
            u8g2_ptr->drawBox(startX + (i * dotSpacing) - 2, startY - 2, 5, 5);
        } else {
            u8g2_ptr->drawFrame(startX + (i * dotSpacing) - 1, startY - 1, 3, 3);
        }
    }
}

// ============================================================================
// PAGE CONTENT RENDERING
// ============================================================================

void StatsScene::drawPage0(Renderer& renderer, GameStats* gs, int offsetX) {
    int rX = renderer.getXOffset() + offsetX;
    int rY = renderer.getYOffset();
    int w = renderer.getWidth();
    int h = renderer.getHeight();

    int gaugeY = rY + (h / 2) - 4;
    int gaugeRadius = h / 5;

    // Vitals: Health & Fatigue (Energy)
    drawCircularGauge(rX + w / 4, gaugeY, gaugeRadius, gs->health, GameStats::STAT_MAX_GENERAL, icon_heart_12x12);
    
    // Fatigue is 0 (Good) to STAT_MAX_GENERAL (Tired). Gauge shows "Energy" (max - Fatigue)
    int energy = GameStats::STAT_MAX_GENERAL - gs->fatigue;
    drawCircularGauge(rX + (w * 3) / 4, gaugeY, gaugeRadius, energy, GameStats::STAT_MAX_GENERAL, icon_energy_12x12);
}

void StatsScene::drawPage1(Renderer& renderer, GameStats* gs, int offsetX) {
    int rX = renderer.getXOffset() + offsetX;
    int rY = renderer.getYOffset();
    int w = renderer.getWidth();

    // Maintenance: Hunger & Cleanliness
    bool canHunger = _gameContext->characterManager && _gameContext->characterManager->currentLevelCanBeHungry();
    int hungerDisplay = canHunger ? (GameStats::STAT_MAX_GENERAL - gs->hunger) : GameStats::STAT_MAX_GENERAL; 
    drawCircularGauge(rX + w / 4, rY + 28, 12, hungerDisplay, GameStats::STAT_MAX_GENERAL, icon_food_12x12);

    int cleanDisplay = GameStats::STAT_MAX_GENERAL - gs->getModifiedDirty(); 
    drawCircularGauge(rX + (w * 3) / 4, rY + 28, 12, cleanDisplay, GameStats::STAT_MAX_GENERAL, icon_clean_12x12);
}

void StatsScene::drawPage2(Renderer& renderer, GameStats* gs, int offsetX) {
    int rX = renderer.getXOffset() + offsetX;
    int rY = renderer.getYOffset();
    int w = renderer.getWidth();
    
    // Data: Age, Weight, Sickness, Poop count
    char ageBuf[10]; snprintf(ageBuf, sizeof(ageBuf), "%lu", static_cast<unsigned long>(gs->age));
    // Uses the new Measuring Ruler icon for Age
    drawTextStat(rX + 10, rY + 16, "Age:", ageBuf, icon_ruler_12x12); 
    
    // Mass format handling (g or kg)
    char weightBuf[16]; 
    if (gs->weight >= 1000) {
        uint16_t tenths = static_cast<uint16_t>((gs->weight + 50u) / 100u);
        snprintf(weightBuf, sizeof(weightBuf), "%u.%u kg", static_cast<unsigned>(tenths / 10u), static_cast<unsigned>(tenths % 10u));
    } else {
        snprintf(weightBuf, sizeof(weightBuf), "%u g", gs->weight);
    }
    drawTextStat(rX + w / 2, rY + 16, "Mass:", weightBuf, icon_scale_12x12);

    // Decorative Line separator
    u8g2_ptr->drawHLine(rX + 10, rY + 34, w - 20);

    // Uses Medical Cross instead of Heart
    const char* sickStr = (_gameContext->characterManager && _gameContext->characterManager->isSicknessAvailable(gs->sickness))
        ? gs->getSicknessString()
        : loc(StringKey::STAT_FINE);
    drawTextStat(rX + 10, rY + 42, "Med:", sickStr, icon_cross_12x12);

    bool canPoop = _gameContext->characterManager && _gameContext->characterManager->currentLevelCanPoop();
    char poopBuf[10]; 
    if (canPoop) snprintf(poopBuf, sizeof(poopBuf), "%u/3", gs->poopCount);
    else snprintf(poopBuf, sizeof(poopBuf), "%s", loc(StringKey::STAT_NA));
    
    // Uses the new Poop Swirl icon
    drawTextStat(rX + w / 2, rY + 42, "Dirt:", poopBuf, icon_poop_12x12);
}
