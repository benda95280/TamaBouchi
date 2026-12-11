#ifndef FADE_CONTROLLER_H
#define FADE_CONTROLLER_H

#include <Arduino.h>

class FadeController {
public:
    void startFadeOut(unsigned long duration);
    void startFadeIn(unsigned long duration);
    bool update(unsigned long currentTime);
    float getProgress() const;
    bool isFadingOut() const { return _isFadingOut; }
    bool isFadingIn() const { return _isFadingIn; }

private:
    bool _isFadingOut = false;
    bool _isFadingIn = false;
    unsigned long _fadeOutStart = 0;
    unsigned long _fadeInStart = 0;
    unsigned long _fadeOutDuration = 0;
    unsigned long _fadeInDuration = 0;
    float _progress = 0.0f;
};

#endif