// Wait Your Turn: cars behind the player's stopped car wait in line instead of trying to get round it.
#include <algorithm>
#include <cstdio>
#include <string>

#include "config.h"
#include "core/cost.h"
#include "core/scene.h"
#include "main.h"
#include "overlay.h"
#include "vicehook/game.h"

namespace {

HMODULE g_module;
Config g_config;
bool g_greenKeyPressed;  // set by onKey, on the script thread too
int g_menuPage, g_greenItem = -1;

// A clock fine enough to time a part of a frame.
double clockMs() {
    static const double perMs = [] {
        LARGE_INTEGER f;
        QueryPerformanceFrequency(&f);
        return static_cast<double>(f.QuadPart) / 1000;
    }();
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    return static_cast<double>(now.QuadPart) / perMs;
}

// What one reading of that clock takes. Usually far below a microsecond, but not on every PC.
double clockCost() {
    constexpr int kTimes = 1000;
    const double from = clockMs();
    for (int i = 0; i < kTimes; ++i) clockMs();
    return (clockMs() - from) / kTimes;
}

constexpr char kVersion[] = "1.2.0";

// What a screenshot has to tell about the PC, and ViceHook's own count for this mod: the one in ViceMenu > Mods. All looked
// up, as some of it isn't in an older ViceHook.
class About {
public:
    About() {
        const HMODULE hook = GetModuleHandleW(L"ViceHook.dll");
        const auto find = [&](const char* name) { return reinterpret_cast<void*>(GetProcAddress(hook, name)); };
        const auto build = reinterpret_cast<decltype(&getHookBuild)>(find("getHookBuild"));
        const auto gameName = reinterpret_cast<decltype(&getGameBuildName)>(find("getGameBuildName"));
        count_ = reinterpret_cast<decltype(&getPluginCount)>(find("getPluginCount"));
        info_ = reinterpret_cast<decltype(&getPluginInfo)>(find("getPluginInfo"));
        time_ = reinterpret_cast<decltype(&getPluginTime)>(find("getPluginTime"));
        char text[64] = "";
        if (build) build(text, sizeof(text));
        hook_ = text[0] ? text : "unknown";
        text[0] = 0;
        if (gameName) gameName(text, sizeof(text));
        if (!text[0]) std::snprintf(text, sizeof(text), "unknown, %u", getGameVersion());
        game_ = text;
    }
    void fill(panel::Performance& p) const {
        p.mod = kVersion;
        p.hook = hook_;
        p.game = game_;
        if (!count_ || !info_) return;
        const int count = count_();
        for (int i = 0; i < count; ++i) {
            char name[64] = "";
            uint32_t error = 0;
            if (info_(i, name, sizeof(name), &error) < 0 || error != 0) continue;
            ++p.plugins;
            if (time_ && _strnicmp(name, "WaitYourTurn", 12) == 0) p.hookAverage = time_(i, &p.hookMost);
        }
    }

private:
    decltype(&getPluginCount) count_ = nullptr;
    decltype(&getPluginInfo) info_ = nullptr;
    decltype(&getPluginTime) time_ = nullptr;
    std::string hook_, game_;
};

void log(const std::string& text) { logLine(("WaitYourTurn: " + text).c_str()); }

// ViceHook 0.12.0's menu pages: looked up, so that the plugin also loads in an older ViceHook.
void addMenuPage() {
    const HMODULE hook = GetModuleHandleW(L"ViceHook.dll");
    if (!hook) return;
    const auto pageAdd = reinterpret_cast<decltype(&menuPageAdd)>(
        reinterpret_cast<void*>(GetProcAddress(hook, "menuPageAdd")));
    const auto itemAdd = reinterpret_cast<decltype(&menuItemAdd)>(
        reinterpret_cast<void*>(GetProcAddress(hook, "menuItemAdd")));
    if (!pageAdd || !itemAdd) return;

    const int page = pageAdd(g_module, "Wait Your Turn");
    if (page <= 0) return;
    VhMenuItem enabled{};
    enabled.size = sizeof(VhMenuItem);
    enabled.kind = VH_ITEM_TOGGLE;
    enabled.label = "Cars wait behind you";
    enabled.value = g_config.enabled;
    enabled.callback = [](int, int, int value, void*) {
        g_config.enabled = value != 0;
        g_config.saveEnabled();
    };
    itemAdd(page, &enabled);

    VhMenuItem horns{};
    horns.size = sizeof(VhMenuItem);
    horns.kind = VH_ITEM_TOGGLE;
    horns.label = "No honking or yelling while you can't go";
    horns.value = g_config.noHonking;
    horns.callback = [](int, int, int value, void*) {
        g_config.noHonking = value != 0;
        g_config.saveNoHonking();
    };
    itemAdd(page, &horns);

    VhMenuItem debug{};
    debug.size = sizeof(VhMenuItem);
    debug.kind = VH_ITEM_TOGGLE;
    debug.label = "Debug view";
    debug.value = g_config.debug;
    debug.callback = [](int, int, int value, void*) {
        g_config.debug = value != 0;
        g_config.saveDebug();
    };
    itemAdd(page, &debug);

    VhMenuItem green{};
    green.size = sizeof(VhMenuItem);
    green.kind = VH_ITEM_TOGGLE;
    green.label = "Debug: ignore green lights";
    green.value = g_config.ignoreGreen;
    green.callback = [](int, int, int value, void*) {
        g_config.ignoreGreen = value != 0;
        g_config.saveIgnoreGreen();
    };
    g_menuPage = page;
    g_greenItem = itemAdd(page, &green);
}

void onKey(DWORD key, WORD, BYTE, BOOL, BOOL, BOOL wasDownBefore, BOOL isUpNow) {
    if (key == g_config.ignoreGreenKey && key != 0 && !wasDownBefore && !isUpNow) g_greenKeyPressed = true;
}

void setMenuItem(int item, bool on) {
    if (item < 0) return;
    const auto set = reinterpret_cast<decltype(&menuItemSet)>(
        reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"ViceHook.dll"), "menuItemSet")));
    if (set) set(g_menuPage, item, on);
}

void toggleIgnoreGreen() {
    g_config.ignoreGreen = !g_config.ignoreGreen;
    g_config.saveIgnoreGreen();
    showNotification(g_config.ignoreGreen ? "Wait Your Turn: green lights count as red"
                                          : "Wait Your Turn: green lights count again");
    setMenuItem(g_greenItem, g_config.ignoreGreen);
}

// For the test in the game: what is known at a crossing, each time that changes and at most once a second.
void logCrossing(const scene::Findings& f, scene::Light light, const std::string& crossing, bool present, uint32_t now) {
    static uint32_t last = 0;
    static std::string before;
    if (!f.stopped || !present || now - last < 1000) return;
    char text[96];
    std::snprintf(text, sizeof(text), "; light %s, drivers at red %d+%d, %s%s", scene::nameOf(light), f.ownLaneAtRed,
                  f.nextLanesAtRed, f.carAhead ? "car ahead, " : "", f.atCrossing ? "CROSSING CLOSED" : "not held by it");
    const std::string line = crossing + text;
    if (line == before) return;
    log(line);
    before = line;
    last = now;
}

// The same for stop signs: where a mark is, and also where the player stands at a junction without lights and has none.
void logStopSign(const scene::Findings& f, const game::StopSign& sign, const world::Pose& player, bool junction, uint32_t now) {
    static uint32_t last = 0;
    static std::string before;
    if (!f.stopped || now - last < 1000 || (!junction && !sign.seen().marked)) return;
    char text[112];
    std::snprintf(text, sizeof(text), "; you at %.1f %.1f facing %.2f %.2f, %s%s", player.x, player.y, player.forwardX,
                  player.forwardY, f.carAhead ? "car ahead, " : "", f.atStopSign ? "AT STOP SIGN" : "not held by it");
    const std::string line = sign.describe() + text;
    if (line == before) return;
    log(line);
    before = line;
    last = now;
}

// What to undo before ViceHook unloads the plugin (Insert).
game::StopForMe* g_stopForMe;
game::Horns* g_horns;

void onUnload() {
    if (g_stopForMe) g_stopForMe->set(false, 0);
    if (g_horns) g_horns->apply({}, game::timeMs());
}

// Since ViceHook 0.10.0, so looked up like the menu.
void registerUnload() {
    const auto add = reinterpret_cast<decltype(&unloadHandlerRegister)>(
        reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"ViceHook.dll"), "unloadHandlerRegister")));
    if (add) add(g_module, onUnload);
}

void scriptMain() {
    g_config = Config::load(g_module);
    addMenuPage();
    const std::string missing = game::missingNatives();
    if (!missing.empty()) {
        log("off, this game build lacks " + missing);
        showNotification("Wait Your Turn: off, see ViceHook.log");
        for (;;) WAIT(1000);
    }
    const std::string noLight = game::Junction::missingNatives();
    if (!noLight.empty()) log("can't read the lights, this game build lacks" + noLight);
    const bool canReadLight = noLight.empty();
    const bool canMute = game::Horns::available();
    if (!canMute) log("can't mute horns, this game build lacks SET_HORN_ENABLED");
    const bool canMark = game::StopForMe::available();
    if (!canMark) log("this game build can't make cars stop for the player's, so they aren't kept from going round");

    // A bit further than drivers are quiet, so that a car that comes up is known by then, and never short of the car in front.
    const float carRange = std::max(g_config.scene.honkRange + 5, 35.0f);
    scene::Scene surroundings(g_config.scene);
    game::Traffic traffic;
    game::Junction junction;
    game::Crossing crossing;
    game::StopSign stopSign;
    game::StopMarks stopMarks;
    constexpr float kShowMarksBelow = 4.47f;  // 10 mph, in m/s
    game::Horns horns;
    game::StopForMe stopForMe;
    g_horns = &horns;
    g_stopForMe = &stopForMe;
    registerUnload();
    const About about;
    panel::Performance performance;
    uint32_t aboutAt = 0, scannedAt = 0;
    cost::Profiler& profiler = cost::profiler();
    profiler.setClock(clockMs, clockCost());
    for (;;) {
        profiler.endFrame();
        WAIT(0);
        profiler.beginFrame(g_config.debug);
        if (g_greenKeyPressed && g_config.debug) toggleIgnoreGreen();  // a testing aid: the key does nothing without debug
        g_greenKeyPressed = false;
        const uint32_t now = game::timeMs();
        const world::Player player = g_config.enabled ? game::readPlayer() : world::Player{};
        const bool slow = player.driving && player.pose.speed < g_config.scene.goSpeed;
        const bool debug = g_config.debug && player.driving;

        scene::Light light = scene::Light::Unknown;
        bool closed = false, sign = false;
        const auto lookAhead = [&] {
            if ((slow || debug) && canReadLight && g_config.readLight)  // debug mode shows it while driving up to it too
                light = junction.read(player, now);
            else
                junction.clear();
            if (slow || debug)
                closed = crossing.read(player, slow, now);
            else
                crossing.clear();
            // Where the player's side has a traffic light, that is what counts.
            if ((slow || debug) && light == scene::Light::Unknown)
                sign = stopSign.read(player, junction, canReadLight && g_config.readLight, now);
            else
                stopSign.clear();
        };
        if (slow || !debug) {
            lookAhead();
        } else {  // until the player is slow, only the debug view asks for these, so the time goes to it
            const cost::Timer timer(cost::Part::Debug);
            lookAhead();
        }
        const scene::Light treated = g_config.debug && g_config.ignoreGreen ? scene::ignoringGreen(light) : light;
        if (debug) {
            const cost::Timer timer(cost::Part::Debug);
            crossing.readExtras(player, now);
        }

        // The cars also matter while the player drives off and those behind are still quiet.
        // The drivers at a red light are asked too unless the light says red already: a turn arrow isn't in the reading.
        const bool askAtRed = treated != scene::Light::Red;
        static const std::vector<world::Car> none;
        const bool look = slow || (player.driving && surroundings.findings().noHonking);
        if (!look) traffic.clear();
        const std::vector<world::Car>& cars = look ? traffic.read(player, carRange, askAtRed, now) : none;

        const scene::Findings& findings = surroundings.update(player, cars, treated, now, closed, sign);
        static const std::vector<world::Id> nobody;
        const bool mute = canMute && g_config.noHonking;
        if (canMark) stopForMe.set(findings.noPassing, now);
        horns.apply(mute ? surroundings.quiet() : nobody, now);

        if (!debug) continue;
        const cost::Timer drawing(cost::Part::Debug);
        const guides::Ground ground = game::groundUnder(player);
        overlay::draw(ground, g_config.scene, findings, light, junction, treated != light);
        overlay::drawCrossing(crossing, findings.atCrossing);
        if (player.pose.speed < kShowMarksBelow) {
            stopMarks.read(player, canReadLight && g_config.readLight, now);
            overlay::drawStopMarks(stopMarks.marks(), stopSign);
            const std::string news = stopMarks.news();
            if (!news.empty()) log(news);
        } else {
            overlay::drawStopSign(stopSign);
        }
        if (mute && findings.noHonking) overlay::drawQuiet(ground, g_config.scene, cars, horns);
        if (stopForMe.marked()) overlay::drawMarked(player.pose);

        panel::State state;
        state.findings = findings;
        state.light = light;
        state.asRed = treated != light;
        state.junction = junction.entrance() >= 0;
        state.hasLights = junction.phases() > 0;
        state.secondsLeft = junction.secondsLeft();
        state.cars = cars.size();
        state.wholeList = look && traffic.wholeList();
        state.quiet = horns.count();
        state.noPassing = stopForMe.marked();
        state.ignoringGreen = g_config.ignoreGreen;
        state.crossing = crossing.seen();
        state.stopSign = stopSign.seen();
        overlay::drawPanel(panel::rows(state), 0);

        performance.cost = profiler.cost();
        if (aboutAt == 0 || now - aboutAt >= 1000) {
            performance.plugins = 0;
            about.fill(performance);
            const game::Lists lists = game::listed();
            performance.gameCars = lists.game;
            performance.hookCars = lists.hook;
            performance.wholeList = traffic.wholeList();
            aboutAt = now;
        }
        // Once a minute, as it may take milliseconds.
        if (slow && (scannedAt == 0 || now - scannedAt >= 60000)) {
            const double from = clockMs(), mb = game::scanMemory();
            if (mb >= 0) {
                performance.scanMs = clockMs() - from;
                performance.scanMb = mb;
                scannedAt = now;
            }
        }
        overlay::drawPanel(panel::rows(performance), 1);
        const std::string known = crossing.describe();
        logCrossing(findings, light, known, closed || state.crossing.heldByGame || state.crossing.train >= 0 || state.crossing.roadMark >= 0 || state.crossing.bridgeMark >= 0, now);
        guides::Point entrance;
        logStopSign(findings, stopSign, player.pose, light == scene::Light::Unknown && junction.position(&entrance), now);
    }
}

}  // namespace

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_module = module;
        scriptRegister(module, scriptMain);
        keyboardHandlerRegister(onKey);
    } else if (reason == DLL_PROCESS_DETACH) {
        keyboardHandlerUnregister(onKey);
        scriptUnregister(module);
    }
    return TRUE;
}
