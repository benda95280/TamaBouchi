#ifndef GEM_SCENE_BASE_H
#define GEM_SCENE_BASE_H

#include "BaseGameScene.h"
#include "GEM_u8g2.h"

class GEMSceneBase : public BaseGameScene {
protected:
    static GEMSceneBase* _activeGemScene;
    GEMPage _mainMenuPage;

    virtual void onMenuSetup() = 0;
    virtual void onMenuEnter() {}

public:
    GEMSceneBase();
    virtual ~GEMSceneBase() override;

    void onSceneInit() override;
    void onSceneEnter() override;
    void onSceneExit() override;
    void onSceneUpdate(unsigned long deltaTime) override;
    void onSceneDraw(Renderer& renderer) override;
    void registerSceneInputs() override;
};

#endif // GEM_SCENE_BASE_H
