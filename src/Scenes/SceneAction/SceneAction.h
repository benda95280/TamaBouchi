#ifndef SCENE_ACTION_H
#define SCENE_ACTION_H

#include "../BaseGameScene.h"
#include "ActionGraphics.h" 
#include "Localization.h" 
#include "../../Helper/GraphicAssetTypes.h"
#include "../../Animator.h"

// Forward Declarations
class Renderer;

enum class ActionMenuContext {
    MAIN,
    CLEANING,
    MEDICINE
};

enum class GridAction {
    NONE,
    GOTO_CLEANING_MENU,
    GOTO_MEDICINE_MENU,
    GOTO_PLAY_MENU,      
    FEEDING,
    PLAYING,             
    SLEEP,
    BACK_TO_MAIN, 
    CLEANING_DOUCHE,
    CLEANING_TOILET,
    CLEANING_BROSSE,
    CLEANING_PAPIER,
    CLEANING_DENTIFRICE,
    CLEANING_SERVIETTE,
    MEDICINE_FIOLE,
    MEDICINE_SERINGUE,
    MEDICINE_PANSEMENT,
    MEDICINE_BANDAGE,
    MEDICINE_GELULE,
    MEDICINE_THERMOMETRE,
    PLACEHOLDER_5, 
    PLACEHOLDER_6,
    PLACEHOLDER_7,
    PLACEHOLDER_8
};

struct ActionGridItem {
    const GraphicAssetData* asset = nullptr;
    GridAction action = GridAction::NONE; 

    ActionGridItem(const GraphicAssetData* assetData = nullptr, GridAction act = GridAction::NONE)
        : asset(assetData), action(act) {}
};


class SceneAction : public BaseGameScene {
public:
    SceneAction();
    ~SceneAction() override; 

    void onSceneInit() override;
    void onSceneEnter() override;
    void onSceneExit() override;
    void onSceneUpdate(unsigned long deltaTime) override;
    void onSceneDraw(Renderer& renderer) override; 

    void registerSceneInputs() override;


private:
    static const int GRID_COLS = 4;
    static const int GRID_ROWS = 2;
    static const int GRID_ICON_WIDTH = ACTION_ICON_WIDTH; 
    static const int GRID_ICON_HEIGHT = ACTION_ICON_HEIGHT; 
    static const int GRID_TOTAL_ICONS = GRID_COLS * GRID_ROWS;

    ActionMenuContext _currentContext = ActionMenuContext::MAIN; 
    ActionGridItem _gridItems[GRID_TOTAL_ICONS];                 
    int _selectedCol = 0;
    int _selectedRow = 0;
    StringKey _hoveredItemNameKey = StringKey::ACTION_TITLE; 

    Animator _clickAnimation; 
    GridAction _pendingAction;                 
    int _animatingIconIndex; 
    void moveSelection(int colDelta, int rowDelta);
    void setupGridForContext(ActionMenuContext context);
    void switchToContext(ActionMenuContext context);
    bool handleContextNavigation(GridAction action);
    void performGridAction(GridAction action);           
    void updateHoveredItemName();                        
    StringKey getActionNameKey(GridAction action);
    bool applyMedicine(GameStats* gs, const char* logName, bool canCure, uint8_t healthGain,
                       uint8_t happinessGain, const char* curedMsg, const char* curedLog);       

    void doCleaningDouche(GameStats* gs);
    bool doCleaningToilet(GameStats* gs); 
    void doCleaningBrosse(GameStats* gs);
    void doCleaningPapier(GameStats* gs);
    void doCleaningDentifrice(GameStats* gs);
    void doCleaningServiette(GameStats* gs);
    bool doMedicineFiole(GameStats* gs);
    bool doMedicineSeringue(GameStats* gs);
    void doMedicinePansement(GameStats* gs);
    void doMedicineBandage(GameStats* gs);
    bool doMedicineGelule(GameStats* gs);
    void doMedicineThermometre(GameStats* gs);

    void onNavLeft();
    void onNavRight();
    void onSelect();
    void onLongPressExit(); 


    void drawGrid(Renderer& renderer);
    void drawSelector(Renderer& renderer);
    void drawHoverText(Renderer& renderer);
};

#endif // SCENE_ACTION_H
