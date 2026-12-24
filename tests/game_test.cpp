// src/vicehook/game.cpp against a stand-in ViceHook: the argument cells, the two lists of cars.
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <vector>

#include "../src/vicehook/game.h"
#include "natives.h"

static int g_failed = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAILED line %d: %s\n", __LINE__, #c); ++g_failed; } } while (0)

struct Body { float x, y, speed; uint64_t driver; bool mission, siren; };
static std::map<uint64_t, Body> g_cars;
static uint64_t g_id, g_ret[16];
static std::vector<uint64_t> g_args;
static std::vector<uint64_t> g_array;  // the game's managed array
static bool g_badList;
static int g_wanted, g_light = 2, g_entrance = 1, g_stopHorn;
static int g_marks, g_unmarks;
static float g_heading = 0.5f;
static std::map<uint64_t, bool> g_hornOff, g_silent;
static int g_cutShort;

uint64_t VirtualQuery(const void* a, MEMORY_BASIC_INFORMATION* i, uint64_t) {
    const uint64_t at = reinterpret_cast<uint64_t>(a), base = reinterpret_cast<uint64_t>(g_array.data());
    const bool ok = at >= base && at < base + g_array.size() * 8;
    *i = {const_cast<void*>(a), ok ? base + g_array.size() * 8 - at : 4096, MEM_COMMIT, DWORD(ok ? 4 : PAGE_NOACCESS)};
    return 1;
}
static int worldGetAll(int kind, Entity* out, int cap) {  // ViceHook's: knows one car of the nearby list, and one more
    CHECK(kind == 1); CHECK(cap >= 2);
    out[0].a = 2; out[0].b = 9; out[1].a = 6; out[1].b = 9;
    return 2;
}
HMODULE GetModuleHandleW(const wchar_t*) { return nullptr; }
FARPROC GetProcAddress(HMODULE, const char*) { return reinterpret_cast<FARPROC>(reinterpret_cast<void*>(worldGetAll)); }
extern "C" {
BOOL nativeExists(uint64_t) { return TRUE; }
void nativeInit(uint64_t id) { g_id = id; g_args.clear(); }
void nativePush64(uint64_t c) { g_args.push_back(c); }
uint64_t* nativeCall() {
    std::memset(g_ret, 0, sizeof(g_ret));
    auto real = [](uint64_t c) { float f; std::memcpy(&f, &c, 4); return f; };
    auto put = [](int lane, float f) { std::memcpy(reinterpret_cast<char*>(g_ret) + lane * 4, &f, 4); };
    Body* car = !g_args.empty() && g_cars.count(g_args[0]) ? &g_cars[g_args[0]] : nullptr;
    switch (g_id) {
        case 0x6471F11FF69D8A77: g_ret[0] = 1; g_ret[1] = 9; break;                                  // PLAYER_PED_ID
        case 0xE5D157829F6B52FE: CHECK(g_args.size() == 3); g_ret[0] = 100; g_ret[1] = 9; break;     // VEHICLE_PED_IS_USING
        case 0x9C8175D8D69C4A3E: if (car && car->driver) { g_ret[0] = car->driver; g_ret[1] = 9; } break;
        case 0x45EDAF98C943DDED: CHECK(g_args.size() == 3); CHECK(g_args[0] == 100); ++(g_args[2] ? g_marks : g_unmarks); break;
        case 0xA44F6468DBED263F: put(1, 2.0f); break;                                                 // forward, not unit
        case 0x5ACC207E04945AEF: if (car) put(0, car->speed); break;
        case 0xF6740262543ACD06: g_ret[0] = g_wanted; break;
        case 0xD1F0E9882BD42914: g_ret[0] = car != nullptr; break;                                    // DOES_ENTITY_EXIST
        case 0xB24B442EEC7E6F09: g_ret[0] = car && car->mission; break;
        case 0x2BD8340A7E0612F6: g_ret[0] = car && car->siren; break;
        case 0x05DEF27D30079634: CHECK(g_args.size() == 3);
            if (!g_badList) *reinterpret_cast<uint64_t*>(g_args[2]) = reinterpret_cast<uint64_t>(g_array.data());
            else *reinterpret_cast<uint64_t*>(g_args[2]) = 0x7000000000;
            break;
        case 0xA6F8F9EADD35F464: CHECK(g_args.size() == 2); g_ret[0] = g_args[0] == 2; break;  // held at a red
        case 0x59B3347D71B7FBF2: CHECK(g_args.size() == 3); CHECK(std::fmod(real(g_args[0] >> 32), 8) == 0);
            *reinterpret_cast<int*>(g_args[2]) = 41; g_ret[0] = 1; break;
        case 0x9504A68AF6E55DAB: CHECK(g_args.size() == 3); CHECK(g_args[0] == 41); g_ret[0] = uint32_t(g_entrance); break;
        case 0xC20997AF2658F6AD: CHECK(g_args.size() == 3); CHECK(g_args[0] == 41); CHECK(g_args[1] == 1);
            reinterpret_cast<int*>(g_args[2])[12] = g_light;
            // As logged in the game: x, y, z, the x of the direction, the heading in degrees, ..., the light, the seconds.
            { float* f = reinterpret_cast<float*>(g_args[2]); f[0] = 1; f[1] = 12; f[4] = g_heading; f[13] = 10.3f; } g_ret[0] = 1; break;
        case 0x1BB5DAAD21AA23D1: CHECK(g_args.size() == 2); g_ret[0] = 4; break;
        case 0x3374F13934AF2850: CHECK(g_args.size() == 4); *reinterpret_cast<float*>(g_args[2]) = 0.25f;
            *reinterpret_cast<float*>(g_args[3]) = 0.75f; g_ret[0] = real(g_args[0] >> 32) > 0; break;
        case 0x8F49AC9944BF22DD: CHECK(g_args.size() == 3);  // seats: a driver, and a passenger a mission has silenced
            if (car && int(g_args[2]) == -1) g_ret[0] = car->driver; else if (car && g_args[2] == 0) g_ret[0] = 50;
            g_ret[1] = g_ret[0] ? 9 : 0; break;
        case 0x95D3C0006CD3D2F6: g_ret[0] = g_args[0] == 50 || g_silent[g_args[0]]; break;
        case 0x90F124F047413F35: CHECK(g_args.size() == 3); ++g_cutShort; break;
        case 0xAADF1C2C629B28BF: CHECK(g_args.size() == 3); CHECK(g_args[0] != 50); g_silent[g_args[0]] = g_args[2] != 0; break;
        case 0xF7A6B2F189297C3E: CHECK(g_args.size() == 3); g_hornOff[g_args[0]] = g_args[2] == 0; break;
        case 0xF11E7CCD193A47CC: CHECK(g_args.size() == 2); ++g_stopHorn; break;
        default: if (car && g_args.size() == 3 && real(g_args[2]) == 0) { put(0, car->x); put(1, car->y); }  // coords
    }
    return g_ret;
}
}

int main() {
    g_cars[100] = {0, 0, 0, 1, false, false};
    g_cars[2] = {0, -7, 0, 12, false, false};     // traffic
    g_cars[3] = {0, -14, 0, 13, true, false};     // a mission's
    g_cars[4] = {3, -7, 0, 14, false, true};      // police, siren on
    g_cars[5] = {0, -20, 0, 0, false, false};     // parked, no driver
    g_cars[6] = {0, -45, 8, 15, false, false};    // traffic too, only in ViceHook's list
    g_cars[7] = {0, -90, 8, 16, false, false};    // too far away
    g_array = {0, 0, 6, 0, 0};
    for (uint64_t id : {100, 2, 3, 4, 5, 7}) { g_array.push_back(id); g_array.push_back(9); }

    CHECK(game::missingNatives().empty());
    world::Player p = game::readPlayer();
    CHECK(p.driving); CHECK(p.pose.forwardY == 1.0f);
    {   // The cars near the player, from both lists, each once.
        game::Traffic traffic;
        const auto check = [&](uint32_t ms, size_t expected, bool ask = true) {
            const auto& cars = traffic.read(p, 55, ask, ms);
            CHECK(cars.size() == expected);
            for (const world::Car& c : cars) {
                CHECK(c.traffic == (c.id.a == 2 || c.id.a == 6)); CHECK(c.atRedLight == (ask && c.id.a == 2)); CHECK(c.id.a != 100);
            }
        };
        check(0, 5); g_badList = true; check(400, 5);  // once seen, they stay
        traffic.clear(); check(500, 2); g_badList = false; check(800, 2); check(850, 5);  // looked up again only after 1/3 s
        check(1200, 5, false);  // the light says red already
        CHECK(traffic.read(p, 10, true, 1600).size() == 2);  // range
    }
    {   // Positions are read ten times a second, and go on with the car's speed in between.
        game::Traffic traffic;
        const auto y = [&](uint32_t ms) { for (const world::Car& c : traffic.read(p, 55, true, ms)) if (c.id.a == 2) return c.pose.y; return 99.0f; };
        g_cars[2].speed = 10;
        CHECK(y(0) == -7); g_cars[2].y = -6; CHECK(std::fabs(y(16) + 6.84f) < 0.001f); CHECK(std::fabs(y(50) + 6.5f) < 0.001f);
        CHECK(y(100) == -6); g_cars[2].y = -7; g_cars[2].speed = 0; CHECK(y(200) == -7); CHECK(y(250) == -7);
    }
    {   // The light, by its number in the game; no entrance near is unknown.
        CHECK(game::Junction::missingNatives().empty());
        game::Junction junction;
        CHECK(junction.read(p, 0) == scene::Light::Red);
        g_light = 0; CHECK(junction.read(p, 100) == scene::Light::Red);  // read again only after 0.2 s
        CHECK(junction.read(p, 200) == scene::Light::Green);
        g_light = 1; CHECK(junction.read(p, 400) == scene::Light::Amber);
        g_light = 3; CHECK(junction.read(p, 600) == scene::Light::Unknown);
        CHECK(junction.entrance() == 1); CHECK(junction.phases() == 4);
        guides::Point at; CHECK(junction.position(&at)); CHECK(at.x == 1); CHECK(at.y == 12);
        float x = 0, y = 0; CHECK(game::toScreen(at, &x, &y)); CHECK(x == 0.25f); CHECK(y == 0.75f);
        CHECK(!game::toScreen({0, -5, 0}, &x, &y));
        g_entrance = -1; CHECK(junction.read(p, 800) == scene::Light::Unknown); CHECK(junction.entrance() == -1);
        CHECK(!junction.position(&at)); CHECK(junction.secondsLeft() == -1);
        // An entrance for the oncoming side, just past a junction, isn't the player's light.
        g_entrance = 1; g_light = 2; g_heading = 180; CHECK(junction.read(p, 1000) == scene::Light::Unknown); CHECK(!junction.position(&at));
        g_heading = 340; CHECK(junction.read(p, 1200) == scene::Light::Red); CHECK(std::fabs(junction.secondsLeft() - 10.3f) < 0.01f); 
    }
    {   // The player's car is marked once a second, and unmarked once.
        game::StopForMe mark;
        mark.set(false, 0); CHECK(g_marks == 0); CHECK(g_unmarks == 0);
        mark.set(true, 100); mark.set(true, 600); CHECK(g_marks == 1); mark.set(true, 1100); CHECK(g_marks == 2);
        mark.set(false, 1200); mark.set(false, 1300); CHECK(g_unmarks == 1);
    }
    {   // Horns go off once per car, and on again.
        game::Horns horns;
        horns.apply({{2, 9}}, 0); CHECK(g_hornOff[2]); CHECK(g_stopHorn == 1); CHECK(horns.count() == 1); CHECK(horns.isOff({2, 9})); CHECK(!horns.isOff({3, 9}));
        CHECK(g_silent[12]); CHECK(g_cutShort == 1);
        g_cars[12] = {0, 0, 0, 0, false, false};  // the driver is still there
        horns.apply({{2, 9}}, 2000); CHECK(g_stopHorn == 1); CHECK(g_cutShort == 1);
        horns.apply({}, 2016); CHECK(!g_hornOff[2]); CHECK(!g_silent[12]); CHECK(horns.count() == 0);
        g_hornOff.clear(); horns.apply({{77, 9}}, 0); CHECK(g_hornOff.empty());  // gone
    }
    g_wanted = 1; CHECK(!game::readPlayer().driving);
    g_wanted = 0; g_cars[100].driver = 77; CHECK(!game::readPlayer().driving);  // a passenger
    std::printf(g_failed ? "%d checks failed\n" : "game: all checks passed\n", g_failed);
    return g_failed != 0;
}
