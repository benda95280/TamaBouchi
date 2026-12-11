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
    _autoCreateDialog = false;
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
        _transitionOffsetX += (0.0f - _transitionOffsetX) * (deltaTime / 1000.0f) * 12.0f;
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

    for (int i = 0; i < 6; i++) {
        float toothAngle = angle + (i * (PI_F / 3.0f));
        int x1 = cx + TrigUtils::fastCos(toothAngle) * radius;
        int y1 = cy + TrigUtils::fastSin(toothAngle) * radius;
        int x2 = cx + TrigUtils::fastCos(toothAngle) * (radius + 2);
        int y2 = cy + TrigUtils::fastSin(toothAngle) * (radius + 2);
        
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

void StatsScene::drawCircularGauge(int cx, int cy, int radius, int value, int maxVal, const unsigned char* icon) {
    // 1. Procedural Dashed Outer Track
    int outerRadius = radius + 3;
    for (int i = 0; i < 12; i++) {
        float a = (i / 12.0f) * 2 * PI_F + (_gearRotationAngle * 0.2f);
        int x = cx + TrigUtils::fastCos(a) * outerRadius;
        int y = cy + TrigUtils::fastSin(a) * outerRadius;
        u8g2_ptr->drawPixel(x, y);
    }

    // 2. Thick Solid Arc for Value (Safe Pixel Approach)
    // Avoids U8g2 drawLine bug which causes random vertical artifact lines!
    if (value > 0) {
        float fillRatio = (float)value / (float)maxVal;
        if (fillRatio > 1.0f) fillRatio = 1.0f;
        
        float startAngle = -PI_F / 2.0f; // 12 o'clock
        float endAngle = startAngle + (fillRatio * 2.0f * PI_F);

        float step = 1.0f / (float)radius;
        for (float a = startAngle; a <= endAngle; a += step) {
            float c = TrigUtils::fastCos(a);
            float s = TrigUtils::fastSin(a);
            u8g2_ptr->drawLine(cx + c * (radius - 2), cy + s * (radius - 2),
                               cx + c * radius,       cy + s * radius);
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

    // 5. Draw numeric percentage below
    char pctBuf[8];
    snprintf(pctBuf, sizeof(pctBuf), "%d%%", (value * 100) / maxVal);
    u8g2_ptr->setFont(FONT_SMALL);
    int txtW = u8g2_ptr->getStrWidth(pctBuf);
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
    drawCircularGauge(rX + w / 4, gaugeY, gaugeRadius, gs->health, 100, icon_heart_12x12);
    
    // Fatigue is 0 (Good) to 100 (Tired). Gauge shows "Energy" (100 - Fatigue)
    int energy = 100 - gs->fatigue;
    drawCircularGauge(rX + (w * 3) / 4, gaugeY, gaugeRadius, energy, 100, icon_energy_12x12);
}

void StatsScene::drawPage1(Renderer& renderer, GameStats* gs, int offsetX) {
    int rX = renderer.getXOffset() + offsetX;
    int rY = renderer.getYOffset();
    int w = renderer.getWidth();

    // Maintenance: Hunger & Cleanliness
    bool canHunger = _gameContext->characterManager && _gameContext->characterManager->currentLevelCanBeHungry();
    int hungerDisplay = canHunger ? (100 - gs->hunger) : 100; 
    drawCircularGauge(rX + w / 4, rY + 28, 12, hungerDisplay, 100, icon_food_12x12);

    int cleanDisplay = 100 - gs->getModifiedDirty(); 
    drawCircularGauge(rX + (w * 3) / 4, rY + 28, 12, cleanDisplay, 100, icon_clean_12x12);
}

void StatsScene::drawPage2(Renderer& renderer, GameStats* gs, int offsetX) {
    int rX = renderer.getXOffset() + offsetX;
    int rY = renderer.getYOffset();
    int w = renderer.getWidth();
    
    // Data: Age, Weight, Sickness, Poop count
    char ageBuf[10]; snprintf(ageBuf, sizeof(ageBuf), "%u", gs->age);
    // Uses the new Measuring Ruler icon for Age
    drawTextStat(rX + 10, rY + 16, "Age:", ageBuf, icon_ruler_12x12); 
    
    // Mass format handling (g or kg)
    char weightBuf[16]; 
    if (gs->weight >= 1000) {
        snprintf(weightBuf, sizeof(weightBuf), "%.1f kg", gs->weight / 1000.0f);
    } else {
        snprintf(weightBuf, sizeof(weightBuf), "%u g", gs->weight);
    }
    drawTextStat(rX + w / 2, rY + 16, "Mass:", weightBuf, icon_scale_12x12);

    // Decorative Line separator
    u8g2_ptr->drawHLine(rX + 10, rY + 34, w - 20);

    // Uses Medical Cross instead of Heart
    const char* sickStr = (_gameContext->characterManager->isSicknessAvailable(gs->sickness)) ? gs->getSicknessString() : "Fine";
    drawTextStat(rX + 10, rY + 42, "Med:", sickStr, icon_cross_12x12);

    bool canPoop = _gameContext->characterManager && _gameContext->characterManager->currentLevelCanPoop();
    char poopBuf[10]; 
    if (canPoop) snprintf(poopBuf, sizeof(poopBuf), "%u/3", gs->poopCount);
    else snprintf(poopBuf, sizeof(poopBuf), "N/A");
    
    // Uses the new Poop Swirl icon
    drawTextStat(rX + w / 2, rY + 42, "Dirt:", poopBuf, icon_poop_12x12);
}
