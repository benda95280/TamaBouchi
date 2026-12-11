#include "_3JourneyWithinScene.h"
#include "SceneManager.h"
#include "InputManager.h"
#include "Renderer.h"
#include "GameStats.h"
#include "SerialForwarder.h"
#include "Localization.h"
#include "GlobalMappings.h"
#include <cmath>
#include <vector>
#include <limits>
#include "../../Helper/EffectsManager.h"
#include "../../ParticleSystem.h"
#include "../../DebugUtils.h"
#include "DialogKeys.h"
#include "../../Helper/Geometry.h"
#include "../../Helper/TrigUtils.h"
#include "../../Helper/PhysicsUtils.h"

const float _3JourneyWithinScene::_gatePositions[GATE_COUNT] = {
    _3JourneyWithinScene::TARGET_PROGRESS * 0.33f,
    _3JourneyWithinScene::TARGET_PROGRESS * 0.66f};

float normalizeAngleLocal_S3(float angle)
{
    while (angle <= -PI_F)
        angle += TWO_PI_F;
    while (angle > PI_F)
        angle -= TWO_PI_F;
    return angle;
}

_3JourneyWithinScene::_3JourneyWithinScene()
{
    debugPrint(DebugFeature::SCENES, "_3JourneyWithinScene constructor: Initializing noise generators...");
    _zoneNoise.SetNoiseType(FastNoiseLite::NoiseType_OpenSimplex2S);
    _zoneNoise.SetFrequency(0.025f);
    _zoneNoise.SetSeed(esp_random());
    _currentNoise.SetNoiseType(FastNoiseLite::NoiseType_Perlin);
    _currentNoise.SetFrequency(0.08f);
    _currentNoise.SetSeed(esp_random());
    _thicketElementNoise.SetNoiseType(FastNoiseLite::NoiseType_Cellular);
    _thicketElementNoise.SetFrequency(0.15f);
    _thicketElementNoise.SetCellularDistanceFunction(FastNoiseLite::CellularDistanceFunction_Hybrid);
    _thicketElementNoise.SetCellularReturnType(FastNoiseLite::CellularReturnType_CellValue);
    _thicketElementNoise.SetSeed(esp_random());
    debugPrint(DebugFeature::SCENES, "_3JourneyWithinScene constructor DONE");
}

_3JourneyWithinScene::~_3JourneyWithinScene()
{
    debugPrint(DebugFeature::SCENES, "_3JourneyWithinScene destroyed");
}

void _3JourneyWithinScene::onSceneInit()
{
    debugPrint(DebugFeature::SCENES, "_3JourneyWithinScene::init");
}

void _3JourneyWithinScene::registerSceneInputs()
{
    auto btn1Action = [this](){
        if (_currentPhase != JourneyPhase::AT_GATE_QTE) this->handleButton1(millis());
        else this->handleQTEInput(QTEButton::LEFT); };

    auto btn2Action = [this](){
        if (_currentPhase != JourneyPhase::AT_GATE_QTE) this->handleButton2(millis());
        else this->handleQTEInput(QTEButton::RIGHT); };

    auto btn3Action = [this](){
        if (_currentPhase != JourneyPhase::AT_GATE_QTE) this->handleButton3(millis());
        else this->handleQTEInput(QTEButton::OK); };

    for (auto evt : {EDGE_Event::PRESS, EDGE_Event::CLICK}) {
        registerInput(EDGE_Button::LEFT, evt, btn1Action, DLG_KEY_UP);
        registerInput(EDGE_Button::UP,   evt, btn1Action, DLG_KEY_UP);

        registerInput(EDGE_Button::RIGHT, evt, btn2Action, DLG_KEY_DOWN);
        registerInput(EDGE_Button::DOWN,  evt, btn2Action, DLG_KEY_DOWN);

        registerInput(EDGE_Button::OK, evt, btn3Action, DLG_KEY_OK);
    }
    registerInput(EDGE_Button::OK, EDGE_Event::LONG_PRESS,[](){}, DLG_KEY_CANCEL);
}
void _3JourneyWithinScene::onSceneEnter()
{
    debugPrint(DebugFeature::SCENES, "_3JourneyWithinScene::onEnter");
    _instructionsShown = false;
    _zoneNoise.SetSeed(esp_random());
    _currentNoise.SetSeed(esp_random());
    _thicketElementNoise.SetSeed(esp_random());
    debugPrint(DebugFeature::SCENES, "  Noise re-seeded.");

    updateNoiseMaps(); // Pre-compute

    Renderer &r = *_gameContext->renderer;
    _playerX = r.getWidth() / 2.0f;
    _playerY = r.getHeight() / 2.0f;
    debugPrintf(DebugFeature::SCENES, "  Player Start: (%.1f, %.1f) in %dx%d space. Renderer: %p\r\n", _playerX, _playerY, r.getWidth(), r.getHeight(), &r);
    _playerAngle = -HALF_PI_F;
    _playerVX = 0.0f;
    _playerVY = 0.0f;
    _journeyProgress = 0.0f;
    _currentPhase = JourneyPhase::CALM_FLOW;
    _phaseTransitionGraceTime = 0;
    _noiseOffsetX = (float)random(0, 20000) / 100.0f;
    _noiseOffsetY = (float)random(0, 20000) / 100.0f;
    _backgroundScrollX = 0.0f;
    _backgroundScrollY = 0.0f;
    _lastUpdateTime = millis();
    debugPrintf(DebugFeature::SCENES, "  Initial Noise Offsets: X=%.2f, Y=%.2f. Scroll: X=%.1f, Y=%.1f\r\n", _noiseOffsetX, _noiseOffsetY, _backgroundScrollX, _backgroundScrollY);
    _isBoosting = false;
    _boostEndTime = 0;
    _boostCooldownTime = 0;
    for (int i = 0; i < GATE_COUNT; ++i)
    {
        _gateActive[i] = false;
        _gatePassed[i] = false;
    }
    _qteCurrentStep = 0;
    if (getDialogBox())
    {
        getDialogBox()->show();
        getDialogBox()->addText(loc(StringKey::PREQUEL_STAGE3_TITLE)).addText("\n")
                    .addText(loc(StringKey::PREQUEL_STAGE3_INST_LINE1)).addText("\n")
                    .addText(loc(StringKey::PREQUEL_STAGE3_INST_LINE2)).addText("\n")
                    .addText(loc(StringKey::PREQUEL_STAGE3_INST_LINE3));
    }
    else
    {
        _instructionsShown = true;
    }
    if (getEffectsManager())
    { 
    }
    if (getParticleSystem())
        getParticleSystem()->reset();
    U8G2 *u8g2 = _gameContext->display;
    u8g2->setFont(FONT_SMALL);
    u8g2->setDrawColor(1);
    u8g2->setFontPosTop();
    debugPrint(DebugFeature::SCENES, "  U8G2 font and color reset in onEnter.");
}

void _3JourneyWithinScene::updateNoiseMaps() {
    // Map strictly to the Step 4 rendering resolution
    _zoneCache.precompute(_zoneNoise, 4.0f * 0.015f);
    _currentCache.precompute(_currentNoise, 4.0f * 0.05f);
    _thicketCache.precompute(_thicketElementNoise, 4.0f * 0.3f);
}

void _3JourneyWithinScene::onSceneExit()
{
    debugPrint(DebugFeature::SCENES, "_3JourneyWithinScene::onExit");
}

void _3JourneyWithinScene::onSceneUpdate(unsigned long deltaTime)
{
    unsigned long currentTime = millis();
    float dt = (currentTime - _lastUpdateTime) / 1000.0f;
    if (dt <= 0.001f)
        dt = 0.016f;
    _lastUpdateTime = currentTime;

    if (!_instructionsShown)
        return;

    if (getEffectsManager())
        getEffectsManager()->update(currentTime);
    if (getParticleSystem())
        getParticleSystem()->update(currentTime, deltaTime);
    if (_isBoosting && currentTime >= _boostEndTime)
    {
        _isBoosting = false;
    }
    if (_phaseTransitionGraceTime > 0 && currentTime >= _phaseTransitionGraceTime)
    {
        _phaseTransitionGraceTime = 0;
        debugPrint(DebugFeature::SCENES, "  Phase transition grace period ended.");
    }
    if (_currentPhase == JourneyPhase::GATE_OPENING)
    {
        if (currentTime >= _gateAnimEndTime)
        {
            _currentPhase = _phaseBeforeGate;
        }
        else
        {
            return;
        }
    }
    else if (_currentPhase == JourneyPhase::AT_GATE_QTE)
    {
        updateGateQTE(currentTime, dt);
        return;
    }
    else if (_currentPhase == JourneyPhase::STAGE_COMPLETE_ANIM)
    {
        if (currentTime >= _gateAnimEndTime)
        {
            completeStage();
        }
        return;
    }
    
    static unsigned long lastZoneCheck = 0;
    if (currentTime - lastZoneCheck >= 200) { 
        checkZoneTransition();
        lastZoneCheck = currentTime;
    }

    switch (_currentPhase)
    {
    case JourneyPhase::CALM_FLOW:
        updateCurrentRiding(currentTime, dt);
        break;
    case JourneyPhase::THICKET:
        updateThicketNavigation(currentTime, dt);
        break;
    case JourneyPhase::RAPID_CURRENT:
        updateRapidCurrent(currentTime, dt);
        break;
    default:
        break;
    }
    applyPhysics(dt);
    if (_currentPhase != JourneyPhase::AT_GATE_QTE && _currentPhase != JourneyPhase::GATE_OPENING)
    {
        float speedFactor = 1.0f;
        if (_currentPhase == JourneyPhase::THICKET)
            speedFactor = 0.5f;
        else if (_currentPhase == JourneyPhase::RAPID_CURRENT && _phaseTransitionGraceTime == 0)
            speedFactor = 1.5f;
        else if (_currentPhase == JourneyPhase::RAPID_CURRENT && _phaseTransitionGraceTime > 0)
            speedFactor = 0.75f;
        if (_isBoosting && (_currentPhase == JourneyPhase::CALM_FLOW || _currentPhase == JourneyPhase::RAPID_CURRENT))
            speedFactor *= 1.8f;
        _journeyProgress += PROGRESS_PER_SECOND_BASE * dt * speedFactor;
        _backgroundScrollX += _playerVX * dt * 0.05f;
        _backgroundScrollY += _playerVY * dt * 0.05f;
    }
    for (int i = 0; i < GATE_COUNT; ++i)
    {
        if (!_gatePassed[i] && !_gateActive[i] && _journeyProgress >= _gatePositions[i])
        {
            triggerGate(i, currentTime);
            break;
        }
    }
    if (_journeyProgress >= TARGET_PROGRESS && _currentPhase != JourneyPhase::STAGE_COMPLETE_ANIM)
    {
        _currentPhase = JourneyPhase::STAGE_COMPLETE_ANIM;
        _gateAnimEndTime = currentTime + 1500;
        debugPrint(DebugFeature::SCENES, "Stage 3: Reached target progress, starting completion anim.");
    }
}

void _3JourneyWithinScene::applyPhysics(float dt)
{
    float currentDrag = DRAG_FACTOR;
    if (_currentPhase == JourneyPhase::THICKET)
        currentDrag = THICKET_DRAG;
    
    // [OPTIMIZATION] Replace heavy powf with linear Taylor approximation (1.0 - (1.0 - drag) * dt_normalized)
    // Clamp the frame time to prevent severe velocity inversion during massive lag spikes
    float dt_capped = std::min(dt, 0.1f);
    float dragMultiplier = 1.0f - (1.0f - currentDrag) * (dt_capped * 60.0f);
    dragMultiplier = std::max(0.0f, dragMultiplier); // Failsafe against negative drag
    _playerVX *= dragMultiplier;
    _playerVY *= dragMultiplier;
    
    if (fabsf(_playerVX) < 0.001f)
        _playerVX = 0.0f;
    if (fabsf(_playerVY) < 0.001f)
        _playerVY = 0.0f;
    if (_gameContext && _gameContext->renderer)
    {
        Renderer &r = *_gameContext->renderer;
        Geometry::Rect bounds = {PLAYER_RADIUS, PLAYER_RADIUS, (float)r.getWidth() - PLAYER_RADIUS * 2, (float)r.getHeight() - PLAYER_RADIUS * 2};
        uint8_t hitMask = PhysicsUtils::applyVelocityAndBounce(_playerX, _playerY, _playerVX, _playerVY, bounds, 0.1f, dt * 60.0f);
        
        if (hitMask != PhysicsUtils::NONE && getEffectsManager())
        {
            int shakeDuration = (_currentPhase == JourneyPhase::RAPID_CURRENT) ? 100 : 60;
            if (!getEffectsManager()->isShaking())
                getEffectsManager()->triggerScreenShake(1, shakeDuration);
        }
    }
}

void _3JourneyWithinScene::checkZoneTransition() {
    Renderer &r = *_gameContext->renderer;
    float scrollFactor = 0.05f;
    
    int shiftX = (int)((_noiseOffsetX - _backgroundScrollX * scrollFactor) / 4.0f);
    int shiftY = (int)((_noiseOffsetY - _backgroundScrollY * scrollFactor) / 4.0f);
    float zoneVal = ((float)_zoneCache.get((int)(_playerX / 4) + shiftX, (int)(_playerY / 4) + shiftY) / 127.5f) - 1.0f;

    JourneyPhase newPhase = JourneyPhase::CALM_FLOW;
    if (zoneVal < THICKET_NOISE_THRESHOLD)
    {
        newPhase = JourneyPhase::THICKET;
    }
    else if (zoneVal > RAPID_NOISE_THRESHOLD)
    {
        newPhase = JourneyPhase::RAPID_CURRENT;
    }
    if (_currentPhase == JourneyPhase::AT_GATE_QTE || _currentPhase == JourneyPhase::GATE_OPENING || _currentPhase == JourneyPhase::STAGE_COMPLETE_ANIM)
    {
        return;
    }
    if (newPhase != _currentPhase)
    {
        debugPrintf(DebugFeature::SCENES, "Phase transition: %d -> %d (Noise: %.2f)\r\n", (int)_currentPhase, (int)newPhase, zoneVal);
        JourneyPhase oldPhase = _currentPhase;
        _currentPhase = newPhase;
        _phaseTransitionGraceTime = millis() + PHASE_TRANSITION_GRACE_MS;
        if (getParticleSystem())
        {
            int numParticles = 15;
            float speed = 0.8f;
            unsigned long lifetime = 400;
            char pChar = '*';
            const uint8_t *pFont = (_gameContext && _gameContext->defaultFont) ? _gameContext->defaultFont : FONT_MEDIUM; // Use context defaultFont

            if (_currentPhase == JourneyPhase::THICKET)
            {
                _playerVX *= 0.1f;
                _playerVY *= 0.1f;
                pChar = '#';
                pFont = FONT_SMALL;
                speed = 0.4f;
                lifetime = 600;
            }
            else if (_currentPhase == JourneyPhase::RAPID_CURRENT)
            {
                pChar = '>';
                speed = 1.5f;
                lifetime = 250;
            }
            else if (_currentPhase == JourneyPhase::CALM_FLOW && oldPhase != JourneyPhase::CALM_FLOW)
            {
                pChar = '~';
                pFont = FONT_MEDIUM;
                speed = 0.3f;
                lifetime = 700;
                numParticles = 25;
            }
            for (int i = 0; i < numParticles; ++i)
            {
                float angle = random(0, 360) * (PI_F / 180.0f);
                getParticleSystem()->spawnParticle(_playerX, _playerY, TrigUtils::fastCos(angle) * speed, TrigUtils::fastSin(angle) * speed, lifetime, pChar, pFont);
            }
        }
        if (getEffectsManager())
            getEffectsManager()->triggerScreenShake(1, 150);
    }
}

void _3JourneyWithinScene::updateCurrentRiding(unsigned long currentTime, float dt) {
    float currentForceScale = CALM_FORCE_MAGNITUDE;
    if (_phaseTransitionGraceTime > 0 && currentTime < _phaseTransitionGraceTime) currentForceScale *= 0.5f;
    
    int shiftX = (int)((_noiseOffsetX - _backgroundScrollX * 0.05f) / 4.0f);
    int shiftY = (int)((_noiseOffsetY - _backgroundScrollY * 0.05f) / 4.0f);
    int timeShift = (int)(currentTime * 0.002f / 4.0f); 
    
    float angle = ((float)_currentCache.get((int)(_playerX / 4) + shiftX + timeShift, (int)(_playerY / 4) + shiftY) / 127.5f - 1.0f) * TWO_PI_F;

    _playerVX += TrigUtils::fastCos(angle) * currentForceScale;
    _playerVY += TrigUtils::fastSin(angle) * currentForceScale;
    if (getParticleSystem() && random(100) < 5)
    {
        getParticleSystem()->spawnParticle(_playerX, _playerY, -_playerVX * 0.1f, -_playerVY * 0.1f, 300, '.', FONT_SMALL);
    }
}
void _3JourneyWithinScene::updateThicketNavigation(unsigned long currentTime, float dt)
{
    if (getParticleSystem() && random(100) < 8)
    {
        getParticleSystem()->spawnParticle(_playerX, _playerY, -_playerVX * 0.2f, -_playerVY * 0.2f, 200, 'o', FONT_SMALL, DrawMode::XOR);
    }
}
void _3JourneyWithinScene::updateRapidCurrent(unsigned long currentTime, float dt) {
    float currentForceScale = RAPID_FORCE_MAGNITUDE;
    if (_phaseTransitionGraceTime > 0 && currentTime < _phaseTransitionGraceTime) currentForceScale *= 0.3f;
    
    int shiftX = (int)((_noiseOffsetX - _backgroundScrollX * 0.05f) / 4.0f);
    int shiftY = (int)((_noiseOffsetY - _backgroundScrollY * 0.05f) / 4.0f);
    int timeShift = (int)(currentTime * 0.005f / 4.0f); // Rapids flow faster

    float angle = ((float)_currentCache.get((int)(_playerX / 4) + shiftX + timeShift, (int)(_playerY / 4) + shiftY) / 127.5f - 1.0f) * TWO_PI_F;

    _playerVX += TrigUtils::fastCos(angle) * currentForceScale;
    _playerVY += TrigUtils::fastSin(angle) * currentForceScale;
    // ... remainder untouched
}
void _3JourneyWithinScene::triggerGate(int gateIndex, unsigned long currentTime)
{
    if (gateIndex < 0 || gateIndex >= GATE_COUNT || _gateActive[gateIndex] || _gatePassed[gateIndex])
        return;
    debugPrintf(DebugFeature::SCENES, "Stage 3: Triggering Gate %d QTE.\r\n", gateIndex);
    _phaseBeforeGate = _currentPhase;
    _currentPhase = JourneyPhase::AT_GATE_QTE;
    _gateActive[gateIndex] = true;
    _qteCurrentStep = 0;
    generateQTESequence();
    _qteStepStartTime = currentTime;
    if (getEffectsManager())
        getEffectsManager()->triggerScreenShake(2, 200);
    if (getParticleSystem() && _gameContext && _gameContext->renderer)
    {
        Renderer &r = *_gameContext->renderer;
        for (int i = 0; i < 20; ++i)
        {
            getParticleSystem()->spawnParticle(r.getWidth() * 0.75f + random(-5, 6), random(0, r.getHeight()),
                                           ((float)random(-5, 6)) / 10.f, ((float)random(-15, 16)) / 10.f,
                                           500, ':', FONT_MEDIUM);
        }
    }
    if (getDialogBox())
    {
        getDialogBox()->showTemporary(loc(StringKey::PREQUEL_STAGE3_QTE_PROMPT), QTE_STEP_TIME_LIMIT_MS * QTE_SEQUENCE_LENGTH + 500);
    }
}
void _3JourneyWithinScene::generateQTESequence()
{
    for (int i = 0; i < QTE_SEQUENCE_LENGTH; ++i)
    {
        int r = random(3);
        if (r == 0)
            _qteSequence[i] = QTEButton::LEFT;
        else if (r == 1)
            _qteSequence[i] = QTEButton::RIGHT;
        else
            _qteSequence[i] = QTEButton::OK;
    }
}
void _3JourneyWithinScene::updateGateQTE(unsigned long currentTime, float dt)
{
    if (currentTime - _qteStepStartTime > QTE_STEP_TIME_LIMIT_MS)
    {
        debugPrint(DebugFeature::SCENES, "Stage 3: QTE step timed out. Failed gate.");
        if (getDialogBox())
            getDialogBox()->showTemporary(loc(StringKey::PREQUEL_STAGE3_GATE_FAILED), 1500);
        _journeyProgress -= GATE_PROGRESS_PENALTY;
        _journeyProgress = std::max(0.0f, _journeyProgress);
        _currentPhase = _phaseBeforeGate;
        for (int i = 0; i < GATE_COUNT; ++i)
            _gateActive[i] = false;
        if (getEffectsManager())
            getEffectsManager()->triggerScreenShake(3, 300);
        if (getParticleSystem())
        {
            for (int i = 0; i < 15; ++i)
            {
                getParticleSystem()->spawnParticle(_playerX, _playerY, ((float)random(-15, 16)) / 10.f, ((float)random(-15, 16)) / 10.f, 600, 'x', FONT_MEDIUM, DrawMode::XOR);
            }
        }
    }
}
void _3JourneyWithinScene::handleQTEInput(QTEButton pressedButton)
{
    if (_currentPhase != JourneyPhase::AT_GATE_QTE)
        return;
    unsigned long currentTime = millis();
    if (getDialogBox() && getDialogBox()->isActive())
        getDialogBox()->close();
    if (_qteCurrentStep < QTE_SEQUENCE_LENGTH && pressedButton == _qteSequence[_qteCurrentStep])
    {
        debugPrintf(DebugFeature::SCENES, "Stage 3: QTE Step %d Correct!\r\n", _qteCurrentStep);
        _qteCurrentStep++;
        _qteStepStartTime = currentTime;
        if (getParticleSystem())
        {
            getParticleSystem()->spawnParticle(_playerX, _playerY, 0, -0.5f, 200, '^', FONT_MEDIUM);
        }
        if (_qteCurrentStep >= QTE_SEQUENCE_LENGTH)
        {
            debugPrint(DebugFeature::SCENES, "Stage 3: QTE Success! Gate passed.");
            if (getDialogBox())
                getDialogBox()->showTemporary(loc(StringKey::PREQUEL_STAGE3_GATE_PASSED), 1000);
            for (int i = 0; i < GATE_COUNT; ++i)
            {
                if (_gateActive[i])
                    _gatePassed[i] = true;
                _gateActive[i] = false;
            }
            _currentPhase = JourneyPhase::GATE_OPENING;
            _gateAnimEndTime = currentTime + GATE_OPEN_ANIM_DURATION_MS;
            if (getEffectsManager())
                getEffectsManager()->triggerScreenShake(1, GATE_OPEN_ANIM_DURATION_MS - 50);
            if (getParticleSystem() && _gameContext && _gameContext->renderer)
            {
                Renderer &r = *_gameContext->renderer;
                for (int i = 0; i < 25; ++i)
                {
                    float angle = (float)i / 25.f * TWO_PI_F;
                    getParticleSystem()->spawnParticle(r.getWidth() * 0.75f, _playerY + random(-10, 11),
                                                   TrigUtils::fastCos(angle) * 1.5f, TrigUtils::fastSin(angle) * 1.5f, 600, '*', FONT_MEDIUM);
                }
            }
        }
    }
    else
    {
        debugPrint(DebugFeature::SCENES, "Stage 3: QTE Step Failed.");
        if (getDialogBox())
            getDialogBox()->showTemporary(loc(StringKey::PREQUEL_STAGE3_GATE_FAILED), 1500);
        _journeyProgress -= GATE_PROGRESS_PENALTY;
        _journeyProgress = std::max(0.0f, _journeyProgress);
        _currentPhase = _phaseBeforeGate;
        for (int i = 0; i < GATE_COUNT; ++i)
            _gateActive[i] = false;
        if (getEffectsManager())
            getEffectsManager()->triggerScreenShake(3, 300);
        if (getParticleSystem())
        {
            for (int i = 0; i < 15; ++i)
            {
                getParticleSystem()->spawnParticle(_playerX, _playerY, ((float)random(-15, 16)) / 10.f, ((float)random(-15, 16)) / 10.f, 600, 'x', FONT_MEDIUM, DrawMode::XOR);
            }
        }
    }
}

void _3JourneyWithinScene::onSceneDraw(Renderer &renderer)
{
    U8G2 *u8g2 = _gameContext->display;
    int rOffsetX = renderer.getXOffset();
    int rOffsetY = renderer.getYOffset();
    if (getEffectsManager() && getEffectsManager()->isShaking())
    {
        getEffectsManager()->applyEffectOffset(rOffsetX, rOffsetY);
    }
    u8g2->setFont(FONT_SMALL);
    u8g2->setDrawColor(1);
    u8g2->setFontPosTop();
    drawBackgroundAndZones(renderer, rOffsetX, rOffsetY);
    if (_currentPhase != JourneyPhase::GATE_OPENING && _currentPhase != JourneyPhase::STAGE_COMPLETE_ANIM)
    {
        drawPlayer(renderer, rOffsetX, rOffsetY);
    }
    for (int i = 0; i < GATE_COUNT; ++i)
    {
        if (!_gatePassed[i])
        {
            drawGate(renderer, rOffsetX, rOffsetY, i);
        }
    }
    if (_currentPhase == JourneyPhase::AT_GATE_QTE)
    {
        drawQTEUI(renderer);
    }
    drawProgressBar(renderer);
    if (getParticleSystem())
        getParticleSystem()->draw();
    if (getDialogBox() && getDialogBox()->isActive())
    {
        getDialogBox()->draw();
    }
}

void _3JourneyWithinScene::drawBackgroundAndZones(Renderer &renderer, int rOffsetX, int rOffsetY) {
    if (!_gameContext || !_gameContext->display) return;
    U8G2 *u8g2 = _gameContext->display;
    float scrollFactor = 0.05f;
    uint8_t physicalWidth = u8g2->getDisplayWidth();
    uint8_t physicalHeight = u8g2->getDisplayHeight();
    unsigned long currentTime = millis();

    int shiftX_zone = (int)((_noiseOffsetX - _backgroundScrollX * scrollFactor) / 4.0f);
    int shiftY_zone = (int)((_noiseOffsetY - _backgroundScrollY * scrollFactor) / 4.0f);

    // FIX: Match resolution step to the Cache Scaling (4)
    for (int y_base = 0; y_base < renderer.getHeight(); y_base += 4) {
        for (int x_base = 0; x_base < renderer.getWidth(); x_base += 4) {
            int finalDrawX = rOffsetX + x_base;
            int finalDrawY = rOffsetY + y_base;
            if (finalDrawX + 2 < 0 || finalDrawX >= physicalWidth || finalDrawY + 2 < 0 || finalDrawY >= physicalHeight) continue;
            
            float zoneVal = ((float)_zoneCache.get((x_base / 4) + shiftX_zone, (y_base / 4) + shiftY_zone) / 127.5f) - 1.0f;

            if (zoneVal < THICKET_NOISE_THRESHOLD) {
                float thicketVal = ((float)_thicketCache.get((x_base / 4) + shiftX_zone, (y_base / 4) + shiftY_zone) / 127.5f) - 1.0f;
                if (thicketVal > 0.65f) u8g2->drawPixel(finalDrawX, finalDrawY);
                else if (thicketVal < -0.65f) u8g2->drawPixel(finalDrawX + 1, finalDrawY + 1);
            }
            else if (zoneVal > RAPID_NOISE_THRESHOLD) {
                int timeShift = (int)(currentTime * 0.005f / 4.0f);
                float currentAngle = ((float)_currentCache.get((x_base / 4) + shiftX_zone + timeShift, (y_base / 4) + shiftY_zone) / 127.5f - 1.0f) * TWO_PI_F;

                if (random(100) < 15) {
                    int len = random(3, 7);
                    int x2 = finalDrawX + (int)(TrigUtils::fastCos(currentAngle) * len);
                    int y2 = finalDrawY + (int)(TrigUtils::fastSin(currentAngle) * len);
                    if (Geometry::clipLine(finalDrawX, finalDrawY, x2, y2, 0, 0, renderer.getWidth() - 1, renderer.getHeight() - 1)) {
                        u8g2->drawLine(finalDrawX, finalDrawY, x2, y2);
                    }
                }
            } else {
                int timeShift = (int)(currentTime * 0.002f / 4.0f);
                float currentVal = ((float)_currentCache.get((x_base / 4) + shiftX_zone + timeShift, (y_base / 4) + shiftY_zone) / 127.5f) - 1.0f;

                if (currentVal > 0.55f) u8g2->drawPixel(finalDrawX, finalDrawY);
                else if (currentVal < -0.55f && random(100) < 5) u8g2->drawPixel(finalDrawX, finalDrawY);
            }
        }
    }
}
void _3JourneyWithinScene::drawPlayer(Renderer &renderer, int rOffsetX, int rOffsetY)
{
    if (!_gameContext || !_gameContext->display)
        return;
    U8G2 *u8g2 = _gameContext->display;
    int drawX = rOffsetX + static_cast<int>(roundf(_playerX));
    int drawY = rOffsetY + static_cast<int>(roundf(_playerY));
    uint8_t physicalWidth = u8g2->getDisplayWidth();
    uint8_t physicalHeight = u8g2->getDisplayHeight();
    int maxPlayerExtent = PLAYER_RADIUS + 3;
    if (drawX + maxPlayerExtent < 0 || drawX - maxPlayerExtent > physicalWidth ||
        drawY + maxPlayerExtent < 0 || drawY - maxPlayerExtent > physicalHeight)
    {
        return;
    }
    u8g2->setDrawColor(1);
    u8g2->drawDisc(drawX, drawY, PLAYER_RADIUS);
    // FIX: Prevent float precision degradation over time by utilizing modulo before conversion
    float pulse = fabsf(TrigUtils::fastSin((_gameContext->currentTime % 2000) * (TWO_PI_F / 2000.0f)));
    u8g2->drawCircle(drawX, drawY, PLAYER_RADIUS + (int)(pulse * 1.5f));
    if (_currentPhase == JourneyPhase::THICKET)
    {
        int lineEndX = drawX + static_cast<int>(roundf(TrigUtils::fastCos(_playerAngle) * (PLAYER_RADIUS + 2)));
        int lineEndY = drawY + static_cast<int>(roundf(TrigUtils::fastSin(_playerAngle) * (PLAYER_RADIUS + 2)));
        int cx1 = drawX, cy1 = drawY, cx2 = lineEndX, cy2 = lineEndY;
        if (Geometry::clipLine(cx1, cy1, cx2, cy2, 0, 0, renderer.getWidth() - 1, renderer.getHeight() - 1)) {
            u8g2->drawLine(cx1, cy1, cx2, cy2);
        }
    }
    if (_isBoosting)
    {
        u8g2->drawCircle(drawX, drawY, PLAYER_RADIUS + 2 + random(0, 2));
        if (getParticleSystem() && random(100) < 80)
        {
            getParticleSystem()->spawnParticle(_playerX, _playerY, -_playerVX * 0.7f, -_playerVY * 0.7f, 250, '*', FONT_MEDIUM, DrawMode::XOR);
        }
    }
}
void _3JourneyWithinScene::drawProgressBar(Renderer &renderer)
{
    if (!_gameContext || !_gameContext->display)
        return;
    U8G2 *u8g2 = _gameContext->display;
    int barWidth = renderer.getWidth() / 2;
    int barHeight = 5;
    int barX = renderer.getXOffset() + (renderer.getWidth() - barWidth) / 2;
    int barY = renderer.getYOffset() + renderer.getHeight() - barHeight - 2;
    float progressRatio = (_journeyProgress / TARGET_PROGRESS);
    progressRatio = std::max(0.0f, std::min(1.0f, progressRatio));
    int fillWidth = static_cast<int>(progressRatio * (barWidth - 2));
    fillWidth = std::max(0, std::min(fillWidth, barWidth - 2));
    u8g2->setDrawColor(1);
    u8g2->drawRFrame(barX, barY, barWidth, barHeight, 1);
    if (fillWidth > 0)
    {
        u8g2->drawRBox(barX + 1, barY + 1, fillWidth, barHeight - 2, 0);
    }
}
void _3JourneyWithinScene::drawGate(Renderer &renderer, int rOffsetX, int rOffsetY, int gateIndex)
{
    if (!_gameContext || !_gameContext->display || !_gameContext->renderer)
        return;
    U8G2 *u8g2 = _gameContext->display;
    Renderer &r_ref = *_gameContext->renderer;
    int logicalGateX = static_cast<int>(r_ref.getWidth() * 0.75f);
    int drawGateX = rOffsetX + logicalGateX;
    if (_currentPhase == JourneyPhase::GATE_OPENING && _gateActive[gateIndex])
    {
        unsigned long timeSinceOpenStart = millis() - (_gateAnimEndTime - GATE_OPEN_ANIM_DURATION_MS);
        float openProgress = (float)timeSinceOpenStart / GATE_OPEN_ANIM_DURATION_MS;
        openProgress = std::min(1.0f, openProgress);
        int openingGap = (int)(r_ref.getHeight() * openProgress * 1.2f);
        int halfGap = openingGap / 2;
        int gatePartHeight = r_ref.getHeight() / 2 - halfGap;
        u8g2->setDrawColor(1);
        if (gatePartHeight > 0)
            u8g2->drawRBox(drawGateX - 2, rOffsetY, 4, gatePartHeight, 1);
        if (gatePartHeight > 0)
            u8g2->drawRBox(drawGateX - 2, rOffsetY + r_ref.getHeight() - gatePartHeight, 4, gatePartHeight, 1);
    }
    else if (_gateActive[gateIndex])
    {
        u8g2->setDrawColor(1);
        unsigned long currentTick = millis() / 150;
        for (int y_local = 0; y_local < r_ref.getHeight(); y_local += 5)
        {
            int drawY = rOffsetY + y_local;
            if ((y_local / 5 + (int)currentTick) % 2 == 0)
                u8g2->drawBox(drawGateX - 2, drawY, 4, 3);
            else
                u8g2->drawFrame(drawGateX - 2, drawY, 4, 3);
        }
    }
}
void _3JourneyWithinScene::drawQTEUI(Renderer &renderer)
{
    if (!_gameContext || !_gameContext->display)
        return;
    U8G2 *u8g2 = _gameContext->display;
    int uiX = renderer.getXOffset() + renderer.getWidth() / 2;
    int uiY = renderer.getYOffset() + 8;
    u8g2->setFont(FONT_MEDIUM);
    int charSpacing = 8;
    for (int i = 0; i < QTE_SEQUENCE_LENGTH; ++i)
    {
        char btnChar = '?';
        switch (_qteSequence[i])
        {
        case QTEButton::LEFT:
            btnChar = '<';
            break;
        case QTEButton::RIGHT:
            btnChar = '>';
            break;
        case QTEButton::OK:
            btnChar = 'O';
            break;
        default:
            break;
        }
        int charX = uiX - (QTE_SEQUENCE_LENGTH * charSpacing / 2) + i * charSpacing;
        if (i == _qteCurrentStep)
        {
            u8g2->setDrawColor(1);
            u8g2->drawRBox(charX - 2, uiY - 2, u8g2->getStrWidth(&btnChar) + 4, u8g2->getMaxCharHeight() + 2, 1);
            u8g2->setDrawColor(0);
            u8g2->drawGlyph(charX, uiY, btnChar);
            u8g2->setDrawColor(1);
        }
        else if (i < _qteCurrentStep)
        {
            u8g2->setDrawColor(1);
            u8g2->drawGlyph(charX, uiY, '.');
        }
        else
        {
            u8g2->setDrawColor(1);
            u8g2->drawGlyph(charX, uiY, btnChar);
        }
    }
    unsigned long timeElapsedInStep = millis() - _qteStepStartTime;
    float timeProgress = (float)timeElapsedInStep / QTE_STEP_TIME_LIMIT_MS;
    int timeBarWidth = renderer.getWidth() / 2;
    int timeBarFill = (int)((1.0f - timeProgress) * (timeBarWidth - 2));
    timeBarFill = std::max(0, timeBarFill);
    u8g2->setDrawColor(1);
    u8g2->drawRFrame(renderer.getXOffset() + (renderer.getWidth() - timeBarWidth) / 2, uiY + 12, timeBarWidth, 5, 1);
    if (timeBarFill > 0)
        u8g2->drawRBox(renderer.getXOffset() + (renderer.getWidth() - timeBarWidth) / 2 + 1, uiY + 13, timeBarFill, 3, 0);
}

void _3JourneyWithinScene::completeStage()
{
    debugPrint(DebugFeature::SCENES, "_3JourneyWithinScene: Stage 3 Complete!");
    PrequelSceneBase::completeStage(PrequelStage::STAGE_3_JOURNEY_COMPLETE, 150, "PREQUEL_STAGE_4");
}

void _3JourneyWithinScene::handleButton1(unsigned long currentTime)
{
    if (!_instructionsShown) return; // ADD THIS
    if (_isBoosting && _currentPhase != JourneyPhase::THICKET)
        return;
    switch (_currentPhase)
    {
    case JourneyPhase::CALM_FLOW:
        _playerVX -= (CALM_STEER_FORCE * 1.5f);
        break;
    case JourneyPhase::THICKET:
        _playerX += TrigUtils::fastCos(_playerAngle) * THICKET_MOVE_SPEED;
        _playerY += TrigUtils::fastSin(_playerAngle) * THICKET_MOVE_SPEED;
        break;
    case JourneyPhase::RAPID_CURRENT:
        _playerVX -= _playerVX * RAPID_RESIST_FORCE * 1.5f;
        _playerVY -= _playerVY * RAPID_RESIST_FORCE * 1.5f;
        break;
    default:
        break;
    }
}
void _3JourneyWithinScene::handleButton2(unsigned long currentTime)
{
    if (!_instructionsShown) return; // ADD THIS
    if (_isBoosting && _currentPhase != JourneyPhase::THICKET)
        return;
    switch (_currentPhase)
    {
    case JourneyPhase::CALM_FLOW:
        _playerVX += (CALM_STEER_FORCE * 1.5f);
        break;
    case JourneyPhase::THICKET:
        _playerX -= TrigUtils::fastCos(_playerAngle) * THICKET_MOVE_SPEED * 0.6f;
        _playerY -= TrigUtils::fastSin(_playerAngle) * THICKET_MOVE_SPEED * 0.6f;
        break;
    case JourneyPhase::RAPID_CURRENT:
        _playerVX += (_playerVX > 0 ? -1 : 1) * RAPID_RESIST_FORCE * 0.75f;
        _playerVY += (_playerVY > 0 ? -1 : 1) * RAPID_RESIST_FORCE * 0.75f;
        break;
    default:
        break;
    }
}
void _3JourneyWithinScene::handleButton3(unsigned long currentTime)
{
    if (!_instructionsShown) return; // ADD THIS
    if (_isBoosting || currentTime < _boostCooldownTime)
        return;
    _isBoosting = true;
    _boostEndTime = currentTime + BOOST_DURATION_MS;
    _boostCooldownTime = _boostEndTime + BOOST_COOLDOWN_MS;
    if (getParticleSystem())
    {
        for (int i = 0; i < 10; ++i)
        {
            getParticleSystem()->spawnParticle(_playerX, _playerY,
                               ((float)random(-10, 11)) / 20.f - _playerVX * 0.5f,
                               ((float)random(-10, 11)) / 20.f - _playerVY * 0.5f,
                               250, '+', FONT_MEDIUM, DrawMode::Solid);
        }
    }
    switch (_currentPhase)
    {
    case JourneyPhase::CALM_FLOW:
    case JourneyPhase::RAPID_CURRENT:
    {
        float speedSq = _playerVX * _playerVX + _playerVY * _playerVY;
        float boostAngle = _playerAngle;
        if (speedSq > 0.0001f)
        {
            boostAngle = TrigUtils::fastAtan2(_playerVY, _playerVX);
        }
        _playerVX += TrigUtils::fastCos(boostAngle) * BOOST_FORCE_MAGNITUDE;
        _playerVY += TrigUtils::fastSin(boostAngle) * BOOST_FORCE_MAGNITUDE;
    }
    break;
    case JourneyPhase::THICKET:
        _playerAngle += radians(THICKET_ROTATE_SPEED_DEG * 10.0f);
        _playerAngle = normalizeAngleLocal_S3(_playerAngle);
        _playerX += TrigUtils::fastCos(_playerAngle) * BOOST_NUDGE_THICKET;
        _playerY += TrigUtils::fastSin(_playerAngle) * BOOST_NUDGE_THICKET;
        break;
    default:
        _isBoosting = false;
        break;
    }
    if (_isBoosting)
        debugPrintf(DebugFeature::SCENES, "Stage 3: Boost Activated (Phase: %d)\r\n", (int)_currentPhase);
}

void _3JourneyWithinScene::onStageComplete() {
    // Stage-specific completion logic can be added here if needed
    debugPrint(DebugFeature::SCENES, "Prequel Stage 3 onStageComplete called.");
}