#include <Arduino.h>
#include <Network.h>
#include <vector>
#include <string>

#include "esp_sleep.h"
#include "esp_timer.h"
#include <sys/time.h>

#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>

#include "DebugUtils.h"


#include "EDGE.h"
#include "System/GameContext.h"


#include "Scenes/SceneBoot/BootScene.h"
#include "Scenes/SceneMain/MainScene.h"
#include "Scenes/SceneAction/SceneAction.h"
#include "Scenes/SceneSleeping/SleepingScene.h"
#include "Scenes/SceneStats/StatsScene.h"
#include "Scenes/SceneMenuParameters/MenuParametersScene.h"
#include "Scenes/Games/GameScene.h"
#include "Scenes/Games/FlappyTuck/FlappyTuckScene.h"
#include "Scenes/ScenePlayMenu/PlayMenuScene.h"
#include "Scenes/SceneEffectsTest/EffectsTestScene.h"
#include "Scenes/Prequel/_0LanguageSelectScene.h"
#include "Scenes/Prequel/_1AwakeningSparkScene.h"
#include "Scenes/Prequel/_2CellularConglomerationScene.h"
#include "Scenes/Prequel/_3JourneyWithinScene.h"
#include "Scenes/Prequel/_4ShellWeavingScene.h"

// Test
#include "Scenes/SceneBenchmark/BenchmarkScene.h"


#include "DialogBox/DialogBox.h"
#include "Helper/EffectsManager.h"
#include "Helper/FastDraw.h"
#include "ParticleSystem.h"
#include "System/DeepSleepController.h"
#include "Scenes/Prequel/PrequelManager.h"
#include "System/PeriodicTaskManager.h"
#include "HardwareInputController.h"

#include "U8G2Renderer.h"
#include <AsyncTCP.h>
#include <ESPAsyncWebServer.h>
#include <Preferences.h>
#include "WiFiManager.h"
#include <WiFi.h>
#include "SerialCommandHandler.h"
#include "SimpleButton.h"
#include "MycilaWebSerial.h"
#include <SerialForwarder.h>
#include "U8g2WebStreamer.h"
#include "GlobalMappings.h"
#include "Helper/PathGenerator.h"
#include "HeapDiagnostics.h"
#include "System/SystemCleanup.h"
#include "System/ErrorHandler.h"
#include "System/SafeAllocation.h"
#include "System/HeapMonitor.h"
#include "CommandQueue.h"
// Global language setting
Language currentLanguage = Language::ENGLISH;

bool showDebugFPS = true;

bool isEmergencyMode = false;
void drawEmergencyScreen();

// Stack-allocated context — lives for the entire program lifetime since setup() never returns
GameContext gameContext{};

// Main subsystem pointers (allocated in setup())
AsyncWebServer *server_ptr = nullptr;
WebSerial *webSerial_ptr = nullptr;
SerialForwarder *forwardedSerial_ptr = nullptr;
EDGE *engine = nullptr;
U8g2WebStreamer* screenStreamer_ptr = nullptr;

const gpio_num_t VIRTUAL_BTN_OK = GPIO_NUM_0;
const gpio_num_t VIRTUAL_BTN_LEFT = (gpio_num_t)1;
const gpio_num_t VIRTUAL_BTN_RIGHT = (gpio_num_t)2;
const gpio_num_t WAKEUP_BUTTON_PIN = GPIO_NUM_0;

const gpio_num_t PHYSICAL_UP_BUTTON_PIN = (gpio_num_t)34;
const gpio_num_t PHYSICAL_DOWN_BUTTON_PIN = (gpio_num_t)35;

const char *WIFI_SSID = "testSSID";
const char *WIFI_PASSWORD = "testPW";
const char *OTA_PASSWORD = ""; // Set your OTA password here. Use "" or nullptr for no password.

#define I2C_SDA 5
#define I2C_SCL 4

using MyDisplayDriver = U8G2_SSD1306_128X64_NONAME_F_HW_I2C;
MyDisplayDriver* u8g2 = nullptr;

// Asynchronous screen streaming buffer (Safe RAM snapshot)
static uint8_t displayBackBuffer[SCREEN_BUFFER_SIZE];

// [OPTIMIZED] Lock-free SPSC command queue for WebSerial
static CommandQueue webSerialCommandQueue;

unsigned long loopCounter = 0;
unsigned long startTime = 0;
const int TICK_SPEED = 30;
const unsigned long TICK_INTERVAL_MICROS = 1000000 / TICK_SPEED;
unsigned long previousTickTime = 0;
unsigned long tickCounter = 0;
unsigned long lastActivityTime = 0;

const unsigned long ONE_MINUTE_MILLIS = 60000UL;
const unsigned long INACTIVITY_TIMEOUT_MILLIS = 2 * ONE_MINUTE_MILLIS;

RTC_DATA_ATTR uint32_t rtc_sleep_entry_epoch_sec = 0;
RTC_DATA_ATTR bool wokeFromDeepSleep = false;
RTC_DATA_ATTR int rtc_forced_sleep_duration_minutes = 0;
RTC_DATA_ATTR bool rtc_was_forced_sleep_with_duration = false;

void updateLastActivityTime();
void setup();
void loop();

void updateLastActivityTime()
{
    lastActivityTime = millis();
}

template <typename T>
Scene* createSceneFactory(GameContext& context, void* configData) {
    T* scene = new (std::nothrow) T();
    if (scene) scene->init(context);
    return scene;
}

void setup()
{
    // Increase UART buffer to 4KB to prevent line dropping during large text dumps
    Serial.setTxBufferSize(4096);
    Serial.begin(460800);
    
    // Wait briefly for the PC serial monitor to connect
    unsigned long start = millis();
    while (!Serial && millis() - start < 1000) { delay(10); }

    esp_sleep_wakeup_cause_t wakeup_reason = esp_sleep_get_wakeup_cause();

    // --- EMERGENCY MODE DETECTION ---
    // If waking up from deep sleep via the wakeup button, DO NOT trigger emergency mode.
    if (wakeup_reason != ESP_SLEEP_WAKEUP_EXT0) {
        pinMode(WAKEUP_BUTTON_PIN, INPUT_PULLUP);
        delay(50); // Stabilize

        if (digitalRead(WAKEUP_BUTTON_PIN) == LOW) {
            isEmergencyMode = true;
            Serial.println("\n[!] EMERGENCY RECOVERY MODE TRIGGERED [!]\n");
        }
    } else {
        Serial.println("\n[Info] Woke from deep sleep via button. Skipping emergency mode check.");
    }

    Serial.println("\n================================================");
    Serial.println("Starting TamaBouchi - DIAG VERSION 3!");
    Serial.println("================================================\n");
    Serial.printf("Free heap : %u\n", ESP.getFreeHeap());
    Serial.printf("Free min heap : %u\n", ESP.getMinFreeHeap());

    setCpuFrequencyMhz(80);

    Serial.println("\nLoading preferences ...");
    SAFE_ALLOC(Preferences, gameContext.preferences);

    Serial.println("Loading Server ...");
    SAFE_ALLOC_ARGS(AsyncWebServer, server_ptr, 80);

    // Initialisation de l'écran
    SAFE_ALLOC_ARGS(MyDisplayDriver, u8g2, U8G2_R2, U8X8_PIN_NONE, I2C_SCL, I2C_SDA);
    u8g2->setBusClock(1000000); 
    u8g2->begin();
    u8g2->setContrast(255);
    gameContext.display = u8g2;

    SAFE_ALLOC_ARGS(WiFiManager, gameContext.wifiManager, *gameContext.preferences, gameContext);

    // --- EMERGENCY MODE BIFURCATION ---
    if (isEmergencyMode) {
        gameContext.wifiManager->setEmergencyMode(true);
        // Pass nullptr for GameStats
        gameContext.wifiManager->init(WIFI_SSID, WIFI_PASSWORD, server_ptr, u8g2, OTA_PASSWORD, nullptr);
        server_ptr->begin();
        Serial.println("Emergency Mode: Minimal WiFi/OTA started. Bypassing engine.");
        return; 
    }

    Serial.println("Loading GameStats ...");
    SAFE_ALLOC(GameStats, gameContext.gameStats);

    Serial.println("Initializing WebSerial ...");
    SAFE_ALLOC(WebSerial, webSerial_ptr);

    Serial.println("Initializing SerialForwarder ...");
    SAFE_ALLOC_ARGS(SerialForwarder, forwardedSerial_ptr, webSerial_ptr, &Serial);
    gameContext.serialForwarder = forwardedSerial_ptr;

    if (forwardedSerial_ptr) {
        forwardedSerial_ptr->enableWebSerial(true);
        Serial.println("[Main] Hardware Serial test after SerialForwarder initialization");
    }

    // From here down, NO MORE Serial.print! Use debugPrint so the Mutex protects it.
    debugPrint_P(DebugFeature::SYSTEM, PSTR("Initializing WiFiManager..."));
    // wifiManager already allocated above in the common part

    debugPrint_P(DebugFeature::SYSTEM, PSTR("Initializing hardware buttons..."));
    debugPrint_P(DebugFeature::SYSTEM, PSTR("Simple button debounce initialized."));

    debugPrint_P(DebugFeature::SYSTEM, PSTR("Initializing display and engine..."));
    // u8g2 already initialized above

    gameContext.defaultFont = FONT_MEDIUM;

    // [CRITICAL FIX] Initialize Mutex BEFORE U8g2WebStreamer uses it
    gameContext.displayMutex = xSemaphoreCreateMutex();
    CHECK_PTR(gameContext.displayMutex, "Failed to create display mutex", ErrorSeverity::REQUIRES_REBOOT);

    EDGELogger engineLogger = [](const char* message) {
        debugPrint(DebugFeature::EDGE, message);
    };

    // Allocate our Concrete Renderer
    U8G2Renderer* u8g2Renderer_ptr = nullptr;
    SAFE_ALLOC_ARGS(U8G2Renderer, u8g2Renderer_ptr, u8g2, 0, 0, SCREEN_WIDTH, SCREEN_HEIGHT);

    // Inject into EDGE
    SAFE_ALLOC_ARGS(EDGE, engine, *u8g2Renderer_ptr, engineLogger);

    // Populate the game context with pointers from the engine
    gameContext.renderer = &engine->getRenderer();
    gameContext.sceneManager = &engine->getSceneManager();
    gameContext.inputManager = &engine->getInputManager();

    debugPrint_P(DebugFeature::SYSTEM, PSTR("Initializing shared DialogBox..."));
    SAFE_ALLOC_ARGS(DialogBox, gameContext.dialogBox, *gameContext.renderer);

    debugPrint_P(DebugFeature::SYSTEM, PSTR("Initializing shared EffectsManager..."));
    SAFE_ALLOC_ARGS(EffectsManager, gameContext.effectsManager, *gameContext.renderer);

    debugPrint_P(DebugFeature::SYSTEM, PSTR("Initializing shared ParticleSystem..."));
    SAFE_ALLOC_ARGS(ParticleSystem, gameContext.particleSystem, *gameContext.renderer, gameContext.defaultFont, &gameContext.rng);

    // Route WebStreamer logs to SerialForwarder (Async via FreeRTOS + StreamBuffer)
    U8g2WebStreamerLogger streamerLogger = [](const char* msg) {
        debugPrint(DebugFeature::U8G2_WEBSTREAM, msg);
    };

    // U8g2WebStreamer is initialized after Renderer is available in the context
    // Batch size set to 1 for minimum latency.
    SAFE_ALLOC_ARGS(U8g2WebStreamer, screenStreamer_ptr, u8g2, server_ptr, gameContext.displayMutex, "/screenviewer/ws", "/screenviewer", true, true, true, 1, streamerLogger);

    // Configure dynamic buttons for the web interface with local keyboard bindings
    screenStreamer_ptr->addButton(0, "Left", "ArrowLeft");
    screenStreamer_ptr->addButton(1, "OK", "ArrowDown");
    screenStreamer_ptr->addButton(2, "Right", "ArrowRight");

    // Map the library's generic button events to TamaBouchi's hardware event loop
    screenStreamer_ptr->onInput([](uint8_t btnId, WebButtonEvent eventType) {
        EDGE_Button engineButton;
        if (btnId == 0) engineButton = EDGE_Button::LEFT;
        else if (btnId == 1) engineButton = EDGE_Button::OK;
        else if (btnId == 2) engineButton = EDGE_Button::RIGHT;
        else return;

        EDGE_Event engineEvent;
        if (eventType == WebButtonEvent::PRESS) engineEvent = EDGE_Event::PRESS;
        else if (eventType == WebButtonEvent::RELEASE) engineEvent = EDGE_Event::RELEASE;
        else if (eventType == WebButtonEvent::CLICK) engineEvent = EDGE_Event::CLICK;
        else if (eventType == WebButtonEvent::LONG_PRESS) engineEvent = EDGE_Event::LONG_PRESS;
        else return;

        if (gameContext.inputManager) {
            gameContext.inputManager->processButtonEvent(engineButton, engineEvent);
        }
        updateLastActivityTime();
    });
    
    screenStreamer_ptr->init();


    debugPrint_P(DebugFeature::SYSTEM, PSTR("Initializing character manager..."));
    gameContext.characterManager = CharacterManager::getInstance();
    CHECK_PTR(gameContext.characterManager, "CharacterManager singleton returned null", ErrorSeverity::REQUIRES_REBOOT);

    debugPrint_P(DebugFeature::SYSTEM, PSTR("Initializing PathGenerator..."));
    SAFE_ALLOC(PathGenerator, gameContext.pathGenerator);

    debugPrint_P(DebugFeature::SYSTEM, PSTR("Initializing deep sleep controller..."));
    SAFE_ALLOC_ARGS(DeepSleepController, gameContext.deepSleepController, u8g2, gameContext.displayMutex);

    debugPrint_P(DebugFeature::SYSTEM, PSTR("Initializing prequel manager..."));
    SAFE_ALLOC_ARGS(PrequelManager, gameContext.prequelManager, gameContext);

    debugPrint_P(DebugFeature::SYSTEM, PSTR("Initializing periodic task manager..."));
    SAFE_ALLOC_ARGS(PeriodicTaskManager, gameContext.periodicTaskManager, gameContext);

    debugPrint_P(DebugFeature::SYSTEM, PSTR("Initializing hardware input controller..."));
    SAFE_ALLOC(HardwareInputController, gameContext.hardwareInputController);

    // [VALIDATION] All core objects allocated successfully - no need for late null check
    debugPrint_P(DebugFeature::SYSTEM, PSTR("Core objects allocated and validated."));

    gameContext.gameStats->load();
    if (gameContext.gameStats->selectedLanguage != LANGUAGE_UNINITIALIZED)
    {
        currentLanguage = gameContext.gameStats->selectedLanguage;
    }
    else
    {
        currentLanguage = Language::ENGLISH;
    }

    gameContext.characterManager->init(gameContext.gameStats);
    debugPrint_P(DebugFeature::SYSTEM, PSTR("Initial game stats loaded & CharacterManager initialized."));

    SAFE_ALLOC_ARGS(SerialCommandHandler, gameContext.commandHandler, gameContext);
    CHECK_PTR(gameContext.commandHandler, "Command Handler allocation failed", ErrorSeverity::REQUIRES_REBOOT);

    gameContext.lastWakeUpInfo = gameContext.deepSleepController->processWakeUp(gameContext.gameStats);
    debugPrintf_P(DebugFeature::SLEEP_CONTROLLER, PSTR("Main setup: wasWakeUpFromDeepSleep=%s, deepSleepMinutesPassed=%d\r\n"),
                gameContext.lastWakeUpInfo.wasWakeUpFromDeepSleep ? "true" : "false", 
                gameContext.lastWakeUpInfo.sleepDurationMinutes);

    gameContext.periodicTaskManager->init();
    lastActivityTime = millis();

    esp_err_t err = esp_event_loop_create_default();
    // ESP_ERR_INVALID_STATE means the loop was already created (Arduino core does this in ESP-IDF 5.x) — treat as success
    CHECK_RESULT(err == ESP_OK || err == ESP_ERR_INVALID_STATE, "Failed to create default event loop", ErrorSeverity::REQUIRES_REBOOT);
    debugPrint_P(DebugFeature::SYSTEM, PSTR("Default event loop created."));
    
    if (u8g2)
    {
        u8g2->setPowerSave(0);
        debugPrint_P(DebugFeature::SYSTEM, PSTR("Display power save OFF."));
    }

    // [ASYNC RENDER] Tell WebStreamer to read from our dedicated backbuffer
    screenStreamer_ptr->setFrameBuffer(displayBackBuffer);

    gameContext.pageFlipTransition.autoDelete = false;
    engine->init();

    gameContext.hardwareInputController->init(&gameContext, &updateLastActivityTime);


    // SceneManager is now accessed via the context, which is guaranteed to be valid here
    gameContext.sceneManager->registerScene("BOOT", [&](void* data) { return createSceneFactory<BootScene>(gameContext, data); });
    gameContext.sceneManager->registerScene("MAIN", [&](void* data) { return createSceneFactory<MainScene>(gameContext, data); });
    gameContext.sceneManager->registerScene("STATS", [&](void* data) { return createSceneFactory<StatsScene>(gameContext, data); });
    gameContext.sceneManager->registerScene("PARAMS", [&](void* data) { return createSceneFactory<MenuParametersScene>(gameContext, data); });
    gameContext.sceneManager->registerScene("FLAPPY_GAME", [&](void* data) { return createSceneFactory<FlappyTuckScene>(gameContext, data); });
    gameContext.sceneManager->registerScene("ACTIONS", [&](void* data) { return createSceneFactory<SceneAction>(gameContext, data); });
    gameContext.sceneManager->registerScene("SLEEPING", [&](void* data) { return createSceneFactory<SleepingScene>(gameContext, data); });
    gameContext.sceneManager->registerScene("PLAY_MENU", [&](void* data) { return createSceneFactory<PlayMenuScene>(gameContext, data); });
    gameContext.sceneManager->registerScene("EFFECTS_TEST", [&](void* data) { return createSceneFactory<EffectsTestScene>(gameContext, data); });
    gameContext.sceneManager->registerScene("LANGUAGE_SELECT_PREQUEL", [&](void* data) { return createSceneFactory<_0LanguageSelectScene>(gameContext, data); });
    gameContext.sceneManager->registerScene("PREQUEL_STAGE_1", [&](void* data) { return createSceneFactory<_1AwakeningSparkScene>(gameContext, data); });
    gameContext.sceneManager->registerScene("PREQUEL_STAGE_2", [&](void* data) { return createSceneFactory<_2CellularConglomerationScene>(gameContext, data); });
    gameContext.sceneManager->registerScene("PREQUEL_STAGE_3", [&](void* data) { return createSceneFactory<_3JourneyWithinScene>(gameContext, data); });
    gameContext.sceneManager->registerScene("PREQUEL_STAGE_4", [&](void* data) { return createSceneFactory<_4ShellWeavingScene>(gameContext, data); });

    gameContext.sceneManager->registerScene("BENCHMARK", [&](void* data) { 
        return createSceneFactory<BenchmarkScene>(gameContext, data); 
    });

    // [FIX] Pass nullptr to requestSetCurrentScene to avoid stack-allocated dangling pointer issues.
    // BootScene now fetches wake-up info directly from the global context.
    gameContext.sceneManager->requestSetCurrentScene("BOOT", nullptr);


    debugPrint_P(DebugFeature::SYSTEM, PSTR("Display and Engine setup completed."));
    gameContext.wifiManager->init(WIFI_SSID, WIFI_PASSWORD, server_ptr, u8g2, OTA_PASSWORD, gameContext.gameStats);
    server_ptr->begin();
    debugPrint_P(DebugFeature::WIFI_MANAGER, PSTR("WiFi Manager initialized and HTTP server started for OTA."));
    debugPrint_P(DebugFeature::SYSTEM, PSTR("Initializing WebSerial OnMessage..."));
    webSerial_ptr->onMessage(
        [&](const std::string &msg)
        {
            debugPrintf_P(DebugFeature::WIFI_MANAGER, PSTR("WebSerial RX: %s\r\n"), msg.c_str());
            if (!webSerialCommandQueue.tryPush(msg.c_str(), msg.length())) {
                debugPrint_P(DebugFeature::WIFI_MANAGER, PSTR("WebSerial command queue full, command dropped"));
            }
        });
    webSerial_ptr->setBuffer(0);

    Serial.flush();
    //delay(100);
    webSerial_ptr->begin(server_ptr);
    
    // [NEW] Hook up the connection state callback
    webSerial_ptr->onClientState([&](size_t count) {
        if (forwardedSerial_ptr) {
            forwardedSerial_ptr->updateClientCount((int)count);
            Serial.printf("[System] WebSerial Client Update: %d active connection(s).\n", count); 
        }
    });

    //delay(100);
    debugPrint_P(DebugFeature::SYSTEM, PSTR("WebSerial initialized."));

    debugPrint_P(DebugFeature::HARDWARE_INPUT, PSTR("Simple button polling active (no ESPAsyncButton task needed)."));

    if (gameContext.commandHandler)
        gameContext.commandHandler->init();

    debugPrint_P(DebugFeature::SYSTEM, PSTR("Setup completed."));
    HeapDiagnostics::logHeapStats("End of Setup");
    HeapMonitor::logHeap("End of Setup");
    HeapMonitor::checkHeapStatus();
    startTime = millis();
    previousTickTime = micros();
}

void loop()
{
    // Cache millis() once per loop iteration for use throughout the frame
    gameContext.currentTime = millis();
    unsigned long currentMillis = gameContext.currentTime;
    // --- EMERGENCY MODE LOOP ---
    if (isEmergencyMode) {
        bool otaActive = false;
        if (gameContext.wifiManager) {
            gameContext.wifiManager->handleOTA(); // Handle reboot if update success
            otaActive = gameContext.wifiManager->isOTAInProgress();
        }
        
        // Prevent I2C thrashing by throttling emergency rendering
        // if the OTA screen is currently taking over the display.
        static unsigned long lastEmergencyDraw = 0;
        if (!otaActive && (currentMillis - lastEmergencyDraw > 1000)) {
            drawEmergencyScreen();            // Synchronous minimal display
            lastEmergencyDraw = currentMillis;
        }
        
        vTaskDelay(pdMS_TO_TICKS(100));       // Yield to WiFi stack
        return;                               // Bypass all game logic
    }

    // [SAFE CHECK] Verify only critical components - others are optional
    CHECK_PTR(gameContext.sceneManager, "SceneManager null in loop", ErrorSeverity::REQUIRES_REBOOT);
    CHECK_PTR(gameContext.renderer, "Renderer null in loop", ErrorSeverity::REQUIRES_REBOOT);
    CHECK_PTR(engine, "Engine null in loop", ErrorSeverity::REQUIRES_REBOOT);

    // Optional: Check other components and handle gracefully if missing
    if (!gameContext.commandHandler || !gameContext.wifiManager ||
        !gameContext.gameStats || !gameContext.serialForwarder ||
        !gameContext.characterManager || !gameContext.deepSleepController ||
        !gameContext.prequelManager || !gameContext.periodicTaskManager || !gameContext.hardwareInputController ||
        !gameContext.pathGenerator || !gameContext.inputManager || 
        !gameContext.display || !screenStreamer_ptr)
    {
        HANDLE_ERROR(DebugFeature::SYSTEM, "Non-critical component missing, continuing with degraded functionality", 
                    ErrorSeverity::DEGRADED);
        delay(1000);
        return;
    }

    gameContext.gameStats->processPendingUpdates();

    if (gameContext.hardwareInputController) {
        gameContext.hardwareInputController->update(currentMillis);
    }

    gameContext.wifiManager->handleOTA();

    if (gameContext.wifiManager->isOTAInProgress()) {
        if (gameContext.serialForwarder) {
            gameContext.serialForwarder->flushWebSerial(); 
        }
        vTaskDelay(pdMS_TO_TICKS(100)); 
        return;
    }

    // [OPTIMIZED] Handle POST_BOOT_TRANSITION once — skip after first resolution
    {
        static bool bootTransitionHandled = false;
        if (!bootTransitionHandled && gameContext.sceneManager->isSceneChangePending()) {
            const char* pendingName = gameContext.sceneManager->getPendingSceneName();
            if (pendingName && strcmp(pendingName, "POST_BOOT_TRANSITION") == 0) {
                debugPrint_P(DebugFeature::SYSTEM, PSTR("main.cpp: Handling POST_BOOT_TRANSITION logic."));
                const char* nextScene = gameContext.prequelManager->getNextSceneNameAfterBootOrPrequel();
                gameContext.sceneManager->clearPendingSceneChange();
                gameContext.sceneManager->requestSetCurrentScene(nextScene, nullptr);
                bootTransitionHandled = true;
            }
        }
    }


    gameContext.commandHandler->handleSerialInput();

    // [OPTIMIZED] Process queued WebSerial commands using lock-free ring buffer
    {
        char cmdBuffer[CommandQueue::CMD_BUFFER_SIZE];
        int processedCount = 0;
        static constexpr int MAX_COMMANDS_PER_FRAME = 5;  // Limit per-frame processing
        
        while (processedCount < MAX_COMMANDS_PER_FRAME && 
               webSerialCommandQueue.tryPop(cmdBuffer, sizeof(cmdBuffer)))
        {
            if (gameContext.commandHandler)
            {
                gameContext.commandHandler->processSerialCommand(cmdBuffer);
            }
            processedCount++;
        }
    }

    // [HEAP MONITORING] Frequency conditional on DEBUG_ENABLED
    // Debug builds: Check every 1s for responsive debugging
    // Release builds: Check every 5s to reduce CPU overhead (~2-5% savings)
    {
        static uint32_t cachedFreeHeap = 0;
        static unsigned long lastHeapCheckTime = 0;
        static bool lastWasCritical = false;

        #ifdef DEBUG_ENABLED
            constexpr unsigned long HEAP_CHECK_INTERVAL_MS = 1000;  // 1s in debug
        #else
            constexpr unsigned long HEAP_CHECK_INTERVAL_MS = HeapMonitor::THROTTLED_CHECK_INTERVAL_MS;  // 5s in release
        #endif

        if (currentMillis - lastHeapCheckTime >= HEAP_CHECK_INTERVAL_MS) {
            lastHeapCheckTime = currentMillis;
            cachedFreeHeap = ESP.getFreeHeap();
        }

        if (cachedFreeHeap < SystemCleanup::HEAP_CRITICAL_THRESHOLD && !lastWasCritical) {
            debugPrintf_P(DebugFeature::SYSTEM, PSTR("!!! CRITICAL HEAP: Free heap %u bytes, min %u bytes\r\n"),
                       cachedFreeHeap, ESP.getMinFreeHeap());
            SystemCleanup::performEmergencyCleanup(gameContext);
            lastWasCritical = true;
        } else if (cachedFreeHeap >= SystemCleanup::HEAP_CRITICAL_THRESHOLD) {
            lastWasCritical = false;
        }

        static unsigned long lastWarningLog = 0;
        if (cachedFreeHeap < SystemCleanup::HEAP_WARNING_THRESHOLD &&
            cachedFreeHeap >= SystemCleanup::HEAP_CRITICAL_THRESHOLD &&
            currentMillis - lastWarningLog > 30000) {
            debugPrintf_P(DebugFeature::SYSTEM, PSTR("[WARNING] Low heap: %u bytes free, min %u bytes\r\n"),
                       cachedFreeHeap, ESP.getMinFreeHeap());
            lastWarningLog = currentMillis;
        }
    }

    // Refresh currentMillis to prevent unsigned underflow if lastActivityTime was updated 
    // to a newer time during input handling earlier in this loop frame.
    currentMillis = millis();

    if (currentMillis - lastActivityTime > INACTIVITY_TIMEOUT_MILLIS)
    {
        debugPrintf_P(DebugFeature::SLEEP_CONTROLLER, PSTR("Inactivity timeout (%lu ms). Going to sleep.\r\n"), INACTIVITY_TIMEOUT_MILLIS);
        gameContext.deepSleepController->goToSleep(false);
    }


    unsigned long currentTimeMicros = micros();
    if (currentTimeMicros - previousTickTime >= TICK_INTERVAL_MICROS)
    {
        unsigned long elapsedMicros = currentTimeMicros - previousTickTime;
        unsigned long ticksToProcess = elapsedMicros / TICK_INTERVAL_MICROS;
        if (ticksToProcess > 5) {
            ticksToProcess = 5;
            // [FIX] Prevent "spiral of death" stuttering by dropping unprocessed lag entirely
            previousTickTime = currentTimeMicros - (ticksToProcess * TICK_INTERVAL_MICROS);
        } else {
            previousTickTime += ticksToProcess * TICK_INTERVAL_MICROS;
        }

        Scene* currentScene = gameContext.sceneManager->getCurrentScene();
        bool managesDrawing = currentScene && currentScene->doesManageOwnDrawing();

        for (unsigned long i = 0; i < ticksToProcess; ++i)
        {
            engine->update(TICK_INTERVAL_MICROS / 1000);
        }
        tickCounter += ticksToProcess;

        // Monitor heap after engine update (scene transitions happen here)
        // Debug: every 1s for responsive debugging
        // Release: every 5s to reduce CPU overhead
        static uint32_t lastEngineUpdateHeap = 0;
        static unsigned long lastEngineHeapSample = 0;
        #ifdef DEBUG_ENABLED
            constexpr unsigned long ENGINE_HEAP_CHECK_INTERVAL_MS = 1000;  // 1s in debug
        #else
            constexpr unsigned long ENGINE_HEAP_CHECK_INTERVAL_MS = 5000;  // 5s in release
        #endif
        if (currentMillis - lastEngineHeapSample >= ENGINE_HEAP_CHECK_INTERVAL_MS) {
            uint32_t currentHeap = HeapMonitor::getHeap();
            if (lastEngineUpdateHeap > 0) {
                int32_t delta = (int32_t)currentHeap - (int32_t)lastEngineUpdateHeap;
                if (delta < -1000) {  // Log if more than 1KB change
                    debugPrintf_P(DebugFeature::SYSTEM, PSTR("[Heap] Engine update delta: %+d bytes (before=%u, after=%u)"),
                               delta, lastEngineUpdateHeap, currentHeap);
                }
            }
            lastEngineUpdateHeap = currentHeap;
            lastEngineHeapSample = currentMillis;
        }

        // 1. Clear RAM buffer (unless GEM manages its own paging)
        if (!managesDrawing) {
            u8g2->clearBuffer();
        }
        
        // 2. Execute draw calls (GEM uses I2C directly here via firstPage/nextPage)
        engine->draw();

        // --- NEW: FPS COUNTER OVERLAY ---
        // Only draw the FPS meter if the current scene is not managing its own drawing (e.g. active GEM menus)
        if (showDebugFPS && !managesDrawing) {
            static int currentFPS = 0;
            static char fpsBuf[16] = "FPS:?";
            static unsigned long fpsStartTime = 0;
            static int fpsFrameCount = 0;
            static unsigned long lastFPSDraw = 0;
            
            fpsFrameCount++;
            if (currentMillis - fpsStartTime >= 1000) {
                currentFPS = fpsFrameCount;
                snprintf(fpsBuf, sizeof(fpsBuf), "FPS:%d", currentFPS);
                fpsFrameCount = 0;
                fpsStartTime = currentMillis;
            }
            // Redraw FPS overlay every 500ms to reduce per-frame draw overhead
            if (u8g2 && (currentMillis - lastFPSDraw >= 500)) {
                uint8_t origColor = u8g2->getDrawColor();
                u8g2->setDrawColor(static_cast<uint8_t>(DrawMode::XOR));
                u8g2->setFont(u8g2_font_4x6_tr);
                u8g2->drawStr(SCREEN_WIDTH - 28, MENU_TOP_OFFSET, fpsBuf);
                u8g2->setDrawColor(origColor);
                lastFPSDraw = currentMillis;
            }
        }
        // --- END FPS COUNTER ---

        // 3. Snapshot the RAM buffer for the WebStreamer (Core 0 safety)
        if (gameContext.displayMutex) xSemaphoreTake(gameContext.displayMutex, portMAX_DELAY);
        memcpy(displayBackBuffer, u8g2->getBufferPtr(), SCREEN_BUFFER_SIZE);
        if (gameContext.displayMutex) xSemaphoreGive(gameContext.displayMutex);

        // 4. Send RAM buffer over I2C synchronously (if not handled by GEM)
        if (!managesDrawing) {
            u8g2->sendBuffer();
        }

        // 5. Trigger compression/websocket task on Core 0
        if (screenStreamer_ptr) {
            screenStreamer_ptr->streamFrame();
        }
    }


    if (gameContext.periodicTaskManager) {
        gameContext.periodicTaskManager->update(currentMillis, lastActivityTime);
    }
    
    // [OPTIMIZED] Global Sleep Transition Check: Only runs when isSleeping is true,
    // and short-circuits immediately for non-sleepable scenes (BOOT, SLEEPING, PREQUEL*).
    if (gameContext.gameStats->isSleeping) {
        const char* curScene = gameContext.sceneManager->getCurrentSceneName();
        if (curScene && curScene[0] != '\0') {
            // Quick prefix checks avoid full strcmp when possible
            bool isProtected = (curScene[0] == 'B' && strcmp(curScene, "BOOT") == 0) ||
                               (curScene[0] == 'S' && strcmp(curScene, "SLEEPING") == 0) ||
                               (curScene[0] == 'P' && strncmp(curScene, "PREQUEL", 7) == 0);
            if (!isProtected) {
                debugPrint_P(DebugFeature::SYSTEM, PSTR("Global Sleep Check: Forcing UI to SleepingScene."));
                gameContext.sceneManager->requestSetCurrentScene("SLEEPING");
            }
        }
    }
    
    // [DEBUG] Heartbeat to verify loop is running
    static unsigned long lastHeartbeat = 0;
    if (currentMillis - lastHeartbeat > 10000) { // Every 10s is enough
        // Log dropped WebSerial commands
        uint32_t dropped = webSerialCommandQueue.getDroppedCount();
        if (dropped > 0) {
            debugPrintf_P(DebugFeature::WIFI_MANAGER, PSTR("[WebSerial] Commands dropped: %lu (queue full)\r\n"), dropped);
            webSerialCommandQueue.resetDroppedCount();
        }
        SystemCleanup::HeapStatus status = SystemCleanup::checkHeapStatus();
        const char* statusStr = (status == SystemCleanup::HeapStatus::HEALTHY) ? "HEALTHY" :
                               (status == SystemCleanup::HeapStatus::WARNING) ? "WARNING" : "CRITICAL";
        
        debugPrintf_P(DebugFeature::SYSTEM, PSTR("[Heartbeat] Heap: %u bytes free, min %u bytes, status: %s\r\n"),
                   ESP.getFreeHeap(), ESP.getMinFreeHeap(), statusStr);
        
        // Enhanced heap monitoring with HeapMonitor
        HeapMonitor::logHeap("Heartbeat");
        HeapMonitor::logFragmentation();
        
        lastHeartbeat = currentMillis;
    }

    gameContext.serialForwarder->flushWebSerial();

    // Yield to IDLE task to let WiFi/TCP stack process
    vTaskDelay(pdMS_TO_TICKS(1));
}

void drawEmergencyScreen() {
    if (!u8g2) return;

    u8g2->firstPage();
    do {
        u8g2->setDrawColor(static_cast<uint8_t>(DrawMode::Solid));
        u8g2->setFont(FONT_MEDIUM);
        
        // Titre
        int fontH = u8g2->getMaxCharHeight();
        int headerH = fontH + 4;
        u8g2->drawBox(0, 0, SCREEN_WIDTH, headerH);
        u8g2->setDrawColor(static_cast<uint8_t>(DrawMode::Clear));
        int titleW = u8g2->getStrWidth("RECOVERY MODE");
        u8g2->drawStr((SCREEN_WIDTH - titleW) / 2, headerH - 3, "RECOVERY MODE");
        
        // Status WiFi
        u8g2->setDrawColor(static_cast<uint8_t>(DrawMode::Solid));
        if (WiFi.status() == WL_CONNECTED) {
            u8g2->drawStr(5, headerH + fontH + 2, "Status: Connected");
            u8g2->drawStr(5, headerH + (fontH * 2) + 6, "IP:");
            u8g2->drawStr(25, headerH + (fontH * 2) + 6, WiFi.localIP().toString().c_str());
            
            // Consigne utilisateur
            u8g2->setFont(FONT_SMALL);
            int urlW = u8g2->getStrWidth("Go to /update");
            u8g2->drawStr((SCREEN_WIDTH - urlW) / 2, SCREEN_HEIGHT - 4, "Go to /update");
        } else {
            u8g2->drawStr(5, headerH + fontH + 2, "Status: Connecting...");
            u8g2->drawStr(5, headerH + (fontH * 2) + 6, "SSID:");
            if (gameContext.wifiManager) {
                u8g2->drawStr(35, headerH + (fontH * 2) + 6, gameContext.wifiManager->getSSID());
            }
        }
    } while (u8g2->nextPage());
}
