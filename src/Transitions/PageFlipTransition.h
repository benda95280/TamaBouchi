#pragma once
#include <SceneTransition.h>
#include <Renderer.h>
#include <Scene.h>
#include <U8g2lib.h>
#include <string.h>
#include <math.h>
#include "../GlobalMappings.h"
#include "../Helper/FastDraw.h"

class PageFlipTransition : public SceneTransition {
private:
    uint8_t _snapshotBuffer[SCREEN_BUFFER_SIZE];
    float _progress = 0.0f;
    float _speed;
    bool _outgoingCaptured = false;

public:
    PageFlipTransition(float speed = 1.5f) : _speed(speed) {}

    bool shouldUpdateOutgoing() const override { return false; }

    void begin(Scene* outgoing, Scene* incoming) override {
        _progress = 0.0f;
        _outgoingCaptured = false;
    }

    bool update(unsigned long dt) override {
        _progress += (dt / 1000.0f) * _speed;
        return (_progress >= 1.0f);
    }

    void draw(Renderer& renderer, Scene* outgoing, Scene* incoming) override {
        U8G2* u8g2 = static_cast<U8G2*>(renderer.getNativeDisplay());
        if (!u8g2) return;

        int w_disp = u8g2->getDisplayWidth();
        int h_disp = u8g2->getDisplayHeight();
        if (w_disp != SCREEN_WIDTH || h_disp != SCREEN_HEIGHT) return;

        uint8_t* liveBuffer = u8g2->getBufferPtr();

        float angle = 0.0f;
        const uint8_t* srcBuffer = nullptr;

        if (_progress < 0.5f) {
            if (!_outgoingCaptured) {
                if (outgoing) outgoing->draw(renderer);
                memcpy(_snapshotBuffer, liveBuffer, SCREEN_BUFFER_SIZE);
                _outgoingCaptured = true;
            }

            srcBuffer = _snapshotBuffer;
            angle = _progress * 2.0f * HALF_PI_F;
        } else {
            if (incoming) incoming->draw(renderer);

            // FIX: Reused existing _snapshotBuffer instead of allocating 1KB on the execution stack
            memcpy(_snapshotBuffer, liveBuffer, SCREEN_BUFFER_SIZE);
            srcBuffer = _snapshotBuffer;
            angle = (1.0f - _progress) * 2.0f * HALF_PI_F;
        }

        FastDraw::applyPageFlip3D(std::span<uint8_t>(liveBuffer, SCREEN_BUFFER_SIZE), std::span<const uint8_t>(srcBuffer, SCREEN_BUFFER_SIZE), w_disp, h_disp, angle);
    }
};
