#ifndef PLAY_MENU_SCENE_H
#define PLAY_MENU_SCENE_H

#include "../GEMSceneBase.h"

class PlayMenuScene : public GEMSceneBase {
public:
    PlayMenuScene();
    ~PlayMenuScene() override;

protected:
    void onMenuSetup() override;
    void onMenuEnter() override;

private:
    GEMItem menuItemFlappyTuck;
#ifdef DEBUG_ENABLED
    GEMItem menuItemEffectsTest;
#endif
    GEMItem menuItemBack;

    void onFlappyTuckSelect();
#ifdef DEBUG_ENABLED
    void onEffectsTestSelect();
#endif
    void onBackSelect();
};

#endif // PLAY_MENU_SCENE_H