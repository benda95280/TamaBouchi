#include "SceneAction.h"
#include "GlobalMappings.h"
#include "SceneManager.h"
#include "InputManager.h"
#include "Renderer.h"
#include <SerialForwarder.h>
#include <U8g2lib.h>
#include "ActionGraphics.h"
#include "GameStats.h"
#include "Localization.h"
#include <algorithm>
#include <cstring>
#include "Animator.h"
#include "../../DialogBox/DialogBox.h"
#include "../../DebugUtils.h"
#include "DialogKeys.h"
#include "../../System/GameContext.h"
#include "../../Helper/AssetDrawer.h"
#include "../../Helper/GeneratedAssets.h"


SceneAction::SceneAction() : _currentContext(ActionMenuContext::MAIN),
                             _selectedCol(0),
                             _selectedRow(0),
                             _hoveredItemNameKey(StringKey::ACTION_CLEANING),
                             _pendingAction(GridAction::NONE),
                             _animatingIconIndex(-1)
{
}

SceneAction::~SceneAction()
{
    debugPrint(DebugFeature::SCENES, "SceneAction destructor called.");
}

void SceneAction::onSceneInit()
{
    debugPrint(DebugFeature::SCENES, "SceneAction::onSceneInit");
    if (_gameContext && _gameContext->renderer) {
        _clickAnimation.init(*_gameContext->renderer);
    }
}

void SceneAction::registerSceneInputs()
{
    registerInput(EDGE_Button::LEFT, EDGE_Event::CLICK, [this]() { onNavLeft(); }, DLG_KEY_UP);
    registerInput(EDGE_Button::RIGHT, EDGE_Event::CLICK, [this]() { onNavRight(); }, DLG_KEY_DOWN);
    registerInput(EDGE_Button::OK, EDGE_Event::CLICK, [this]() { onSelect(); }, DLG_KEY_OK);
    registerInput(EDGE_Button::OK, EDGE_Event::LONG_PRESS, [this]() { onLongPressExit(); }, DLG_KEY_CANCEL);
}

void SceneAction::onSceneEnter()
{
    debugPrint(DebugFeature::SCENES, "SceneAction::onSceneEnter");
    _currentContext = ActionMenuContext::MAIN;
    setupGridForContext(_currentContext);
    _selectedCol = 0;
    _selectedRow = 0;
    updateHoveredItemName();
    _pendingAction = GridAction::NONE;
    _animatingIconIndex = -1;
    _clickAnimation.reset();
}

void SceneAction::onSceneExit()
{
    debugPrint(DebugFeature::SCENES, "SceneAction::onSceneExit");
    _currentContext = ActionMenuContext::MAIN;
    _pendingAction = GridAction::NONE;
    _animatingIconIndex = -1;
    _clickAnimation.reset();
}

void SceneAction::onSceneUpdate(unsigned long deltaTime)
{
    unsigned long currentTime = millis();

    if (getDialogBox() && getDialogBox()->isActive())
    {
        getDialogBox()->update(currentTime);
    }

    if (_clickAnimation.isAnimating())
    {
        bool stillAnimating = _clickAnimation.update();
        if (!stillAnimating)
        {
            debugPrintf(DebugFeature::SCENES, "Click animation finished for action %d\r\n", (int)_pendingAction);
            GridAction completedAction = _pendingAction;
            _pendingAction = GridAction::NONE;
            _clickAnimation.reset();
            _animatingIconIndex = -1;

            if (completedAction == GridAction::GOTO_CLEANING_MENU)
            {
                _currentContext = ActionMenuContext::CLEANING;
                setupGridForContext(_currentContext);
                _selectedCol = 0;
                _selectedRow = 0;
                updateHoveredItemName();
            }
            else if (completedAction == GridAction::GOTO_MEDICINE_MENU)
            {
                _currentContext = ActionMenuContext::MEDICINE;
                setupGridForContext(_currentContext);
                _selectedCol = 0;
                _selectedRow = 0;
                updateHoveredItemName();
            }
            else if (completedAction == GridAction::BACK_TO_MAIN)
            {
                _currentContext = ActionMenuContext::MAIN;
                setupGridForContext(_currentContext);
                _selectedCol = 0;
                _selectedRow = 0;
                updateHoveredItemName();
            }
            else if (completedAction != GridAction::NONE)
            {
                performGridAction(completedAction);
            }

            updateHoveredItemName();
        }
    }
}

void SceneAction::onSceneDraw(Renderer &renderer)
{ 
    drawGrid(renderer);
    if (_clickAnimation.isAnimating())
    {
        _clickAnimation.draw();
    }
    else
    {
        drawSelector(renderer);
    }
    drawHoverText(renderer);
    if (getDialogBox() && getDialogBox()->isActive())
    {
        getDialogBox()->draw();
    }
}

void SceneAction::setupGridForContext(ActionMenuContext context)
{
    for (int i = 0; i < GRID_TOTAL_ICONS; ++i)
    {
        _gridItems[i] = ActionGridItem(nullptr, GridAction::NONE);
    }
    switch (context)
    {
    case ActionMenuContext::MAIN:
        _gridItems[0] = {&Asset_Icon_Brosse, GridAction::GOTO_CLEANING_MENU};
        _gridItems[1] = {&Asset_Icon_Medicine, GridAction::GOTO_MEDICINE_MENU};
        _gridItems[2] = {&Asset_Icon_Feed, GridAction::FEEDING};
        _gridItems[3] = {&Asset_Icon_Play, GridAction::GOTO_PLAY_MENU};
        _gridItems[4] = {&Asset_Icon_Sleep, GridAction::SLEEP};
        _gridItems[5] = {&Asset_Icon_Unknown, GridAction::PLACEHOLDER_5};
        _gridItems[6] = {&Asset_Icon_Unknown, GridAction::PLACEHOLDER_6};
        _gridItems[7] = {&Asset_Icon_Unknown, GridAction::PLACEHOLDER_7};
        break;
    case ActionMenuContext::CLEANING:
        _gridItems[0] = {&Asset_Clean_Douche, GridAction::CLEANING_DOUCHE};
        _gridItems[1] = {&Asset_Clean_Toilet, GridAction::CLEANING_TOILET};
        _gridItems[2] = {&Asset_Clean_Brosse, GridAction::CLEANING_BROSSE};
        _gridItems[3] = {&Asset_Clean_Papier, GridAction::CLEANING_PAPIER};
        _gridItems[4] = {&Asset_Clean_Dentifrice, GridAction::CLEANING_DENTIFRICE};
        _gridItems[5] = {&Asset_Clean_Serviette, GridAction::CLEANING_SERVIETTE};
        _gridItems[7] = {&Asset_Icon_Return, GridAction::BACK_TO_MAIN};
        break;
    case ActionMenuContext::MEDICINE:
        _gridItems[0] = {&Asset_Med_Fiole, GridAction::MEDICINE_FIOLE};
        _gridItems[1] = {&Asset_Med_Seringue, GridAction::MEDICINE_SERINGUE};
        _gridItems[2] = {&Asset_Med_Pansement, GridAction::MEDICINE_PANSEMENT};
        _gridItems[3] = {&Asset_Med_Bandage, GridAction::MEDICINE_BANDAGE};
        _gridItems[4] = {&Asset_Med_Gelule, GridAction::MEDICINE_GELULE};
        _gridItems[5] = {&Asset_Med_Thermometre, GridAction::MEDICINE_THERMOMETRE};
        _gridItems[7] = {&Asset_Icon_Return, GridAction::BACK_TO_MAIN};
        break;
    }
    updateHoveredItemName();
}

void SceneAction::moveSelection(int colDelta, int rowDelta) {
    if (_clickAnimation.isAnimating()) return;

    // FIX: Add early-out validation to prevent processor lockup if grid fails to populate
    bool hasActiveItem = false;
    for(int i=0; i<GRID_TOTAL_ICONS; i++) { if(_gridItems[i].action != GridAction::NONE) { hasActiveItem = true; break; } }
    if(!hasActiveItem) return;

    int attempts = 0;
    do {
        _selectedCol += colDelta;
        _selectedRow += rowDelta;
        
        if (_selectedCol >= GRID_COLS) { _selectedCol = 0; _selectedRow++; }
        else if (_selectedCol < 0) { _selectedCol = GRID_COLS - 1; _selectedRow--; }
        
        if (_selectedRow >= GRID_ROWS) _selectedRow = 0;
        else if (_selectedRow < 0) _selectedRow = GRID_ROWS - 1;
        
        attempts++;
    } while (_gridItems[_selectedRow * GRID_COLS + _selectedCol].action == GridAction::NONE && attempts < GRID_TOTAL_ICONS);
    updateHoveredItemName();
}

void SceneAction::onNavLeft() { moveSelection(-1, 0); }
void SceneAction::onNavRight() { moveSelection(1, 0); }
void SceneAction::onNavUp() { moveSelection(0, -1); }
void SceneAction::onNavDown() { moveSelection(0, 1); }

void SceneAction::onSelect()
{
    if (_clickAnimation.isAnimating())
        return;

    int selectedIndex = _selectedRow * GRID_COLS + _selectedCol;
    if (selectedIndex < 0 || selectedIndex >= GRID_TOTAL_ICONS)
        return;
    ActionGridItem &selectedItem = _gridItems[selectedIndex];
    if (selectedItem.action == GridAction::NONE || selectedItem.asset == nullptr || !selectedItem.asset->isValid())
        return;
    debugPrintf(DebugFeature::SCENES, "Action Selected: Row=%d, Col=%d -> Action=%d\r\n", _selectedRow, _selectedCol, (int)selectedItem.action);
    _pendingAction = selectedItem.action;
    _animatingIconIndex = selectedIndex;
    int iconX = _selectedCol * GRID_ICON_WIDTH;
    int iconY = _selectedRow * GRID_ICON_HEIGHT;
    const unsigned long ANIM_DURATION_MS = 80;
    const float START_SCALE = 1.0f;
    const float END_SCALE = 1.2f;

    if (_gameContext && _gameContext->renderer)
    { 
        _clickAnimation.start(selectedItem.asset, iconX, iconY, START_SCALE, END_SCALE, ANIM_DURATION_MS, 1, true);
        debugPrintf(DebugFeature::SCENES, "Starting SCALE click animation for action %d at index %d\r\n", (int)_pendingAction, _animatingIconIndex);
    }
    else
    {
        debugPrint(DebugFeature::SCENES, "Error: GameContext or Renderer null, cannot create click animation. Performing action directly.");
        if (_pendingAction == GridAction::GOTO_CLEANING_MENU)
        {
            _currentContext = ActionMenuContext::CLEANING;
            setupGridForContext(_currentContext);
            _selectedCol = 0;
            _selectedRow = 0;
            updateHoveredItemName();
        }
        else if (_pendingAction == GridAction::GOTO_MEDICINE_MENU)
        {
            _currentContext = ActionMenuContext::MEDICINE;
            setupGridForContext(_currentContext);
            _selectedCol = 0;
            _selectedRow = 0;
            updateHoveredItemName();
        }
        else if (_pendingAction == GridAction::BACK_TO_MAIN)
        {
            _currentContext = ActionMenuContext::MAIN;
            setupGridForContext(_currentContext);
            _selectedCol = 0;
            _selectedRow = 0;
            updateHoveredItemName();
        }
        else if (_pendingAction != GridAction::NONE)
        {
            performGridAction(_pendingAction);
        }
        _pendingAction = GridAction::NONE;
        _animatingIconIndex = -1;
    }
}

void SceneAction::onLongPressExit()
{
    if (_clickAnimation.isAnimating())
    {
        debugPrint(DebugFeature::SCENES, "SceneAction: Long press ignored during click animation.");
        return;
    }

    if (_gameContext && _gameContext->sceneManager)
    { 
        if (_currentContext != ActionMenuContext::MAIN)
        {
            debugPrint(DebugFeature::SCENES, "SceneAction: Long press exit from submenu -> MAIN ACTION MENU.");
            _currentContext = ActionMenuContext::MAIN;
            setupGridForContext(_currentContext);
            _selectedCol = 0;
            _selectedRow = 0;
            updateHoveredItemName();
        }
        else
        {
            debugPrint(DebugFeature::SCENES, "SceneAction: Long press exit from main -> MAIN SCENE.");
            _gameContext->sceneManager->requestSetCurrentScene("MAIN");
        }
    }
}

void SceneAction::performGridAction(GridAction action)
{
    bool stateChanged = false;
    if (!_gameContext || !_gameContext->gameStats || !getDialogBox() || !_gameContext->sceneManager)
    {
        debugPrint(DebugFeature::SCENES, "Error: Critical context members unavailable for action.");
        return;
    }
    GameStats *gameStats = _gameContext->gameStats;

    switch (action)
    {
    case GridAction::GOTO_PLAY_MENU:
        debugPrint(DebugFeature::SCENES, "ACTION: Go to Play Menu selected.");
        _gameContext->sceneManager->requestPushScene("PLAY_MENU");
        break;
    case GridAction::FEEDING:
        debugPrint(DebugFeature::SCENES, "ACTION: Feeding (Not implemented)");
        getDialogBox()->showTemporary("Feeding...");
        break;
    case GridAction::PLAYING:
        debugPrint(DebugFeature::SCENES, "ACTION: Playing (Now likely superseded by Play Menu)");
        getDialogBox()->showTemporary("Playing!");
        break;
    case GridAction::SLEEP:
        if (gameStats->isSleeping)
        {
            debugPrint(DebugFeature::SCENES, "ACTION: Cannot sleep, already sleeping.");
            getDialogBox()->showTemporary(loc(StringKey::DIALOG_ALREADY_SLEEPING));
        }
        else if (gameStats->fatigue >= SLEEP_FATIGUE_THRESHOLD)
        {
            debugPrint(DebugFeature::SCENES, "ACTION: Sleep triggered.");
            gameStats->setIsSleeping(true);
            stateChanged = true;
            _gameContext->sceneManager->requestSetCurrentScene("MAIN");
        }
        else
        {
            debugPrint(DebugFeature::SCENES, "ACTION: Cannot sleep: Not tired enough.");
            getDialogBox()->showTemporary(loc(StringKey::DIALOG_NOT_TIRED_ENOUGH));
        }
        break;
    case GridAction::CLEANING_DOUCHE:
        doCleaningDouche(gameStats);
        stateChanged = true;
        getDialogBox()->showTemporary("Cleaned!");
        break;
    case GridAction::CLEANING_TOILET:
        stateChanged = doCleaningToilet(gameStats);
        if (stateChanged)
            getDialogBox()->showTemporary("Poop cleaned!");
        break;
    case GridAction::CLEANING_BROSSE:
        doCleaningBrosse(gameStats);
        stateChanged = true;
        getDialogBox()->showTemporary("Brushed!");
        break;
    case GridAction::CLEANING_PAPIER:
        doCleaningPapier(gameStats);
        stateChanged = true;
        getDialogBox()->showTemporary("Wiped!");
        break;
    case GridAction::CLEANING_DENTIFRICE:
        doCleaningDentifrice(gameStats);
        stateChanged = true;
        getDialogBox()->showTemporary("Teeth brushed!");
        break;
    case GridAction::CLEANING_SERVIETTE:
        doCleaningServiette(gameStats);
        stateChanged = true;
        getDialogBox()->showTemporary("Dried!");
        break;
    case GridAction::MEDICINE_FIOLE:
        doMedicineFiole(gameStats);
        stateChanged = true;
        break;
    case GridAction::MEDICINE_SERINGUE:
        doMedicineSeringue(gameStats);
        stateChanged = true;
        break;
    case GridAction::MEDICINE_PANSEMENT:
        doMedicinePansement(gameStats);
        stateChanged = true;
        getDialogBox()->showTemporary("Ouch!");
        break;
    case GridAction::MEDICINE_BANDAGE:
        doMedicineBandage(gameStats);
        stateChanged = true;
        getDialogBox()->showTemporary("All wrapped up!");
        break;
    case GridAction::MEDICINE_GELULE:
        doMedicineGelule(gameStats);
        stateChanged = true;
        break;
    case GridAction::MEDICINE_THERMOMETRE:
        doMedicineThermometre(gameStats);
        stateChanged = true;
        getDialogBox()->showTemporary("Checking...");
        break;
    case GridAction::PLACEHOLDER_5:
        debugPrint(DebugFeature::SCENES, "ACTION: Placeholder 5 selected");
        getDialogBox()->showTemporary("Action 5");
        break;
    case GridAction::PLACEHOLDER_6:
        debugPrint(DebugFeature::SCENES, "ACTION: Placeholder 6 selected");
        getDialogBox()->showTemporary("Action 6");
        break;
    case GridAction::PLACEHOLDER_7:
        debugPrint(DebugFeature::SCENES, "ACTION: Placeholder 7 selected");
        getDialogBox()->showTemporary("Action 7");
        break;
    case GridAction::PLACEHOLDER_8:
        debugPrint(DebugFeature::SCENES, "ACTION: Placeholder 8 selected");
        getDialogBox()->showTemporary("Action 8");
        break;
    case GridAction::NONE:
    case GridAction::GOTO_CLEANING_MENU:
    case GridAction::GOTO_MEDICINE_MENU:
    case GridAction::BACK_TO_MAIN:
    default:
        if (action != GridAction::NONE)
        {
            debugPrintf(DebugFeature::SCENES, "ACTION: Invalid action %d passed to performGridAction.", (int)action);
        }
        break;
    }

    if (stateChanged)
    {
        gameStats->markDirty();
    }
}

void SceneAction::doCleaningDouche(GameStats* gs)
{
    debugPrint(DebugFeature::SCENES, "Cleaning: Douche selected (Shower)");
    gs->setDirty(std::max(0, (int)gs->dirty - 30));
    gs->setHappiness(std::min((uint8_t)100, (uint8_t)(gs->happiness + 5)));
    debugPrint(DebugFeature::SCENES, "Shower given!");
}
bool SceneAction::doCleaningToilet(GameStats* gs)
{
    debugPrint(DebugFeature::SCENES, "Cleaning: Toilet selected");
    if (gs->poopCount > 0)
    {
        gs->setPoopCount(0);
        gs->setDirty(std::max(0, (int)gs->dirty - 50));
        debugPrint(DebugFeature::SCENES, "Poop cleaned via Toilet!");
        return true;
    }
    else
    {
        debugPrint(DebugFeature::SCENES, "No poop to clean.");
        if (getDialogBox())
            getDialogBox()->showTemporary("No poop!");
        return false;
    }
}
void SceneAction::doCleaningBrosse(GameStats* gs) { debugPrint(DebugFeature::SCENES, "Cleaning: Brosse (Brush) - Action TBD"); }
void SceneAction::doCleaningPapier(GameStats* gs) { debugPrint(DebugFeature::SCENES, "Cleaning: Papier (Paper) - Action TBD"); }
void SceneAction::doCleaningDentifrice(GameStats* gs) { debugPrint(DebugFeature::SCENES, "Cleaning: Dentifrice (Toothpaste) - Action TBD"); }
void SceneAction::doCleaningServiette(GameStats* gs) { debugPrint(DebugFeature::SCENES, "Cleaning: Serviette (Towel) - Action TBD"); }

void SceneAction::doMedicineFiole(GameStats* gs)
{
    debugPrint(DebugFeature::SCENES, "Medicine: Fiole selected");
    if (gs->sickness == Sickness::VOMIT || gs->sickness == Sickness::DIARRHEA)
    {
        gs->setSickness(Sickness::NONE);
        gs->setHealth(std::min((uint8_t)100, (uint8_t)(gs->health + 15)));
        debugPrint(DebugFeature::SCENES, "Vial administered, sickness cured.");
        if (getDialogBox())
            getDialogBox()->showTemporary("Cured!");
    }
    else
    {
        debugPrint(DebugFeature::SCENES, "Vial had no effect.");
        if (getDialogBox())
            getDialogBox()->showTemporary("No effect!");
    }
}
void SceneAction::doMedicineSeringue(GameStats* gs)
{
    debugPrint(DebugFeature::SCENES, "Medicine: Seringue selected");
    if (gs->sickness == Sickness::COLD || gs->sickness == Sickness::HOT)
    {
        gs->setSickness(Sickness::NONE);
        gs->setHealth(std::min((uint8_t)100, (uint8_t)(gs->health + 20)));
        debugPrint(DebugFeature::SCENES, "Syringe administered, sickness cured.");
        if (getDialogBox())
            getDialogBox()->showTemporary("Cured!");
    }
    else
    {
        debugPrint(DebugFeature::SCENES, "Syringe had no effect.");
        if (getDialogBox())
            getDialogBox()->showTemporary("No effect!");
    }
}
void SceneAction::doMedicinePansement(GameStats* gs)
{
    debugPrint(DebugFeature::SCENES, "Medicine: Pansement (Band-Aid) - Action TBD");
    if (getDialogBox())
        getDialogBox()->showTemporary("Ouch!");
}
void SceneAction::doMedicineBandage(GameStats* gs)
{
    debugPrint(DebugFeature::SCENES, "Medicine: Bandage - Action TBD");
    if (getDialogBox())
        getDialogBox()->showTemporary("All wrapped up!");
}
void SceneAction::doMedicineGelule(GameStats* gs)
{
    debugPrint(DebugFeature::SCENES, "Medicine: Gelule selected");
    if (gs->sickness == Sickness::HEADACHE)
    {
        gs->setSickness(Sickness::NONE);
        gs->setHealth(std::min((uint8_t)100, (uint8_t)(gs->health + 5)));
        gs->setHappiness(std::min((uint8_t)100, (uint8_t)(gs->happiness + 10)));
        debugPrint(DebugFeature::SCENES, "Pill administered, headache cured.");
        if (getDialogBox())
            getDialogBox()->showTemporary("Headache gone!");
    }
    else
    {
        debugPrint(DebugFeature::SCENES, "Pill had no effect.");
        if (getDialogBox())
            getDialogBox()->showTemporary("No effect!");
    }
}
void SceneAction::doMedicineThermometre(GameStats* gs)
{
    debugPrint(DebugFeature::SCENES, "Medicine: Thermometre - Action TBD");
    if (getDialogBox())
        getDialogBox()->showTemporary("Checking...");
}

StringKey SceneAction::getActionNameKey(GridAction action)
{
    switch (action)
    {
    case GridAction::GOTO_CLEANING_MENU:
        return StringKey::ACTION_CLEANING;
    case GridAction::GOTO_MEDICINE_MENU:
        return StringKey::ACTION_MEDICINE;
    case GridAction::GOTO_PLAY_MENU:
        return StringKey::ACTION_PLAYING;
    case GridAction::FEEDING:
        return StringKey::ACTION_FEEDING;
    case GridAction::PLAYING:
        return StringKey::ACTION_PLAYING;
    case GridAction::SLEEP:
        return StringKey::ACTION_SLEEP;
    case GridAction::CLEANING_DOUCHE:
        return StringKey::CLEANING_DOUCHE;
    case GridAction::CLEANING_TOILET:
        return StringKey::CLEANING_TOILET;
    case GridAction::CLEANING_BROSSE:
        return StringKey::CLEANING_BROSSE;
    case GridAction::CLEANING_PAPIER:
        return StringKey::CLEANING_PAPIER;
    case GridAction::CLEANING_DENTIFRICE:
        return StringKey::CLEANING_DENTIFRICE;
    case GridAction::CLEANING_SERVIETTE:
        return StringKey::CLEANING_SERVIETTE;
    case GridAction::MEDICINE_FIOLE:
        return StringKey::MEDICINE_FIOLE;
    case GridAction::MEDICINE_SERINGUE:
        return StringKey::MEDICINE_SERINGUE;
    case GridAction::MEDICINE_PANSEMENT:
        return StringKey::MEDICINE_PANSEMENT;
    case GridAction::MEDICINE_BANDAGE:
        return StringKey::MEDICINE_BANDAGE;
    case GridAction::MEDICINE_GELULE:
        return StringKey::MEDICINE_GELULE;
    case GridAction::MEDICINE_THERMOMETRE:
        return StringKey::MEDICINE_THERMOMETRE;
    case GridAction::BACK_TO_MAIN:
        return StringKey::HINT_EXIT;
    case GridAction::PLACEHOLDER_5:
        return StringKey::ACTION_PLACEHOLDER5;
    case GridAction::PLACEHOLDER_6:
        return StringKey::ACTION_PLACEHOLDER6;
    case GridAction::PLACEHOLDER_7:
        return StringKey::ACTION_PLACEHOLDER7;
    case GridAction::PLACEHOLDER_8:
        return StringKey::ACTION_TITLE;
    case GridAction::NONE:
    default:
        return StringKey::ACTION_TITLE;
    }
}

void SceneAction::updateHoveredItemName()
{
    int selectedIndex = _selectedRow * GRID_COLS + _selectedCol;
    if (selectedIndex >= 0 && selectedIndex < GRID_TOTAL_ICONS)
    {
        if (_gridItems[selectedIndex].action != GridAction::NONE)
        {
            _hoveredItemNameKey = getActionNameKey(_gridItems[selectedIndex].action);
        }
        else
        {
            _hoveredItemNameKey = StringKey::ACTION_TITLE;
        }
    }
    else
    {
        _hoveredItemNameKey = StringKey::ACTION_TITLE;
    }
}

void SceneAction::drawGrid(Renderer &renderer)
{
    for (int r = 0; r < GRID_ROWS; ++r)
    {
        for (int c = 0; c < GRID_COLS; ++c)
        {
            int index = r * GRID_COLS + c;
            if (_clickAnimation.isAnimating() && index == _animatingIconIndex)
            {
                continue;
            }
            int drawX = c * GRID_ICON_WIDTH;
            int drawY = r * GRID_ICON_HEIGHT;
            const ActionGridItem &item = _gridItems[index];

            // Use the AssetDrawer to handle rendering
            if (item.asset) {
                AssetDrawer::draw(renderer, drawX, drawY, *item.asset);
            }
        }
    }
}
void SceneAction::drawSelector(Renderer &renderer)
{
    if (_clickAnimation.isAnimating())
        return;
    int selectorX = _selectedCol * GRID_ICON_WIDTH;
    int selectorY = _selectedRow * GRID_ICON_HEIGHT;
    int selectorSize = GRID_ICON_WIDTH;
    int thickness = 1;
    for (int i = 0; i < thickness; ++i)
    {
        renderer.drawRectangle(selectorX + i, selectorY + i, selectorSize - 2 * i, selectorSize - 2 * i);
    }
}
void SceneAction::drawHoverText(Renderer &renderer)
{
    U8G2 *u8g2 = _gameContext->display;
    const char *nameStr = loc(_hoveredItemNameKey);
    int selectedIndex = _selectedRow * GRID_COLS + _selectedCol;
    bool isEmptySlot = (selectedIndex < 0 || selectedIndex >= GRID_TOTAL_ICONS || _gridItems[selectedIndex].action == GridAction::NONE);
    if (isEmptySlot || strcmp(nameStr, "???") == 0 || strlen(nameStr) == 0 || _hoveredItemNameKey == StringKey::ACTION_TITLE)
    {
        return;
    }
    u8g2->setFont(FONT_MEDIUM);
    u8g2->setFontPosTop();
    u8g2_uint_t textWidth = u8g2->getStrWidth(nameStr);
    u8g2_uint_t fontHeight = u8g2->getMaxCharHeight();
    int boxPadding = 4;
    int boxWidth = textWidth + 2 * boxPadding;
    int boxHeight = fontHeight + 2 * boxPadding;
    int boxX = renderer.getXOffset() + (renderer.getWidth() - boxWidth) / 2;
    int boxY = renderer.getYOffset() + (renderer.getHeight() - boxHeight) / 2;
    
    // Use std::clamp for cleaner, inline compiler-optimized execution
    boxX = std::clamp(boxX, renderer.getXOffset(), renderer.getXOffset() + renderer.getWidth() - boxWidth);
    boxY = std::clamp(boxY, renderer.getYOffset(), renderer.getYOffset() + renderer.getHeight() - boxHeight);
    
    u8g2->setDrawColor(0);
    u8g2->drawBox(boxX, boxY, boxWidth, boxHeight);
    u8g2->setDrawColor(1);
    int textX = boxX + boxPadding;
    int textY = boxY + boxPadding;
    u8g2->drawStr(textX, textY, nameStr);
}