#include "PrequelSceneBase.h"
#include "Renderer.h"
#include "DialogKeys.h"
#include "GameStats.h"
#include "System/GameContext.h"
#include "DebugUtils.h"
#include "SceneManager.h"
#include <algorithm>

PrequelSceneBase::PrequelSceneBase()
    : _instructionsShown(false) {
}

bool PrequelSceneBase::handleDialogKeyPress(uint8_t keyCode) {
    if (!getDialogBox() || !getDialogBox()->isActive()) {
        return false;
    }

    // ONLY close on OK/CANCEL. Allow scrolling for long instructions.
    if (keyCode == DLG_KEY_OK || keyCode == DLG_KEY_CANCEL) {
        getDialogBox()->close();
        _instructionsShown = true;
        return true;
    } else if (keyCode == DLG_KEY_UP) {
        getDialogBox()->scrollUp();
        return true;
    } else if (keyCode == DLG_KEY_DOWN) {
        getDialogBox()->scrollDown();
        return true;
    }

    return false;
}

void PrequelSceneBase::completeStage(PrequelStage stage, int points, const char* nextScene, bool finished) {
    debugPrint(DebugFeature::SCENES, "Stage Complete!");

    if (_gameContext && _gameContext->gameStats && _gameContext->sceneManager) {
        _gameContext->gameStats->setCompletedPrequelStage(stage);
        if (finished) {
            _gameContext->gameStats->setCompletedPrequelStage(PrequelStage::PREQUEL_FINISHED);
        }
        _gameContext->gameStats->addPoints(points);
        _gameContext->gameStats->save();
        _gameContext->sceneManager->requestSetCurrentScene(nextScene);
    } else {
        debugPrint(DebugFeature::SCENES, "Error: Critical context members null in completeStage.");
    }
}

void PrequelSceneBase::showInstructionLines(std::initializer_list<StringKey> lines) {
    DialogBox* dlg = getDialogBox();
    if (!dlg) {
        _instructionsShown = true;
        return;
    }
    dlg->show();
    bool first = true;
    for (StringKey key : lines) {
        if (!first) dlg->addText("\n");
        dlg->addText(loc(key));
        first = false;
    }
}

void PrequelSceneBase::registerDualInput(EDGE_Button b1, EDGE_Button b2, EDGE_Event evt,
                                         const std::function<void()>& cb, uint8_t dlgKey) {
    registerInput(b1, evt, cb, dlgKey);
    registerInput(b2, evt, cb, dlgKey);
}

void PrequelSceneBase::registerDualEvents(EDGE_Button b1, EDGE_Button b2, std::initializer_list<EDGE_Event> evts,
                                          const std::function<void()>& cb, uint8_t dlgKey) {
    for (EDGE_Event evt : evts) {
        registerDualInput(b1, b2, evt, cb, dlgKey);
    }
}

void PrequelSceneBase::registerCancelLongPress() {
    registerInput(EDGE_Button::OK, EDGE_Event::LONG_PRESS, [](){}, DLG_KEY_CANCEL);
}

void PrequelSceneBase::drawProgressBar(Renderer& renderer, float progress,
                                       int customWidth, int barHeight, int customY, bool rounded) {
    if (!_gameContext || !_gameContext->display)
        return;

    U8G2* u8g2 = _gameContext->display;
    int barWidth = (customWidth > 0) ? customWidth : (renderer.getWidth() / 2);
    int barX = renderer.getXOffset() + (renderer.getWidth() - barWidth) / 2;
    int barY = (customY >= 0) ? customY : (renderer.getYOffset() + renderer.getHeight() - barHeight - 3);

    // Clamp progress to [0, 1]
    progress = std::max(0.0f, std::min(1.0f, progress));
    int fillWidth = static_cast<int>(progress * (barWidth - 2));
    fillWidth = std::max(0, std::min(fillWidth, barWidth - 2));

    u8g2->setDrawColor(1);
    if (rounded) {
        u8g2->drawRFrame(barX, barY, barWidth, barHeight, 1);
        if (fillWidth > 0) {
            u8g2->drawRBox(barX + 1, barY + 1, fillWidth, barHeight - 2, 0);
        }
    } else {
        u8g2->drawFrame(barX, barY, barWidth, barHeight);
        if (fillWidth > 0) {
            u8g2->drawBox(barX + 1, barY + 1, fillWidth, barHeight - 2);
        }
    }
}
