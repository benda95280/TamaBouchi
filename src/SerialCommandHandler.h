#ifndef SERIAL_COMMAND_HANDLER_H
#define SERIAL_COMMAND_HANDLER_H

#include <Arduino.h>
#include <Preferences.h>
#include <array>
#include <string>
#include <string_view>
#include <functional>
#include "SerialForwarder.h"
#include "Scenes/SceneMain/Weather/WeatherTypes.h"
#include "GameStats.h"
#include "System/DeepSleepController.h"
#include "System/GameContext.h"

// Forward declarations
class WiFiManager;
class BluetoothManager;
class EDGE;
class WeatherManager;

class SerialCommandHandler {
public:
    SerialCommandHandler(GameContext& context);

    void init();
    void handleSerialInput();
    void processSerialCommand(std::string_view command);
    inline void processSerialCommand(const char* command) {
        processSerialCommand(command ? std::string_view(command) : std::string_view{});
    }

    // Flash-resident command list metadata for WebSerial Tab autocomplete
    static constexpr size_t getCommandCount() { return NUM_COMMANDS; }
    static const char* getCommandName(size_t index);

private:
    GameContext& _context;

    char _commandBuffer[128];
    int _commandLen = 0;
    portMUX_TYPE _promptMux = portMUX_INITIALIZER_UNLOCKED;

    static void redrawPromptCallback(void* ctx, HardwareSerial& out);

    // Command handler function pointer type (no heap/state overhead)
    using CommandHandler = void (SerialCommandHandler::*)(std::string_view args);

    struct CmdEntry {
        const char* name;
        CommandHandler handler;
    };

    static constexpr size_t NUM_COMMANDS = 36;
    static const CmdEntry (&commandTable())[NUM_COMMANDS];

    // Individual command handlers
    void handleHelp(std::string_view args);
    void handleToggleTime(std::string_view args);
    void handleTriggerStar(std::string_view args);
    void handleGetSystemInfo(std::string_view args);
    void handleHeapDiag(std::string_view args);
    void handleSetWifiSsid(std::string_view args);
    void handleSetWifiPwd(std::string_view args);
    void handleSaveWifi(std::string_view args);
    void handleToggleWifiPs(std::string_view args);
    void handleReset(std::string_view args);
    void handleGetStats(std::string_view args);
    void handleAddPoints(std::string_view args);
    void handleSetBgSeed(std::string_view args);
    void handleGetWeather(std::string_view args);
    void handleSetWeather(std::string_view args);
    void handleAddEffect(std::string_view args);
    void handleSetWind(std::string_view args);
    void handleSpawnBirds(std::string_view args);
    void handleSetSickness(std::string_view args);
    void handleSetFatigue(std::string_view args);
    void handleForceSleep(std::string_view args);
    void handleAnim(std::string_view args);
    void handleAnimSnooze(std::string_view args) { handleAnim("snooze"); }
    void handleAnimLean(std::string_view args) { handleAnim("lean"); }
    void handleAnimFly(std::string_view args) { handleAnim("fly"); }
    void handleAnimPath(std::string_view args) { handleAnim("fly"); }
    void handleDialogShow(std::string_view args);
    void handleDialogTemp(std::string_view args);
    void handleListScenes(std::string_view args);
    void handleSetScene(std::string_view args);
    void handleSetPrequelStage(std::string_view args);
    void handleReboot(std::string_view args);
    void handleDebugStatus(std::string_view args);
    void handleDebugEnable(std::string_view args);
    void handleDebugDisable(std::string_view args);
    void handleDebugEnableAll(std::string_view args);
    void handleDebugDisableAll(std::string_view args);

    void printHelp();
    bool stringToWeatherType(std::string_view s, WeatherType& outType);
    bool stringToSickness(std::string_view s, Sickness& outType);
    bool stringToPrequelStage(std::string_view s, PrequelStage& outStage);
    void listScenes();
    void setScene(std::string_view sceneNameOrIdStr);
    void printSystemInfo();

    static void splitArgs(std::string_view args, std::string_view& arg1, std::string_view& arg2);

    // Helper for case-insensitive string_view comparison
    static bool iequals(std::string_view a, std::string_view b);
    static std::string_view trim(std::string_view sv);
    static int svToInt(std::string_view sv);
    static float svToFloat(std::string_view sv);
};

#endif // SERIAL_COMMAND_HANDLER_H