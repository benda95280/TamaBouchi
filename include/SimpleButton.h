#pragma once

#include <Arduino.h>

struct SimpleButton {
    gpio_num_t pin;
    bool activeLow;
    unsigned long lastDebounceTime = 0;
    unsigned long pressStartTime = 0;
    bool lastRawState = false;
    bool stableState = false;
    bool prevStableState = false;
    bool clickFired = false;

    static const unsigned long DEBOUNCE_MS = 20;
    static const unsigned long LONG_PRESS_MS = 800;

    void init(gpio_num_t p, bool actLow) {
        pin = p;
        activeLow = actLow;
        lastRawState = readRaw();
        stableState = lastRawState;
        prevStableState = stableState;
    }

    bool readRaw() const {
        if (pin == GPIO_NUM_NC) return false;
        // Use ESP-IDF gpio_get_level for faster direct register reading than digitalRead
        bool raw = gpio_get_level(pin);
        return activeLow ? !raw : raw;
    }

    void poll(unsigned long now) {
        bool raw = readRaw();
        if (raw != lastRawState) {
            lastDebounceTime = now;
            lastRawState = raw;
        }
        if ((now - lastDebounceTime) > DEBOUNCE_MS) {
            prevStableState = stableState;
            stableState = raw;
        }
    }

    bool justPressed() const { return stableState && !prevStableState; }
    bool justReleased() const { return !stableState && prevStableState; }
    bool isHeld() const { return stableState; }
    bool isLongPress(unsigned long now) const {
        return stableState && !clickFired && (now - pressStartTime) >= LONG_PRESS_MS;
    }

    void markClickFired() { clickFired = true; }

    void onTransition(unsigned long now) {
        if (justPressed()) {
            pressStartTime = now;
            clickFired = false;
        }
    }
};
