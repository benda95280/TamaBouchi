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
    GEMItem menuItemEffectsTest;
    GEMItem menuItemBack;

    void onFlappyTuckSelect();
    void onEffectsTestSelect();
    void onBackSelect();

    static void onFlappyTuckSelectWrapper();
    static void onEffectsTestSelectWrapper();
    static void onBackSelectWrapper();
};

#endif // PLAY_MENU_SCENE_H