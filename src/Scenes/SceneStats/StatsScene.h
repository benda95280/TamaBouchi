#ifndef STATS_SCENE_H
#define STATS_SCENE_H

#include "../BaseGameScene.h"

// Forward Declarations
class Renderer;
class U8G2;

class StatsScene : public BaseGameScene {
public:
    StatsScene();
    ~StatsScene() override;

    void onSceneInit() override;
    void onSceneEnter() override;
    void onSceneExit() override;
    void onSceneUpdate(unsigned long deltaTime) override;
    void onSceneDraw(Renderer& renderer) override;

    void registerSceneInputs() override;

private:
    U8G2* u8g2_ptr = nullptr;

    int _currentPage = 0;
    int _lastPage = 0;
    float _transitionOffsetX = 0.0f;
    static const int MAX_PAGES = 3;

    float _gearRotationAngle = 0.0f;

    void onLeftClick();
    void onRightClick();
    void onButtonOkLongPress();

    void drawMechanicalBorders(Renderer& renderer);
    void drawRotatingGear(int cx, int cy, float angle);
    void drawCircularGauge(int cx, int cy, int radius, int value, int maxVal, const unsigned char* icon);
    void drawTextStat(int x, int y, const char* label, const char* value, const unsigned char* icon);
    void drawPaginationDots(Renderer& renderer);

    void drawPage(Renderer& renderer, GameStats* gs, int pageIndex, int offsetX);
    void drawPage0(Renderer& renderer, GameStats* gs, int offsetX);
    void drawPage1(Renderer& renderer, GameStats* gs, int offsetX);
    void drawPage2(Renderer& renderer, GameStats* gs, int offsetX);
};

#endif // STATS_SCENE_H
