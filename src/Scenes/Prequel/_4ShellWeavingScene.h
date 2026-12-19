/* =========================================================================
 * STAGE 4: SHELL WEAVING
 * Goal: Weave the Tama's physical egg shell! Catch falling fragments to 
 * recreate the specific target pattern displayed at the top of the screen.
 * 
 * Controls:
 * - LEFT / RIGHT: Move the collector tray (tap or hold).
 * - OK: Catch the falling fragment when it aligns with the collector tray.
 * 
 * Rule: You must catch the exact fragment (A, B, or C) required by the 
 * *currently highlighted* empty slot in the pattern. Catching the wrong 
 * fragment destroys it. Fill the pattern completely 3 times to win.
 * ========================================================================= */

#ifndef SHELL_WEAVING_SCENE_H
#define SHELL_WEAVING_SCENE_H

#include "PrequelSceneBase.h"
#include <memory>
#include "../../Helper/EffectsManager.h"

// Forward Declarations
class Renderer;

enum class ShellFragmentType
{
    NONE,
    TYPE_A,
    TYPE_B,
    TYPE_C,
    _TYPE_COUNT
};

struct ShellFragment
{
    float x, y;
    float vy;
    ShellFragmentType type;
    bool active = false;
    char displayChar = ' ';
};

class _4ShellWeavingScene : public PrequelSceneBase
{
public:
    _4ShellWeavingScene();
    ~_4ShellWeavingScene() override;

    void onSceneInit() override;
    void onSceneEnter() override;
    void onSceneExit() override;
    void onSceneUpdate(unsigned long deltaTime) override;
    void onSceneDraw(Renderer& renderer) override;
    void registerSceneInputs() override;

private:
    static const int MAX_FRAGMENTS = 8;
    ShellFragment _fragments[MAX_FRAGMENTS];
    unsigned long _lastFragmentSpawnTime = 0;
    unsigned long _nextFragmentSpawnInterval = 2000;

    int _collectorX = 0;
    float _holdMoveAccum = 0.0f;
    bool _movingLeft = false;
    bool _movingRight = false;
    static constexpr int COLLECTOR_Y_OFFSET = 5;
    static constexpr int COLLECTOR_WIDTH = 10;
    static constexpr int COLLECTOR_HEIGHT = 5;
    static constexpr int COLLECTOR_SPEED = 8;
    static constexpr int COLLECTOR_HOLD_SPEED = 3;
    static constexpr int COLLECTION_WINDOW_TOP = 12;
    static constexpr int COLLECTION_WINDOW_BOTTOM = 4;
    static constexpr float FRAGMENT_GLYPH_HALF_WIDTH = 2.5f;
    static constexpr float COLLECTION_X_MARGIN = 3.0f;
    static constexpr float FRAG_FALL_BASE_SPEED = 0.7f;
    static constexpr float FRAG_FALL_EXTRA_SPEED = 0.5f;

    static const int PATTERN_LENGTH = 3;
    ShellFragmentType _targetPattern[PATTERN_LENGTH];
    ShellFragmentType _currentSlots[PATTERN_LENGTH];
    int _currentSlotIndex = 0;

    int _segmentsWoven = 0;
    static const int SEGMENTS_TO_WIN = 3;

    unsigned long _successfulWeaveTime = 0;
    const unsigned long WEAVE_SUCCESS_DISPLAY_MS = 1000;

    void onButtonLeftPress();
    void onButtonLeftRelease();
    void onButtonRightPress();
    void onButtonRightRelease();
    void onButtonOkClick();
    void moveCollector(int deltaX);

    void completeStage();
    void spawnFragment();
    void updateFragments(unsigned long currentTime, float dtFactor);
    void checkCollection();
    void setupNewPattern();
    void resetSlots();
    char getCharForFragmentType(ShellFragmentType type);
    void drawFragments(Renderer &renderer);
    void drawCollector(Renderer &renderer);
    void drawWeavingUI(Renderer &renderer);
    void drawShellProgress(Renderer &renderer);
};

#endif // SHELL_WEAVING_SCENE_H