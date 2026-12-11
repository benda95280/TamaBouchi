#include "HardwareInputController.h"
#include "InputManager.h"
#include "EDGE.h"
#include "System/GameContext.h"
#include "GlobalMappings.h"
#include "DebugUtils.h"

HardwareInputController::HardwareInputController() {
}

void HardwareInputController::init(
    GameContext* context,
    std::function<void()> activityCallback 
    ) {
    _context = context;
    _onActivityCallback = activityCallback; 

    // Initialize pull-up resistors for hardware stability
    pinMode(VIRTUAL_BTN_OK, INPUT_PULLUP);
    pinMode(PHYSICAL_UP_BUTTON_PIN, INPUT_PULLUP);
    pinMode(PHYSICAL_DOWN_BUTTON_PIN, INPUT_PULLUP);

    // Initialize physical buttons
    _btnOk.init(VIRTUAL_BTN_OK, true);
    _btnUp.init(PHYSICAL_UP_BUTTON_PIN, true);
    _btnDown.init(PHYSICAL_DOWN_BUTTON_PIN, true);

    debugPrint(DebugFeature::HARDWARE_INPUT, "HardwareInputController Initialized with activity callback.");
}

void HardwareInputController::update(unsigned long currentTime) {
    if (!_context || !_context->inputManager) return;

    // Poll current states
    _btnOk.poll(currentTime);
    _btnUp.poll(currentTime);
    _btnDown.poll(currentTime);

    bool activityDetected = false;

    // --- OK Button Logic ---
    _btnOk.onTransition(currentTime);
    if (_btnOk.justPressed()) {
        _context->inputManager->processButtonEvent(EDGE_Button::OK, EDGE_Event::PRESS);
        activityDetected = true;
    }
    if (_btnOk.isLongPress(currentTime)) {
        _context->inputManager->processButtonEvent(EDGE_Button::OK, EDGE_Event::LONG_PRESS);
        _btnOk.markClickFired();
        activityDetected = true;
    } else if (_btnOk.justReleased()) {
        _context->inputManager->processButtonEvent(EDGE_Button::OK, EDGE_Event::RELEASE);
        if (!_btnOk.clickFired) {
            _context->inputManager->processButtonEvent(EDGE_Button::OK, EDGE_Event::CLICK);
        }
        activityDetected = true;
    }

    // --- UP Button Logic ---
    _btnUp.onTransition(currentTime);
    if (_btnUp.justPressed()) {
        _context->inputManager->processButtonEvent(EDGE_Button::UP, EDGE_Event::PRESS);
        activityDetected = true;
    }
    if (_btnUp.justReleased()) {
        _context->inputManager->processButtonEvent(EDGE_Button::UP, EDGE_Event::RELEASE);
        _context->inputManager->processButtonEvent(EDGE_Button::UP, EDGE_Event::CLICK);
        activityDetected = true;
    }

    // --- DOWN Button Logic ---
    _btnDown.onTransition(currentTime);
    if (_btnDown.justPressed()) {
        _context->inputManager->processButtonEvent(EDGE_Button::DOWN, EDGE_Event::PRESS);
        activityDetected = true;
    }
    if (_btnDown.justReleased()) {
        _context->inputManager->processButtonEvent(EDGE_Button::DOWN, EDGE_Event::RELEASE);
        _context->inputManager->processButtonEvent(EDGE_Button::DOWN, EDGE_Event::CLICK);
        activityDetected = true;
    }

    if (activityDetected && _onActivityCallback) {
        _onActivityCallback();
    }
}
