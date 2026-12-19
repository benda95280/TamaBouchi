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
    ActivityCallback activityCallback
    ) {
    _context = context;
    _onActivityCallback = activityCallback; 

    // Initialize pull-up resistors for hardware stability.
    // Note: On ESP32, GPIO 34 and 35 are input-only with no internal pull-ups;
    // external pull-up resistors are required on those lines.
    pinMode(VIRTUAL_BTN_OK, INPUT_PULLUP);
    pinMode(PHYSICAL_UP_BUTTON_PIN, INPUT);
    pinMode(PHYSICAL_DOWN_BUTTON_PIN, INPUT);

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

    activityDetected |= processSimpleButton(_btnUp, EDGE_Button::UP, currentTime);
    activityDetected |= processSimpleButton(_btnDown, EDGE_Button::DOWN, currentTime);

    if (activityDetected && _onActivityCallback) {
        _onActivityCallback();
    }
}

bool HardwareInputController::processSimpleButton(SimpleButton& btn, EDGE_Button edgeBtn, unsigned long currentTime) {
    bool activity = false;
    btn.onTransition(currentTime);
    if (btn.justPressed()) {
        _context->inputManager->processButtonEvent(edgeBtn, EDGE_Event::PRESS);
        activity = true;
    }
    if (btn.justReleased()) {
        _context->inputManager->processButtonEvent(edgeBtn, EDGE_Event::RELEASE);
        _context->inputManager->processButtonEvent(edgeBtn, EDGE_Event::CLICK);
        activity = true;
    }
    return activity;
}
