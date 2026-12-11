#ifndef HARDWARE_INPUT_CONTROLLER_H
#define HARDWARE_INPUT_CONTROLLER_H

#include "System/GameContext.h"
#include "SimpleButton.h"
#include <Arduino.h>
#include <functional>

class HardwareInputController
{
public:
    HardwareInputController();
    void init(GameContext* context, std::function<void()> activityCallback);
    
    /**
     * @brief Poll hardware buttons and process events.
     * @param currentTime Current time in milliseconds.
     */
    void update(unsigned long currentTime);

private:
    GameContext* _context = nullptr;
    std::function<void()> _onActivityCallback;

    // Encapsulated hardware buttons
    SimpleButton _btnOk;
    SimpleButton _btnUp;
    SimpleButton _btnDown;
};

#endif // HARDWARE_INPUT_CONTROLLER_H
