#ifndef LANGUAGE_SELECT_SCENE_H
#define LANGUAGE_SELECT_SCENE_H

#include "../GEMSceneBase.h"
#include "GEMSelect.h"
#include "Localization.h" 

class _0LanguageSelectScene : public GEMSceneBase {
public:
    _0LanguageSelectScene();
    ~_0LanguageSelectScene() override;

protected:
    void onMenuSetup() override;
    void onMenuEnter() override;

private:
    GEMSelect languageSelect;
    Language languageVariable; 
    GEMItem menuItemLanguageSelect;
    GEMItem menuItemConfirm; 

    void onLanguageSelectChange();
    void onLanguageConfirm();
    void updateLocalizedTitles();
};

#endif // LANGUAGE_SELECT_SCENE_H