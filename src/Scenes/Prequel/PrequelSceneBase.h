#ifndef PREQUEL_SCENE_BASE_H
#define PREQUEL_SCENE_BASE_H

#include "../BaseGameScene.h"
#include <memory>

// Forward declarations for PrequelStage enum
enum class PrequelStage : uint8_t;

class PrequelSceneBase : public BaseGameScene {
public:
    PrequelSceneBase();
    virtual ~PrequelSceneBase() override = default;

    virtual void onSceneInit() = 0;
    virtual void onStageComplete() = 0;

    bool handleDialogKeyPress(uint8_t keyCode) override;

    /**
     * Handles the common logic for when the OK button is pressed during instructions.
     * Returns true if the event was handled (e.g. instructions were dismissed).
     */
    bool handleInstructionOkClick();

protected:
    bool _instructionsShown = false;

    bool checkOkButtonLongPress();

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
     * Draws a progress bar at the bottom of the screen.
     * @param renderer The renderer to draw with
     * @param progress Current progress value (0.0 to 1.0)
     */
    void drawProgressBar(Renderer& renderer, float progress);
};

#endif // PREQUEL_SCENE_BASE_H
