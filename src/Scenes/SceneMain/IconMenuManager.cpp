#include "IconMenuManager.h" 
#include "IconInfo.h"        
#include "../../DebugUtils.h"
#include "../../Helper/AssetDrawer.h"
#include "../../Helper/GeneratedAssets.h" // <<< ADDED THIS

#include "Renderer.h"
#include "GameStats.h"
#include "../../Graphics.h" 
#include <U8g2lib.h>
#include <Arduino.h>
#include "SerialForwarder.h"

// Define our 8x8 UI icons properly (1bpp) so they don't use the massive 32x32 RLE action sprites
static const GraphicAssetData Asset_UI_Stats(icon_stats, 8, 8, ONE_BPP);
static const GraphicAssetData Asset_UI_Params(icon_parameters, 8, 8, ONE_BPP);
static const GraphicAssetData Asset_UI_Actions(icon_actions, 8, 8, ONE_BPP);
static const GraphicAssetData Asset_UI_Sleep(icon_placeholder_4, 8, 8, ONE_BPP);
static const GraphicAssetData Asset_UI_Dummy1(icon_placeholder_1, 8, 8, ONE_BPP);
static const GraphicAssetData Asset_UI_Dummy2(icon_placeholder_2, 8, 8, ONE_BPP);

extern SerialForwarder* forwardedSerial_ptr; 

IconMenuManager::IconMenuManager() :
    _renderer(nullptr),
    _gameStats(nullptr),
    _selectedRow(ROW_NONE),
    _selectedIconIndex(-1),
    _selectionTimeoutCounter(0)
{}

IconMenuManager::IconMenuManager(Renderer& renderer, const GameStats& stats) :
    IconMenuManager()
{
    init(renderer, stats);
}

void IconMenuManager::init(Renderer& renderer, const GameStats& stats) {
    _renderer = &renderer;
    _gameStats = &stats;
}

void IconMenuManager::setupLayout() {
    if (!_renderer || !_gameStats) return;
    int screenWidth = _renderer->getWidth();

    debugPrintf(DebugFeature::SCENES, "IconMenuManager: Setting up layout for age %u...\r\n", _gameStats->age);
    _topIconCount = 0;
    _bottomIconCount = 0;

    const int iconRelativeY = ICON_SPACING; 

    IconAction statsAction = IconAction::GOTO_STATS;
    IconAction paramsAction = IconAction::GOTO_PARAMS;
    IconAction actionsAction = IconAction::GOTO_ACTION_MENU;
    IconAction sleepAction = IconAction::ACTION_SLEEP; 
    IconAction action1 = IconAction::ACTION_ICON1;
    IconAction action2 = IconAction::ACTION_ICON2;
    IconAction action3 = IconAction::ACTION_ICON3;
    IconAction action5 = IconAction::ACTION_ICON5;
    IconAction action6 = IconAction::ACTION_ICON6;

    if (_gameStats->age == 0) {
        _topIcons[_topIconCount++] = IconInfo(&Asset_UI_Stats, statsAction, ICON_SPACING, iconRelativeY);
        _topIcons[_topIconCount++] = IconInfo(&Asset_UI_Params, paramsAction, screenWidth - ICON_WIDTH - ICON_SPACING, iconRelativeY);
        _bottomIcons[_bottomIconCount++] = IconInfo(&Asset_UI_Actions, actionsAction, ICON_SPACING, iconRelativeY);
        int sleepIconX = ICON_SPACING + ICON_WIDTH + ICON_SPACING;
        _bottomIcons[_bottomIconCount++] = IconInfo(&Asset_UI_Sleep, sleepAction, sleepIconX, iconRelativeY);
    } else {
        std::array<IconInfo, MAX_ICONS_PER_ROW> tempTop{};
        std::array<IconInfo, MAX_ICONS_PER_ROW> tempBottom{};
        uint8_t tempTopCount = 0;
        uint8_t tempBottomCount = 0;

        tempTop[tempTopCount++] = IconInfo(&Asset_UI_Actions, action1);
        tempTop[tempTopCount++] = IconInfo(&Asset_UI_Params, action2);
        tempTop[tempTopCount++] = IconInfo(&Asset_UI_Sleep, action3);
        tempBottom[tempBottomCount++] = IconInfo(&Asset_UI_Stats, statsAction);
        tempBottom[tempBottomCount++] = IconInfo(&Asset_UI_Params, paramsAction);
        tempBottom[tempBottomCount++] = IconInfo(&Asset_UI_Sleep, sleepAction);
        if (_gameStats->age != 1) { // Age 2+
            tempBottom[tempBottomCount++] = IconInfo(&Asset_UI_Dummy1, action5);
            tempBottom[tempBottomCount++] = IconInfo(&Asset_UI_Dummy2, action6);
        }

        auto layoutRow = [&](const std::array<IconInfo, MAX_ICONS_PER_ROW>& src, uint8_t srcCount,
                             std::array<IconInfo, MAX_ICONS_PER_ROW>& dst, uint8_t& dstCount) {
            if (srcCount == 0) return;
            int totalWidth = srcCount * ICON_WIDTH + (srcCount - 1) * ICON_SPACING;
            int currentX = (screenWidth - totalWidth) / 2;
            for (uint8_t i = 0; i < srcCount; ++i) {
                dst[dstCount++] = IconInfo(src[i].asset, src[i].action, currentX, iconRelativeY);
                currentX += ICON_WIDTH + ICON_SPACING;
            }
        };
        layoutRow(tempTop, tempTopCount, _topIcons, _topIconCount);
        layoutRow(tempBottom, tempBottomCount, _bottomIcons, _bottomIconCount);
    }
    selectDefaultIcon();
}

void IconMenuManager::resetSelection() { 
    selectDefaultIcon();
    resetSelectionTimeout();
}

void IconMenuManager::update() { 
    if (_selectedRow != ROW_NONE) {
        _selectionTimeoutCounter++;
        if (_selectionTimeoutCounter >= SELECTION_TIMEOUT_TICKS) {
            _selectedRow = ROW_NONE;
            _selectedIconIndex = -1;
            _selectionTimeoutCounter = 0;
            debugPrint(DebugFeature::SCENES, "IconMenuManager: Selection timed out.");
        }
    }
}

void IconMenuManager::drawRow(MenuRowType rowType, int menuBaseScreenY) {
    if (!_renderer) return;
    std::span<const IconInfo> iconsToDraw;
    if (rowType == ROW_TOP) {
        iconsToDraw = std::span<const IconInfo>(_topIcons.data(), _topIconCount);
    } else if (rowType == ROW_BOTTOM) {
        iconsToDraw = std::span<const IconInfo>(_bottomIcons.data(), _bottomIconCount);
    } else {
        return; 
    }

    for (const auto& icon : iconsToDraw) {
        if (icon.asset) {
            // Subtract getYOffset() to prevent double Y-offset application in AssetDrawer
            int relativeMenuY = menuBaseScreenY - _renderer->getYOffset();
            AssetDrawer::draw(*_renderer, icon.x, relativeMenuY + icon.y, *icon.asset);
        }
    }

    if (_selectedRow == rowType && _selectedIconIndex >= 0 && _selectedIconIndex < static_cast<int>(iconsToDraw.size())) {
        drawSelectionBoxForIcon(iconsToDraw[_selectedIconIndex], menuBaseScreenY);
    }
}


IconAction IconMenuManager::handleInput(MenuInputKey key) { 
    IconAction triggeredAction = IconAction::NONE;
    if (_topIconCount == 0 && _bottomIconCount == 0) { _selectedRow = ROW_NONE; _selectedIconIndex = -1; return IconAction::NONE; }
    
    bool selectionJustActivated = (_selectedRow == ROW_NONE);
    if (selectionJustActivated && (key == MenuInputKey::LEFT || key == MenuInputKey::RIGHT || key == MenuInputKey::SELECT)) {
        selectDefaultIcon(); 
         debugPrintf(DebugFeature::SCENES, "IconMenuManager: Input activated menu. Row: %d, Idx: %d\r\n", _selectedRow, _selectedIconIndex);
    } else if (_selectedRow != ROW_NONE) { 
        switch (key) {
            case MenuInputKey::LEFT:
                if (_selectedRow == ROW_TOP) { 
                    if (_selectedIconIndex > 0) { _selectedIconIndex--; } 
                    else if (_bottomIconCount > 0) { _selectedRow = ROW_BOTTOM; _selectedIconIndex = _bottomIconCount - 1; }
                    else { _selectedIconIndex = (_topIconCount == 0) ? -1 : _topIconCount - 1; }
                } else { 
                    if (_selectedIconIndex > 0) { _selectedIconIndex--; } 
                    else if (_topIconCount > 0) { _selectedRow = ROW_TOP; _selectedIconIndex = _topIconCount - 1; }
                    else { _selectedIconIndex = (_bottomIconCount == 0) ? -1 : _bottomIconCount - 1; }
                }
                break;
            case MenuInputKey::RIGHT:
                if (_selectedRow == ROW_TOP) {
                    if (_topIconCount > 0 && _selectedIconIndex < static_cast<int>(_topIconCount) - 1) { _selectedIconIndex++; }
                    else if (_bottomIconCount > 0) { _selectedRow = ROW_BOTTOM; _selectedIconIndex = 0; }
                    else { _selectedIconIndex = 0; }
                } else {
                    if (_bottomIconCount > 0 && _selectedIconIndex < static_cast<int>(_bottomIconCount) - 1) { _selectedIconIndex++; }
                    else if (_topIconCount > 0) { _selectedRow = ROW_TOP; _selectedIconIndex = 0; }
                    else { _selectedIconIndex = 0; }
                }
                break;
            case MenuInputKey::SELECT: {
                    const IconInfo* selectedIcon = nullptr;
                    if (_selectedRow == ROW_TOP && _selectedIconIndex >= 0 && _selectedIconIndex < static_cast<int>(_topIconCount)) {
                        selectedIcon = &_topIcons[_selectedIconIndex];
                    } else if (_selectedRow == ROW_BOTTOM && _selectedIconIndex >= 0 && _selectedIconIndex < static_cast<int>(_bottomIconCount)) {
                        selectedIcon = &_bottomIcons[_selectedIconIndex];
                    }
                    if (selectedIcon) { 
                        triggeredAction = selectedIcon->action; 
                        debugPrintf(DebugFeature::SCENES, "IconMenuManager: Icon selected, returning action %d\r\n", (int)triggeredAction); 
                    } else { 
                        debugPrintf(DebugFeature::SCENES, "IconMenuManager: Select pressed but no valid icon selected (Row: %d, Idx: %d).\r\n", _selectedRow, _selectedIconIndex); 
                        triggeredAction = IconAction::NONE; 
                    }
                } break;
        }
    }
    if (_selectedRow != ROW_NONE) { 
      resetSelectionTimeout();
    }
    return triggeredAction;
}

void IconMenuManager::drawSelectionBoxForIcon(const IconInfo& icon, int menuBaseScreenY) { 
    if (!_renderer) return;
    int iconScreenX = icon.x;
    int iconScreenY = menuBaseScreenY + icon.y; 

    if (iconScreenX != -1 && iconScreenY != -1) { 
        int selectorX = iconScreenX - (SELECTOR_SIZE - ICON_WIDTH) / 2; 
        int selectorY = iconScreenY - (SELECTOR_SIZE - ICON_HEIGHT) / 2; 
        _renderer->drawRectangle(selectorX, selectorY, SELECTOR_SIZE, SELECTOR_SIZE); 
    }
}

void IconMenuManager::resetSelectionTimeout() { 
    _selectionTimeoutCounter = 0;
}

void IconMenuManager::selectDefaultIcon() { 
    if (_topIconCount > 0) { _selectedRow = ROW_TOP; _selectedIconIndex = 0; }
    else if (_bottomIconCount > 0) { _selectedRow = ROW_BOTTOM; _selectedIconIndex = 0; }
    else { _selectedRow = ROW_NONE; _selectedIconIndex = -1; }
}