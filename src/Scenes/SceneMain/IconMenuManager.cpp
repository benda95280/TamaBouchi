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
#include <vector> 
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
    _topIcons.clear();
    _bottomIcons.clear();

    const int iconRelativeY = ICON_SPACING; 

    IconAction statsAction = IconAction::GOTO_STATS;
    IconAction paramsAction = IconAction::GOTO_PARAMS;
    IconAction actionsAction = IconAction::GOTO_ACTION_MENU;
    IconAction sleepAction = IconAction::ACTION_SLEEP; 
    IconAction action1 = IconAction::ACTION_ICON1;
    IconAction action2 = IconAction::ACTION_ICON2;
    IconAction action3 = IconAction::ACTION_ICON3;
    IconAction action4 = IconAction::ACTION_ICON4;
    IconAction action5 = IconAction::ACTION_ICON5;
    IconAction action6 = IconAction::ACTION_ICON6;


    if (_gameStats->age == 0) {
        _topIcons.push_back(IconInfo(&Asset_UI_Stats, statsAction, ICON_SPACING, iconRelativeY));
        _topIcons.push_back(IconInfo(&Asset_UI_Params, paramsAction, screenWidth - ICON_WIDTH - ICON_SPACING, iconRelativeY));
        _bottomIcons.push_back(IconInfo(&Asset_UI_Actions, actionsAction, ICON_SPACING, iconRelativeY));
        int sleepIconX = ICON_SPACING + ICON_WIDTH + ICON_SPACING;
        _bottomIcons.push_back(IconInfo(&Asset_UI_Sleep, sleepAction, sleepIconX, iconRelativeY));

    } else {
        std::vector<IconInfo> tempTop;
        std::vector<IconInfo> tempBottom;

        if (_gameStats->age == 1) {
            tempTop.push_back(IconInfo(&Asset_UI_Actions, action1));
            tempTop.push_back(IconInfo(&Asset_UI_Params, action2));
            tempTop.push_back(IconInfo(&Asset_UI_Sleep, action3));
            tempBottom.push_back(IconInfo(&Asset_UI_Stats, statsAction));
            tempBottom.push_back(IconInfo(&Asset_UI_Params, paramsAction));
            tempBottom.push_back(IconInfo(&Asset_UI_Sleep, sleepAction)); 
        } else { // Age 2+
            tempTop.push_back(IconInfo(&Asset_UI_Actions, action1));
            tempTop.push_back(IconInfo(&Asset_UI_Params, action2));
            tempTop.push_back(IconInfo(&Asset_UI_Sleep, action3));
            tempBottom.push_back(IconInfo(&Asset_UI_Stats, statsAction));
            tempBottom.push_back(IconInfo(&Asset_UI_Params, paramsAction));
            tempBottom.push_back(IconInfo(&Asset_UI_Sleep, sleepAction)); 
            tempBottom.push_back(IconInfo(&Asset_UI_Dummy1, action5));
            tempBottom.push_back(IconInfo(&Asset_UI_Dummy2, action6));
        }

        if (!tempTop.empty()) {
            int totalTopWidth = tempTop.size() * ICON_WIDTH + (tempTop.size() - 1) * ICON_SPACING;
            int startTopX = (screenWidth - totalTopWidth) / 2;
            int currentTopX = startTopX;
            for (const auto& icon : tempTop) {
                _topIcons.push_back(IconInfo(icon.asset, icon.action, currentTopX, iconRelativeY));
                currentTopX += ICON_WIDTH + ICON_SPACING;
            }
        }

        if (!tempBottom.empty()) {
             int totalBottomWidth = tempBottom.size() * ICON_WIDTH + (tempBottom.size() - 1) * ICON_SPACING;
             int startBottomX = (screenWidth - totalBottomWidth) / 2;
             int currentBottomX = startBottomX;
             for (const auto& icon : tempBottom) {
                 _bottomIcons.push_back(IconInfo(icon.asset, icon.action, currentBottomX, iconRelativeY));
                 currentBottomX += ICON_WIDTH + ICON_SPACING;
             }
        }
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
    const std::vector<IconInfo>* iconsToDraw = nullptr;
    if (rowType == ROW_TOP) {
        iconsToDraw = &_topIcons;
    } else if (rowType == ROW_BOTTOM) {
        iconsToDraw = &_bottomIcons;
    } else {
        return; 
    }

    if (!iconsToDraw) return;

    for (const auto& icon : *iconsToDraw) {
        if (icon.asset) {
            // Subtract getYOffset() to prevent double Y-offset application in AssetDrawer
            int relativeMenuY = menuBaseScreenY - _renderer->getYOffset();
            AssetDrawer::draw(*_renderer, icon.x, relativeMenuY + icon.y, *icon.asset);
        }
    }

    if (_selectedRow == rowType && _selectedIconIndex >=0 && _selectedIconIndex < (int)iconsToDraw->size()) {
        drawSelectionBoxForIcon((*iconsToDraw)[_selectedIconIndex], menuBaseScreenY);
    }
}


IconAction IconMenuManager::handleInput(MenuInputKey key) { 
    IconAction triggeredAction = IconAction::NONE;
    if (_topIcons.empty() && _bottomIcons.empty()) { _selectedRow = ROW_NONE; _selectedIconIndex = -1; return IconAction::NONE; }
    
    bool selectionJustActivated = (_selectedRow == ROW_NONE);
    if (selectionJustActivated && (key == MenuInputKey::LEFT || key == MenuInputKey::RIGHT || key == MenuInputKey::SELECT)) {
        selectDefaultIcon(); 
         debugPrintf(DebugFeature::SCENES, "IconMenuManager: Input activated menu. Row: %d, Idx: %d\r\n", _selectedRow, _selectedIconIndex);
    } else if (_selectedRow != ROW_NONE) { 
        switch (key) {
            case MenuInputKey::LEFT:
                if (_selectedRow == ROW_TOP) { 
                    if (_selectedIconIndex > 0) { _selectedIconIndex--; } 
                    else { 
                        if (!_bottomIcons.empty()) { _selectedRow = ROW_BOTTOM; _selectedIconIndex = _bottomIcons.size() - 1; } 
                        else { _selectedIconIndex = _topIcons.empty() ? -1 : _topIcons.size() - 1; } 
                    }
                } else { 
                    if (_selectedIconIndex > 0) { _selectedIconIndex--; } 
                    else { 
                        if (!_topIcons.empty()) { _selectedRow = ROW_TOP; _selectedIconIndex = _topIcons.size() - 1; } 
                        else { _selectedIconIndex = _bottomIcons.empty() ? -1 : _bottomIcons.size() - 1; } 
                    }
                }
                break;
            case MenuInputKey::RIGHT:
                 if (_selectedRow == ROW_TOP) { 
                     const std::vector<IconInfo>& currentIcons = _topIcons; 
                     if (!currentIcons.empty() && _selectedIconIndex < (int)currentIcons.size() - 1) { _selectedIconIndex++; } 
                     else { 
                         if (!_bottomIcons.empty()) { _selectedRow = ROW_BOTTOM; _selectedIconIndex = 0; } 
                         else { _selectedIconIndex = 0; } 
                     }
                 } else { 
                     const std::vector<IconInfo>& currentIcons = _bottomIcons; 
                     if (!currentIcons.empty() && _selectedIconIndex < (int)currentIcons.size() - 1) { _selectedIconIndex++; } 
                     else { 
                         if (!_topIcons.empty()) { _selectedRow = ROW_TOP; _selectedIconIndex = 0; } 
                         else { _selectedIconIndex = 0; } 
                     }
                 }
                break;
            case MenuInputKey::SELECT: {
                    const std::vector<IconInfo>* currentIconsPtr = nullptr;
                    if (_selectedRow == ROW_TOP && !_topIcons.empty() && _selectedIconIndex >= 0 && _selectedIconIndex < (int)_topIcons.size()) { 
                        currentIconsPtr = &_topIcons; 
                    } else if (_selectedRow == ROW_BOTTOM && !_bottomIcons.empty() && _selectedIconIndex >= 0 && _selectedIconIndex < (int)_bottomIcons.size()) { 
                        currentIconsPtr = &_bottomIcons; 
                    }
                    if (currentIconsPtr) { 
                        const auto& icon = (*currentIconsPtr)[_selectedIconIndex]; 
                        triggeredAction = icon.action; 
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
    if (!_topIcons.empty()) { _selectedRow = ROW_TOP; _selectedIconIndex = 0; }
    else if (!_bottomIcons.empty()) { _selectedRow = ROW_BOTTOM; _selectedIconIndex = 0; }
    else { _selectedRow = ROW_NONE; _selectedIconIndex = -1; }
}