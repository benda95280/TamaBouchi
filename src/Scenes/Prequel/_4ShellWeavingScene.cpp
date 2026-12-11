#include "_4ShellWeavingScene.h"
#include "GlobalMappings.h"
#include "SceneManager.h"
#include "InputManager.h"
#include "Renderer.h"
#include "GameStats.h"
#include "SerialForwarder.h"
#include "Localization.h"
#include "../../Helper/EffectsManager.h"
#include "../../DebugUtils.h"
#include "DialogKeys.h"

_4ShellWeavingScene::_4ShellWeavingScene()
{
    debugPrint(DebugFeature::SCENES, "_4ShellWeavingScene constructor");
    for (int i = 0; i < MAX_FRAGMENTS; ++i)
    {
        _fragments[i].active = false;
    }
}

_4ShellWeavingScene::~_4ShellWeavingScene()
{
    debugPrint(DebugFeature::SCENES, "_4ShellWeavingScene destroyed");
}

void _4ShellWeavingScene::onSceneInit()
{
    debugPrint(DebugFeature::SCENES, "_4ShellWeavingScene::init");
}

void _4ShellWeavingScene::registerSceneInputs()
{
    auto leftPress = [this]() { onButtonLeftPress(); };
    registerInput(EDGE_Button::LEFT, EDGE_Event::PRESS, leftPress, DLG_KEY_UP);
    registerInput(EDGE_Button::UP, EDGE_Event::PRESS, leftPress, DLG_KEY_UP);
    registerInput(EDGE_Button::LEFT, EDGE_Event::CLICK, leftPress, DLG_KEY_UP);
    registerInput(EDGE_Button::UP, EDGE_Event::CLICK, leftPress, DLG_KEY_UP);

    auto rightPress = [this]() { onButtonRightPress(); };
    registerInput(EDGE_Button::RIGHT, EDGE_Event::PRESS, rightPress, DLG_KEY_DOWN);
    registerInput(EDGE_Button::DOWN, EDGE_Event::PRESS, rightPress, DLG_KEY_DOWN);
    registerInput(EDGE_Button::RIGHT, EDGE_Event::CLICK, rightPress, DLG_KEY_DOWN);
    registerInput(EDGE_Button::DOWN, EDGE_Event::CLICK, rightPress, DLG_KEY_DOWN);

    registerInput(EDGE_Button::OK, EDGE_Event::CLICK,[this]() { this->onButtonOkClick(); }, DLG_KEY_OK);
    registerInput(EDGE_Button::OK, EDGE_Event::LONG_PRESS,[](){}, DLG_KEY_CANCEL);
}

void _4ShellWeavingScene::onSceneEnter()
{
    debugPrint(DebugFeature::SCENES, "_4ShellWeavingScene::onEnter");
    _instructionsShown = false;
    _segmentsWoven = 0;
    _successfulWeaveTime = 0;

    _collectorX = _gameContext->renderer->getWidth() / 2;

    for (int i = 0; i < MAX_FRAGMENTS; ++i)
    {
        _fragments[i].active = false;
    }
    _lastFragmentSpawnTime = millis();
    _nextFragmentSpawnInterval = 1500 + random(0, 1000);
    setupNewPattern();
    resetSlots();
    if (getDialogBox())
    {
        getDialogBox()->show();
        getDialogBox()->addText(loc(StringKey::PREQUEL_STAGE4_TITLE)).addText("\n")
                    .addText(loc(StringKey::PREQUEL_STAGE4_INST_LINE1)).addText("\n")
                    .addText(loc(StringKey::PREQUEL_STAGE4_INST_LINE2)).addText("\n")
                    .addText(loc(StringKey::PREQUEL_STAGE4_INST_LINE3));
    }
    else
    {
        _instructionsShown = true;
    }
    _stageStartTime = millis();
}

void _4ShellWeavingScene::onSceneExit()
{
    debugPrint(DebugFeature::SCENES, "_4ShellWeavingScene::onExit");
}

void _4ShellWeavingScene::onSceneUpdate(unsigned long deltaTime)
{
    unsigned long currentTime = millis();

    if (!_instructionsShown)
        return;

    if (getEffectsManager())
        getEffectsManager()->update(currentTime);
    if (_successfulWeaveTime > 0 && currentTime - _successfulWeaveTime < WEAVE_SUCCESS_DISPLAY_MS)
    {
        return;
    }
    else if (_successfulWeaveTime > 0)
    {
        _successfulWeaveTime = 0;
        if (_segmentsWoven >= SEGMENTS_TO_WIN)
        {
            completeStage();
            return;
        }
        setupNewPattern();
        resetSlots();
    }
    updateFragments(currentTime);
    if (currentTime - _lastFragmentSpawnTime >= _nextFragmentSpawnInterval)
    {
        spawnFragment();
        _lastFragmentSpawnTime = currentTime;
        _nextFragmentSpawnInterval = 1200 + random(0, 1600);
    }
}

void _4ShellWeavingScene::onSceneDraw(Renderer &renderer)
{ 
    U8G2 *u8g2 = _gameContext->display; 
    int rOffsetX = renderer.getXOffset();
    int rOffsetY = renderer.getYOffset();
    if (getEffectsManager())
        getEffectsManager()->applyEffectOffset(rOffsetX, rOffsetY);
    for (int i = 0; i < renderer.getWidth(); i += 8)
    {
        for (int j = 0; j < renderer.getHeight(); j += 8)
        {
            if ((i / 8 + j / 8) % 2 == 0)
                u8g2->drawPixel(rOffsetX + i, rOffsetY + j);
        }
    }
    drawFragments(renderer);
    drawCollector(renderer);
    drawWeavingUI(renderer);
    drawShellProgress(renderer);
    if (_successfulWeaveTime > 0 && millis() - _successfulWeaveTime < WEAVE_SUCCESS_DISPLAY_MS)
    {
        u8g2->setFont(FONT_MEDIUM);
        const char *successMsg = "Segment Woven!";
        int msgWidth = u8g2->getStrWidth(successMsg);
        u8g2->setDrawColor(0);
        u8g2->drawBox(renderer.getXOffset() + (renderer.getWidth() - msgWidth) / 2 - 2, renderer.getYOffset() + renderer.getHeight() / 2 - 7, msgWidth + 4, 12);
        u8g2->setDrawColor(1);
        u8g2->drawStr(renderer.getXOffset() + (renderer.getWidth() - msgWidth) / 2, renderer.getYOffset() + renderer.getHeight() / 2 - 5, successMsg);
    }
    if (getDialogBox() && getDialogBox()->isActive())
    {
        getDialogBox()->draw();
    }
}

void _4ShellWeavingScene::onButtonLeftPress()
{
    if (!_instructionsShown || _successfulWeaveTime > 0)
        return;
    _collectorX -= COLLECTOR_SPEED;
    if (_gameContext && _gameContext->renderer && _collectorX < 0)
        _collectorX = 0;
}
void _4ShellWeavingScene::onButtonRightPress()
{
    if (!_instructionsShown || _successfulWeaveTime > 0)
        return;
    _collectorX += COLLECTOR_SPEED;
    if (_gameContext && _gameContext->renderer && _collectorX > _gameContext->renderer->getWidth() - COLLECTOR_WIDTH)
    {
        _collectorX = _gameContext->renderer->getWidth() - COLLECTOR_WIDTH;
    }
}
void _4ShellWeavingScene::onButtonOkClick()
{
    if (_instructionsShown && _successfulWeaveTime == 0)
    {
        checkCollection();
    }
}

void _4ShellWeavingScene::spawnFragment()
{
    Renderer &r = *_gameContext->renderer;
    int availableSlot = -1;
    for (int i = 0; i < MAX_FRAGMENTS; ++i)
    {
        if (!_fragments[i].active)
        {
            availableSlot = i;
            break;
        }
    }
    if (availableSlot == -1)
        return;
    ShellFragment &frag = _fragments[availableSlot];
    frag.active = true;
    frag.x = random(0, r.getWidth() - 5);
    frag.y = 0;
    // FASTER FRAGMENT FALL SPEED (was 0.3f + random(0,41))
    frag.vy = 1.5f + (float)random(0, 100) / 100.0f; 
    frag.type = static_cast<ShellFragmentType>(random(1, (int)ShellFragmentType::_TYPE_COUNT));
    frag.displayChar = getCharForFragmentType(frag.type);
}
void _4ShellWeavingScene::updateFragments(unsigned long currentTime)
{
    int screenHeight = _gameContext->renderer->getHeight();
    for (int i = 0; i < MAX_FRAGMENTS; ++i)
    {
        if (_fragments[i].active)
        {
            _fragments[i].y += _fragments[i].vy;
            if (_fragments[i].y > screenHeight)
            {
                _fragments[i].active = false;
            }
        }
    }
}
void _4ShellWeavingScene::checkCollection()
{
    if (_successfulWeaveTime > 0)
        return;
    int collectorCenterX = _collectorX + COLLECTOR_WIDTH / 2;
    int collectorCatchY = _gameContext->renderer->getHeight() - COLLECTOR_Y_OFFSET;
    for (int i = 0; i < MAX_FRAGMENTS; ++i)
    {
        if (_fragments[i].active)
        {
            bool xMatch = (_fragments[i].x >= _collectorX - 2 && _fragments[i].x <= _collectorX + COLLECTOR_WIDTH + 2);
            bool yMatch = (_fragments[i].y >= collectorCatchY - COLLECTION_RADIUS && _fragments[i].y <= collectorCatchY + COLLECTION_RADIUS / 2.0f);
            if (xMatch && yMatch)
            {
                if (_currentSlotIndex < PATTERN_LENGTH && _currentSlots[_currentSlotIndex] == ShellFragmentType::NONE)
                {
                    if (_fragments[i].type == _targetPattern[_currentSlotIndex])
                    {
                        _currentSlots[_currentSlotIndex] = _fragments[i].type;
                        _fragments[i].active = false;
                        debugPrintf(DebugFeature::SCENES, "Collected correct fragment %c for slot %d\r\n", getCharForFragmentType(_fragments[i].type), _currentSlotIndex);
                        if (getEffectsManager())
                            getEffectsManager()->triggerScreenShake(1, 100);
                        _currentSlotIndex++;
                        if (_currentSlotIndex >= PATTERN_LENGTH)
                        {
                            _segmentsWoven++;
                            _successfulWeaveTime = millis();
                            debugPrintf(DebugFeature::SCENES, "Segment %d woven!\r\n", _segmentsWoven);
                        }
                    }
                    else
                    {
                        debugPrintf(DebugFeature::SCENES, "Incorrect fragment %c for slot %d (Needed %c). Fragment lost.\r\n", getCharForFragmentType(_fragments[i].type), _currentSlotIndex, getCharForFragmentType(_targetPattern[_currentSlotIndex]));
                        _fragments[i].active = false;
                        if (getEffectsManager())
                            getEffectsManager()->triggerScreenShake(2, 150);
                    }
                    return;
                }
            }
        }
    }
}
void _4ShellWeavingScene::setupNewPattern()
{
    String patternStr = "New target pattern: ";
    for (int i = 0; i < PATTERN_LENGTH; ++i)
    {
        _targetPattern[i] = static_cast<ShellFragmentType>(random(1, (int)ShellFragmentType::_TYPE_COUNT));
        patternStr += getCharForFragmentType(_targetPattern[i]);
    }
    debugPrint(DebugFeature::SCENES, patternStr.c_str());
}
void _4ShellWeavingScene::resetSlots()
{
    for (int i = 0; i < PATTERN_LENGTH; ++i)
    {
        _currentSlots[i] = ShellFragmentType::NONE;
        // Ensure _targetPattern is initialized safely initially just in case
        if (_targetPattern[i] < ShellFragmentType::NONE || _targetPattern[i] >= ShellFragmentType::_TYPE_COUNT) {
            _targetPattern[i] = ShellFragmentType::TYPE_A;
        }
    }
    _currentSlotIndex = 0;
}
char _4ShellWeavingScene::getCharForFragmentType(ShellFragmentType type)
{
    switch (type)
    {
    case ShellFragmentType::TYPE_A:
        return 'A';
    case ShellFragmentType::TYPE_B:
        return 'B';
    case ShellFragmentType::TYPE_C:
        return 'C';
    default:
        return ' ';
    }
}
void _4ShellWeavingScene::drawFragments(Renderer &renderer)
{
    U8G2 *u8g2 = _gameContext->display;
    u8g2->setFont(FONT_MEDIUM);
    for (int i = 0; i < MAX_FRAGMENTS; ++i)
    {
        if (_fragments[i].active)
        {
            char str[2] = {_fragments[i].displayChar, '\0'};
            u8g2->drawStr(renderer.getXOffset() + (int)_fragments[i].x, renderer.getYOffset() + (int)_fragments[i].y, str);
        }
    }
}
void _4ShellWeavingScene::drawCollector(Renderer &renderer)
{
    U8G2 *u8g2 = _gameContext->display;
    Renderer &r_ref = *_gameContext->renderer;
    int collectorY = r_ref.getHeight() - COLLECTOR_Y_OFFSET - COLLECTOR_HEIGHT;
    u8g2->drawFrame(renderer.getXOffset() + _collectorX, renderer.getYOffset() + collectorY, COLLECTOR_WIDTH, COLLECTOR_HEIGHT);
    u8g2->drawPixel(renderer.getXOffset() + _collectorX + COLLECTOR_WIDTH / 2, renderer.getYOffset() + collectorY - 2);
    u8g2->drawPixel(renderer.getXOffset() + _collectorX + COLLECTOR_WIDTH / 2 - 1, renderer.getYOffset() + collectorY - 1);
    u8g2->drawPixel(renderer.getXOffset() + _collectorX + COLLECTOR_WIDTH / 2 + 1, renderer.getYOffset() + collectorY - 1);
}
void _4ShellWeavingScene::drawWeavingUI(Renderer &renderer)
{
    U8G2 *u8g2 = _gameContext->display;
    Renderer &r_ref = *_gameContext->renderer;
    int uiY = renderer.getYOffset() + 5;
    int slotBoxSize = 10;
    int slotSpacing = 4;
    int totalSlotsWidth = PATTERN_LENGTH * slotBoxSize + (PATTERN_LENGTH - 1) * slotSpacing;
    int startX = renderer.getXOffset() + (r_ref.getWidth() - totalSlotsWidth) / 2;
    u8g2->setFont(FONT_MEDIUM);
    for (int i = 0; i < PATTERN_LENGTH; ++i)
    {
        char targetChar[2] = {getCharForFragmentType(_targetPattern[i]), '\0'};
        int charWidth = u8g2->getStrWidth(targetChar);
        int charX = startX + i * (slotBoxSize + slotSpacing) + (slotBoxSize - charWidth) / 2;
        u8g2->drawStr(charX, uiY - 12, targetChar);
    }
    for (int i = 0; i < PATTERN_LENGTH; ++i)
    {
        int currentSlotX = startX + i * (slotBoxSize + slotSpacing);
        u8g2->drawFrame(currentSlotX, uiY, slotBoxSize, slotBoxSize);
        if (_currentSlots[i] != ShellFragmentType::NONE)
        {
            char slotChar[2] = {getCharForFragmentType(_currentSlots[i]), '\0'};
            int charWidth = u8g2->getStrWidth(slotChar);
            u8g2->drawStr(currentSlotX + (slotBoxSize - charWidth) / 2, uiY + 1, slotChar);
        }
        if (i == _currentSlotIndex)
        {
            u8g2->drawFrame(currentSlotX - 1, uiY - 1, slotBoxSize + 2, slotBoxSize + 2);
        }
    }
}
void _4ShellWeavingScene::drawShellProgress(Renderer &renderer)
{
    U8G2 *u8g2 = _gameContext->display;
    Renderer &r_ref = *_gameContext->renderer;
    int barWidth = 50;
    int barHeight = 6;
    int barX = renderer.getXOffset() + (r_ref.getWidth() - barWidth) / 2;
    int barY = renderer.getYOffset() + r_ref.getHeight() - COLLECTOR_Y_OFFSET - COLLECTOR_HEIGHT - barHeight - 5;
    u8g2->drawFrame(barX, barY, barWidth, barHeight);
    if (_segmentsWoven > 0)
    {
        int fillWidth = (barWidth - 2) * _segmentsWoven / SEGMENTS_TO_WIN;
        fillWidth = std::max(0, std::min(fillWidth, barWidth - 2));
        u8g2->drawBox(barX + 1, barY + 1, fillWidth, barHeight - 2);
    }
}

void _4ShellWeavingScene::completeStage()
{
    debugPrint(DebugFeature::SCENES, "_4ShellWeavingScene: Stage 4 Complete!");
    PrequelSceneBase::completeStage(PrequelStage::STAGE_4_SHELLWEAVE_COMPLETE, 250, "MAIN", true);
}

void _4ShellWeavingScene::onStageComplete() {
    // Stage-specific completion logic can be added here if needed
    debugPrint(DebugFeature::SCENES, "Prequel Stage 4 onStageComplete called.");
}