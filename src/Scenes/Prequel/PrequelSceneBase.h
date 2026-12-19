#ifndef PREQUEL_SCENE_BASE_H
#define PREQUEL_SCENE_BASE_H

#include "../BaseGameScene.h"
#include "Localization.h"
#include <initializer_list>
#include <memory>

// Forward declarations for PrequelStage enum
enum class PrequelStage : uint8_t;

class PrequelSceneBase : public BaseGameScene {
public:
    PrequelSceneBase();
    virtual ~PrequelSceneBase() override = default;

    virtual void onSceneInit() = 0;

    bool handleDialogKeyPress(uint8_t keyCode) override;

protected:
    bool _instructionsShown = false;

    /**
     * Consolidates stage completion logic shared across all Prequel scenes.
     * Sets the completed stage, adds points, saves, and transitions to next scene.
     * @param stage The stage enum to mark as completed
     * @param points Points to award for completing this stage
     * @param nextScene Name of the scene to transition to
     * @param finished If true, also marks the prequel as finished
     */
    void completeStage(PrequelStage stage, int points, const char* nextScene, bool finished = false);

    /**
     * Shows sequential localized instruction lines in the shared DialogBox
     * (or marks instructions shown immediately if no DialogBox exists).
     */
    void showInstructionLines(std::initializer_list<StringKey> lines);

    void registerDualInput(EDGE_Button b1, EDGE_Button b2, EDGE_Event evt,
                           const std::function<void()>& cb, uint8_t dlgKey = DLG_KEY_OK);
    void registerDualEvents(EDGE_Button b1, EDGE_Button b2, std::initializer_list<EDGE_Event> evts,
                            const std::function<void()>& cb, uint8_t dlgKey = DLG_KEY_OK);
    void registerCancelLongPress();

    /**
     * Draws a progress bar at the bottom of the screen (or custom geometry).
     */
    void drawProgressBar(Renderer& renderer, float progress,
                         int customWidth = -1, int barHeight = 5, int customY = -1, bool rounded = false);
};

#endif // PREQUEL_SCENE_BASE_H
