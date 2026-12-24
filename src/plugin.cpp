// Wait Your Turn: cars behind the player's stopped car wait in line instead of trying to get round it.
#include <algorithm>
#include <cstdio>
#include <string>

#include "config.h"
#include "core/scene.h"
#include "main.h"
#include "overlay.h"
#include "vicehook/game.h"

namespace {

HMODULE g_module;
Config g_config;
bool g_greenKeyPressed;  // set by onKey, on the script thread too
int g_menuPage, g_greenItem = -1;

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

// Two lines at the top of the screen: what the mod does, and what it makes of the light and the car in front.
void drawStatus(const scene::Findings& f, scene::Light light, bool asRed, size_t cars, bool marked, size_t quiet) {
    char text[192];
    std::snprintf(text, sizeof(text), "Wait Your Turn: %s, %zu cars near, %s, %zu quiet%s", f.stopped ? "stopped" : "moving",
                  cars, marked ? "others must stop for you" : "others may pass", quiet,
                  g_config.ignoreGreen ? " | IGNORING GREEN LIGHTS" : "");
    drawText(text, 0.5f, 0.02f, 0.018f, 0xFFFFFFFF, 1);
    if (!f.stopped) return;
    char ahead[32] = "no car ahead";
    if (f.carAhead) std::snprintf(ahead, sizeof(ahead), "car ahead %.1f m", f.carAheadDistance);
    std::snprintf(text, sizeof(text), "light %s%s, drivers at red %d+%d, %s: %s", scene::nameOf(light),
                  asRed ? " (treated as red)" : "", f.ownLaneAtRed, f.nextLanesAtRed, ahead,
                  f.red && !f.carAhead ? "FIRST AT RED"
                  : f.red              ? "IN LINE AT RED"
                  : f.carAhead         ? "BLOCKED"
                  : f.heldUp           ? "AT AMBER"
                                       : "clear");
    drawText(text, 0.5f, 0.045f, 0.018f, 0xFFFFFFFF, 1);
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
    game::Horns horns;
    game::StopForMe stopForMe;
    g_horns = &horns;
    g_stopForMe = &stopForMe;
    registerUnload();
    for (;;) {
        WAIT(0);
        if (g_greenKeyPressed && g_config.debug) toggleIgnoreGreen();  // a testing aid: the key does nothing without debug
        g_greenKeyPressed = false;
        const uint32_t now = game::timeMs();
        const world::Player player = g_config.enabled ? game::readPlayer() : world::Player{};
        const bool slow = player.driving && player.pose.speed < g_config.scene.goSpeed;
        const bool debug = g_config.debug && player.driving;

        scene::Light light = scene::Light::Unknown;
        if ((slow || debug) && canReadLight && g_config.readLight)  // debug mode shows it while driving up to it too
            light = junction.read(player, now);
        else
            junction.clear();
        const scene::Light treated = g_config.debug && g_config.ignoreGreen ? scene::ignoringGreen(light) : light;

        // The cars also matter while the player drives off and those behind are still quiet.
        // The drivers at a red light are asked too unless the light says red already: a turn arrow isn't in the reading.
        const bool askAtRed = treated != scene::Light::Red;
        static const std::vector<world::Car> none;
        const bool look = slow || (player.driving && surroundings.findings().noHonking);
        if (!look) traffic.clear();
        const std::vector<world::Car>& cars = look ? traffic.read(player, carRange, askAtRed, now) : none;

        const scene::Findings& findings = surroundings.update(player, cars, treated, now);
        static const std::vector<world::Id> nobody;
        const bool mute = canMute && g_config.noHonking;
        if (canMark) stopForMe.set(findings.noPassing, now);
        horns.apply(mute ? surroundings.quiet() : nobody, now);

        if (!debug) continue;
        const guides::Ground ground = game::groundUnder(player);
        overlay::draw(ground, g_config.scene, findings, light, junction, treated != light);
        if (mute && findings.noHonking) overlay::drawQuiet(ground, g_config.scene, cars, horns);
        if (stopForMe.marked()) overlay::drawMarked(player.pose);
        drawStatus(findings, light, treated != light, cars.size(), stopForMe.marked(), horns.count());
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
