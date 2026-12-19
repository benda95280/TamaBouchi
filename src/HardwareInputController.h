#ifndef HARDWARE_INPUT_CONTROLLER_H
#define HARDWARE_INPUT_CONTROLLER_H

#include "System/GameContext.h"
#include "InputManager.h"
#include "SimpleButton.h"
#include <Arduino.h>

class HardwareInputController
{
public:
    using ActivityCallback = void (*)();
    HardwareInputController();
    void init(GameContext* context, ActivityCallback activityCallback);
    
    /**
     * @brief Poll hardware buttons and process events.
     * @param currentTime Current time in milliseconds.
     */
    void update(unsigned long currentTime);

private:
    GameContext* _context = nullptr;
    ActivityCallback _onActivityCallback = nullptr;

    // Encapsulated hardware buttons
    SimpleButton _btnOk;
    SimpleButton _btnUp;
    SimpleButton _btnDown;

    bool processSimpleButton(SimpleButton& btn, EDGE_Button edgeBtn, unsigned long currentTime);
};

#endif // HARDWARE_INPUT_CONTROLLER_H
