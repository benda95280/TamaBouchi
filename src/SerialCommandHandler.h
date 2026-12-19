#ifndef SERIAL_COMMAND_HANDLER_H
#define SERIAL_COMMAND_HANDLER_H

#include <Arduino.h>
#include <Preferences.h>
#include <array>
#include <string>
#include <string_view>
#include <functional>
#include "SerialForwarder.h"
#include "Helper/LineEditor.h"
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

    // Flash-resident command & argument metadata (Commando-style, zero-heap)
    enum class ArgType : uint8_t {
        INT = 0,
        FLOAT,
        STRING,
        ENUM,
        DYNAMIC
    };

    enum class DynamicSource : uint8_t {
        NONE = 0,
        SCENES,
        DEBUG_FLAGS
    };

    struct ArgSpec {
        const char* name;
        ArgType type;
        bool optional = false;
        const char* const* choices = nullptr;
        size_t choiceCount = 0;
        DynamicSource dynamicSource = DynamicSource::NONE;
        int32_t minVal = 0; // INT: raw integer; FLOAT: scaled by 100 (e.g. -200 => -2.00)
        int32_t maxVal = 0;
    };

    static constexpr size_t getCommandCount() { return NUM_COMMANDS; }
    static const char* getCommandName(size_t index);
    static void writeSchemaJson(Print& out, const GameContext& ctx);

private:
    GameContext& _context;

    static constexpr size_t COMMAND_BUF_SIZE = 128;
    LineEditor<COMMAND_BUF_SIZE> _lineEditor;
    portMUX_TYPE _promptMux = portMUX_INITIALIZER_UNLOCKED;

    static void redrawPromptCallback(void* ctx, HardwareSerial& out);

    // Command handler function pointer type (no heap/state overhead)
    using CommandHandler = void (SerialCommandHandler::*)(std::string_view args);

    struct CmdEntry {
        const char* name;
        CommandHandler handler;
        const ArgSpec* args = nullptr;
        size_t argCount = 0;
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
    static const CmdEntry* findCommand(std::string_view name);
    static const ArgSpec* findCommandArg(std::string_view cmdName, size_t argIndex);
    bool validateIntArg(std::string_view cmdName, size_t argIndex, int value, bool& outValid);
    bool validateFloatArg(std::string_view cmdName, size_t argIndex, float value, bool& outValid);
    void handleTabCompletion();
    void redrawPromptLine();

    // Helper for case-insensitive string_view comparison
    static bool iequals(std::string_view a, std::string_view b);
    static std::string_view trim(std::string_view sv);
    static int svToInt(std::string_view sv);
    static float svToFloat(std::string_view sv);
};

#endif // SERIAL_COMMAND_HANDLER_H