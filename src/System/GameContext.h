#ifndef GAME_CONTEXT_H
#define GAME_CONTEXT_H

#include "WakeUpInfo.h"
#include "Helper/FastRNG.h"
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

// Forward declarations for all managed services
class GameStats;
class WiFiManager;
class SerialCommandHandler;
class SerialForwarder;
class Renderer;
class InputManager;
class SceneManager;
class WeatherManager;
class CharacterManager;
class DeepSleepController;
class PeriodicTaskManager;
class HardwareInputController;
class PathGenerator;
class Preferences; 
class U8G2;
class PrequelManager;      
class DialogBox;
class EffectsManager;
class ParticleSystem;

#include "Transitions/PageFlipTransition.h"

struct GameContext {
    // Cached millis() value for the current loop iteration
    // Updated once per loop() call to avoid redundant system calls
    unsigned long currentTime = 0;

    PageFlipTransition pageFlipTransition{1.5f};
    GameStats* gameStats = nullptr;
    WiFiManager* wifiManager = nullptr;
    SerialCommandHandler* commandHandler = nullptr; 
    SerialForwarder* serialForwarder = nullptr;
    Renderer* renderer = nullptr;                   
    InputManager* inputManager = nullptr;             
    SceneManager* sceneManager = nullptr;             
    WeatherManager* weatherManager = nullptr;
    CharacterManager* characterManager = nullptr;
    DeepSleepController* deepSleepController = nullptr;
    PeriodicTaskManager* periodicTaskManager = nullptr;
    HardwareInputController* hardwareInputController = nullptr; 
    PathGenerator* pathGenerator = nullptr;
    Preferences* preferences = nullptr; 
    U8G2* display = nullptr;          
    const uint8_t* defaultFont = nullptr; 
    PrequelManager* prequelManager = nullptr;
    DialogBox* dialogBox = nullptr;
    EffectsManager* effectsManager = nullptr;
    ParticleSystem* particleSystem = nullptr;
    WakeUpInfo lastWakeUpInfo;
    FastRNG rng;

    // Mutex to protect U8G2 buffer during rendering/streaming
    SemaphoreHandle_t displayMutex = nullptr; 

    GameContext() = default;
};

#endif // GAME_CONTEXT_H