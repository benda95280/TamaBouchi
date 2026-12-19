#include "FadeController.h"

void FadeController::startFadeOut(unsigned long duration) {
    if (_isFadingOut) return;
    _isFadingIn = false;
    _isFadingOut = true;
    _fadeOutStart = millis();
    _fadeOutDuration = duration;
    _progress = 0.0f;
}

void FadeController::startFadeIn(unsigned long duration) {
    if (_isFadingIn) return;
    _isFadingOut = false;
    _isFadingIn = true;
    _fadeInStart = millis();
    _fadeInDuration = duration;
    _progress = 0.0f;
}

bool FadeController::update(unsigned long currentTime) {
    if (_isFadingOut) {
        unsigned long elapsed = currentTime - _fadeOutStart;
        if (_fadeOutDuration == 0 || elapsed >= _fadeOutDuration) {
            _progress = 1.0f;
            _isFadingOut = false;
        } else {
            _progress = (float)elapsed / (float)_fadeOutDuration;
        }
        return true;
    }
    if (_isFadingIn) {
        unsigned long elapsed = currentTime - _fadeInStart;
        if (_fadeInDuration == 0 || elapsed >= _fadeInDuration) {
            _progress = 1.0f;
            _isFadingIn = false;
        } else {
            _progress = (float)elapsed / (float)_fadeInDuration;
        }
        return true;
    }
    return false;
}

float FadeController::getProgress() const {
    return _progress;
}