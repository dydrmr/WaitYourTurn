// src/vicehook/game.cpp against a stand-in ViceHook: the argument cells, the two lists of cars.
#include <algorithm>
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
struct Way { float x, y, heading; };
struct Crossroads { float x, y; std::vector<Way> ways; };
static std::vector<Crossroads> g_roads;  // when there are any, the junctions are these
static bool g_roadClosed, g_wrongBit;  // g_wrongBit: each node has the other kind's closing flag
static float g_bridgeY = 9999, g_armY = 7;  // the drawbridge's road node, how far ahead the arm is
static uint64_t g_armModel = 0x542481A9CAEF9406;
static float g_gateY = 9999, g_nodeY = 9999, g_armUp = 9999;  // the gate, the crossing's road node, how high above the car's middle the arm is
static int g_flagsAt = 0x18;  // where the game reads the wanted flags
static bool g_train, g_meHeld, g_anywhere;  // anywhere: a junction may be asked for at a stop mark too
static std::vector<std::pair<float, float>> g_marksAt;  // more of them, for the search for all
static float g_stopX = 0, g_stopY = 9999, g_middleY = 9999;  // the road node marked for a stop sign, and the junction's
static bool g_canNear = true;  // whether ViceHook can search by radius
static int g_calls, g_wholeLists;

static ULONGLONG g_tick = 5000;
ULONGLONG GetTickCount64() { return g_tick; }
SIZE_T VirtualQuery(const void* a, MEMORY_BASIC_INFORMATION* i, SIZE_T) {
    CHECK(a == g_array.data());
    i->RegionSize = 3 * 1024 * 1024;
    return sizeof(*i);
}
HANDLE GetCurrentProcess() { return nullptr; }
int ReadProcessMemory(HANDLE, const void* a, void* out, SIZE_T size, SIZE_T* done) {
    const uint64_t at = reinterpret_cast<uint64_t>(a), base = reinterpret_cast<uint64_t>(g_array.data());
    if (at < base || at + size > base + g_array.size() * 8) return 0;
    std::memcpy(out, a, size);
    *done = size;
    return 1;
}
static int worldGetNear(int kind, const Vector3* pos, float radius, Entity* out, int cap) {  // knows the even ones, nearest first
    CHECK(kind == 1); if (!g_canNear) return -1;
    std::multimap<float, uint64_t> near;
    for (const auto& c : g_cars) { const float d = std::hypot(c.second.x - pos->x, c.second.y - pos->y); if (c.first % 2 == 0 && c.first != 900 && d <= radius) near.insert({d, c.first}); }
    int n = 0; for (const auto& c : near) if (n < cap) { out[n].a = c.second; out[n++].b = 9; }
    return n;
}
static int worldGetAll(int kind, Entity* out, int cap) {  // ViceHook's: knows one car of the nearby list, and one more
    ++g_wholeLists; CHECK(kind == 1); CHECK(cap >= 2);
    out[0].a = 2; out[0].b = 9; out[1].a = 6; out[1].b = 9;
    return 2;
}
HMODULE GetModuleHandleW(const wchar_t*) { return nullptr; }
FARPROC GetProcAddress(HMODULE, const char* name) { return reinterpret_cast<FARPROC>(!std::strcmp(name, "worldGetNear") ? reinterpret_cast<void*>(worldGetNear) : reinterpret_cast<void*>(worldGetAll)); }
extern "C" {
BOOL nativeExists(uint64_t) { return TRUE; }
void nativeInit(uint64_t id) { g_id = id; g_args.clear(); }
void nativePush64(uint64_t c) { g_args.push_back(c); }
uint64_t* nativeCall() {
    ++g_calls;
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
        case 0xA6F8F9EADD35F464: CHECK(g_args.size() == 2); g_ret[0] = g_args[0] == 2 || (g_args[0] == 100 && g_meHeld); break;  // held at a red
        case 0x59B3347D71B7FBF2: CHECK(g_args.size() == 3); CHECK(g_anywhere || std::fmod(real(g_args[0] >> 32), 8) == 0);
            if (!g_roads.empty()) { int best = 0; const auto d = [&](int i) { return std::hypot(g_roads[size_t(i)].x - real(g_args[0]), g_roads[size_t(i)].y - real(g_args[0] >> 32)); };
                for (int i = 1; i < int(g_roads.size()); ++i) if (d(i) < d(best)) best = i;
                *reinterpret_cast<int*>(g_args[2]) = best; g_ret[0] = 1; break; }
            *reinterpret_cast<int*>(g_args[2]) = 41; g_ret[0] = 1; break;
        case 0x9504A68AF6E55DAB: CHECK(g_args.size() == 3);
            if (!g_roads.empty()) { const auto& w = g_roads[g_args[0]].ways; int best = 0; const auto d = [&](int i) { return std::hypot(w[size_t(i)].x - real(g_args[1]), w[size_t(i)].y - real(g_args[1] >> 32)); };
                for (int i = 1; i < int(w.size()); ++i) if (d(i) < d(best)) best = i;
                g_ret[0] = d(best) < 30 ? uint32_t(best) : 0xFFFFFFFF; break; } CHECK(g_args[0] == 41); g_ret[0] = uint32_t(g_entrance); break;
        case 0xC20997AF2658F6AD: CHECK(g_args.size() == 3);
            if (!g_roads.empty()) { const Way& w = g_roads[g_args[0]].ways[g_args[1]]; float* f = reinterpret_cast<float*>(g_args[2]); f[0] = w.x; f[1] = w.y; f[4] = w.heading; reinterpret_cast<int*>(g_args[2])[12] = 3; g_ret[0] = 1; break; } CHECK(g_args[0] == 41); CHECK(g_args[1] == 1);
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
        case 0xB6C9BC961EBC05DD: CHECK(g_args.size() == 7); CHECK(real(g_args[2]) > 0);  // the closest object, one model
            if (g_args[3] == 0x542481A9CAEF9406 && g_gateY < 9999) { g_ret[0] = 900; g_ret[1] = 9; g_cars[900] = {4, g_gateY, 0, 0, false, false}; } break;
        case 0x079672557DDCDDD8: { CHECK(g_args.size() == 1); CHECK(g_args[0] % 16 == 0);
            uint64_t want; std::memcpy(&want, reinterpret_cast<char*>(g_args[0]) + g_flagsAt, 8);
            g_ret[0] = want == 0 ? 0x10002 : want == 1ull << 34 && g_nodeY < 9999 ? 0x20002 : want == 1ull << 37 && g_bridgeY < 9999 ? 0x20003 : 0xFFFFFFFF;
            float ask[5]; std::memcpy(ask, reinterpret_cast<char*>(g_args[0]), 20);
            if (want == 1ull << 29 && std::hypot(g_stopX - ask[0], g_stopY - ask[1]) < ask[4]) g_ret[0] = 0x30002;
            float best = ask[4];
            if (want == 1ull << 29) for (size_t i = 0; i < g_marksAt.size(); ++i) { const float d = std::hypot(g_marksAt[i].first - ask[0], g_marksAt[i].second - ask[1]); if (d < best) { best = d; g_ret[0] = uint32_t(0x50000 + i); } }
            if (want == 1ull << 4 && std::hypot(ask[0], g_middleY - ask[1]) < ask[4]) g_ret[0] = 0x40002;
            break; }
        case 0x6A8C223DC7097FB8: CHECK(g_args.size() == 2); CHECK(g_args[0] == 0x20003 || g_args[0] == 0x20002); CHECK(g_args[1] < 25); g_ret[0] = g_roadClosed && g_args[1] == ((g_args[0] == 0x20002) != g_wrongBit ? 18 : 21); break;
        case 0x0B0F4C34A7D65FD5: g_ret[0] = 1; break;
        case 0xDB211E0471728D00: CHECK(g_args[0] >= 0x20002); CHECK(g_args[1] % 16 == 0);
            reinterpret_cast<float*>(g_args[1])[1] = g_args[0] == 0x20002 ? g_nodeY : g_args[0] == 0x20003 ? g_bridgeY : g_args[0] == 0x30002 ? g_stopY : g_middleY;
            if (g_args[0] == 0x30002) reinterpret_cast<float*>(g_args[1])[0] = g_stopX;
            if (g_args[0] >= 0x50000) { reinterpret_cast<float*>(g_args[1])[0] = g_marksAt[g_args[0] - 0x50000].first; reinterpret_cast<float*>(g_args[1])[1] = g_marksAt[g_args[0] - 0x50000].second; }
            break;
        case 0x6DEF2C9A2589560C: g_ret[0] = g_args[0] == 900 ? g_armModel : g_args[0] == 7 && g_train ? 77 : 5; break;
        case 0x3E120E8B03F73707: g_ret[0] = g_args[0] == 77; break;
        case 0x5CE1AA79C886F927: CHECK(g_args.size() == 8); CHECK(g_args[5] == 100);  // a ray: remembered by its height
            CHECK(std::fabs(real(g_args[2] >> 32) - 25) < 0.01f); g_ret[0] = 1000 + uint32_t(std::lround(real(g_args[1]) * 1000)); break;
        case 0xAEF704E212175383: { CHECK(g_args.size() == 6); CHECK(g_args[4] % 16 == 0); g_ret[0] = 2;
            const float up = (float(g_args[0]) - 1000) / 1000;
            if (std::fabs(up - g_armUp) < 0.05f) { *reinterpret_cast<uint64_t*>(g_args[1]) = 1; reinterpret_cast<float*>(g_args[2])[1] = g_armY;
                reinterpret_cast<uint64_t*>(g_args[4])[0] = 900; reinterpret_cast<uint64_t*>(g_args[4])[1] = 9; } break; }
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
    for (const bool canNear : {true, false}) {  // The cars near the player, from both lists, each once.
        g_canNear = canNear; g_wholeLists = 0; uint32_t frame = 0;
        game::Traffic traffic;
        const auto check = [&](uint32_t ms, size_t expected, bool ask = true) {
            for (; frame < ms; frame += 10) traffic.read(p, 55, ask, frame);
            const auto& cars = traffic.read(p, 55, ask, ms); frame = ms + 10;
            CHECK(cars.size() == expected);
            for (const world::Car& c : cars) {
                CHECK(c.traffic == (c.id.a == 2 || c.id.a == 6)); CHECK(c.atRedLight == (ask && c.id.a == 2)); CHECK(c.id.a != 100);
            }
        };
        const size_t listed = canNear ? 3 : 2;  // without the nearby list: the even ones, or the two of the whole list
        check(0, 5); g_badList = true; check(700, 5);  // once seen, they stay
        traffic.clear(); check(800, listed); g_badList = false; check(1030, listed); check(1400, 5);  // listed again only after 1/3 s
        check(2100, 5, false);  // the light says red already
        for (; frame < 2800; frame += 10) traffic.read(p, 10, true, frame);
        CHECK(traffic.read(p, 10, true, 2800).size() == 2);  // range
        CHECK(game::listed().game == int(g_array[2])); CHECK(game::listed().hook > 0); CHECK(game::scanMemory() == 3);
        CHECK(traffic.wholeList() == !canNear); CHECK(g_wholeLists == (canNear ? 0 : 1));
        g_tick += 999; traffic.read(p, 55, true, 4000); CHECK(g_wholeLists == (canNear ? 0 : 1));  // asked at most once a second
        g_tick += 1; traffic.read(p, 55, true, 5000); CHECK(g_wholeLists == (canNear ? 0 : 2));
        g_canNear = true;
    }
    {   // Positions are read ten times a second, and go on with the car's speed in between.
        game::Traffic traffic;
        const auto y = [&](uint32_t ms) { for (const world::Car& c : traffic.read(p, 55, true, ms)) if (c.id.a == 2) return c.pose.y; return 99.0f; };
        g_cars[2].speed = 10;
        CHECK(y(0) == -7); g_cars[2].y = -6; CHECK(std::fabs(y(16) + 6.84f) < 0.001f); CHECK(std::fabs(y(50) + 6.5f) < 0.001f);
        CHECK(y(100) == -6); g_cars[2].y = -7; g_cars[2].speed = 0; CHECK(y(200) == -7); CHECK(y(250) == -7);
    }
    {   // Heavy traffic: no frame has much to do, all are there soon, and each is still read ten times and checked three times a second.
        const auto before = g_cars; const auto array = g_array; const uint64_t first = 1000;
        for (uint64_t i = 0; i < 60; ++i) g_cars[first + i * 2] = {4, -float(i % 50) - 3, 3, 12, false, false};
        for (uint64_t i = 0; i < 300; ++i) g_cars[5000 + i * 2] = {200, float(i), 0, 12, false, false};
        for (const uint32_t frameMs : {7, 16, 33, 50}) {
            game::Traffic traffic; int most = 0; uint32_t full = 0;
            for (uint32_t ms = 0; ms < 3000; ms += frameMs) {
                for (auto& c : g_cars) if (c.first >= first && c.first < 5000) c.second.y -= 0.003f * float(frameMs);
                if (ms == 0) for (auto& c : g_cars) if (c.first >= first && c.first < 5000) c.second.y += 0.003f * float(frameMs);
                if (ms > 1500 && ms - frameMs <= 1500) g_cars[first].driver = 0;  // this one's driver gets out
                g_calls = 0; const auto& cars = traffic.read(p, 100, true, ms); most = std::max(most, g_calls);
                if (!full && cars.size() >= 65) full = ms + 1;
                for (const world::Car& c : cars) if (c.id.a >= first) CHECK(std::fabs(c.pose.y - g_cars[c.id.a].y) < 0.7f);
                if (ms > 2300) for (const world::Car& c : cars) if (c.id.a == first) CHECK(!c.traffic);
            }
            CHECK(full > 0); CHECK(full <= 10 * frameMs + 1); CHECK(most <= (frameMs <= 16 ? 160 : 330));
            if (most > 330) std::printf("%d calls at %u ms\n", most, frameMs);
        }
        {   // The horns too: a few cars a frame, all soon, and then once a second each.
            game::Horns horns; std::vector<world::Id> all; int most = 0;
            for (uint64_t i = 0; i < 30; ++i) all.push_back({first + i * 2, 9});
            for (uint32_t ms = 0; ms < 3000; ms += 16) { g_calls = 0; horns.apply(all, ms); most = std::max(most, g_calls); if (ms == 160) CHECK(horns.count() == 30); }
            CHECK(most <= 60); horns.apply({}, 3000); CHECK(horns.count() == 0);
        }
        g_cars = before; g_array = array; g_hornOff.clear(); g_silent.clear(); g_stopHorn = g_cutShort = 0;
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
    {   // The crossing: by its gate or its road node, wherever the flags go, only in front and near.
        const auto found = [&](game::Crossing& c, uint32_t ms) { guides::Point at; c.read(p, false, ms); c.readExtras(p, ms); return c.gate(&at) || c.node(&at); };
        for (const int flagsAt : {0x14, 0x18}) {
            g_flagsAt = flagsAt;
            game::Crossing crossing; guides::Point at;
            CHECK(!found(crossing, 0)); CHECK(!crossing.node(&at));
            g_nodeY = 12; CHECK(!found(crossing, 400)); CHECK(found(crossing, 500));
            CHECK(crossing.node(&at)); CHECK(at.y == 12); CHECK(!crossing.gate(&at));
            g_nodeY = -3; CHECK(!found(crossing, 1000)); g_nodeY = 9999;
            g_gateY = 8; CHECK(found(crossing, 1500)); CHECK(crossing.gate(&at)); CHECK(at.x == 4);
            g_gateY = 40; CHECK(!found(crossing, 2000)); g_gateY = 9999;
        }
        g_flagsAt = 0x40;  // read somewhere else altogether: better no node than any node
        game::Crossing lost; g_nodeY = 12; CHECK(!found(lost, 0)); g_nodeY = 9999;
    }
    {   // The arm across the lane, at a height that only the second set of rays meets; not looked for while driving.
        g_gateY = 8; g_cars[900] = {4, 8, 0, 0, false, false};
        game::Crossing crossing; g_armUp = 0.6f;
        CHECK(!crossing.read(p, true, 0)); CHECK(crossing.read(p, true, 200));
        g_armUp = 9999; CHECK(!crossing.read(p, true, 400)); g_armUp = 0.6f;
        CHECK(!crossing.read(p, false, 600));
        g_train = true; crossing.read(p, true, 1600); CHECK(crossing.describe().find("train none") != std::string::npos); crossing.readExtras(p, 1600); CHECK(crossing.describe().find("train 90 m") != std::string::npos);
        g_gateY = g_armUp = 9999; g_train = false; g_cars.erase(900);
    }
    {   // A drawbridge: closed by any of its gates, further off than a crossing's, or by its mark while the game holds the car.
        g_flagsAt = 0x18; g_armUp = 0.6f; g_cars[900] = {4, 8, 0, 0, false, false};
        const auto closed = [&](uint64_t model, float armY) {
            g_armModel = model; g_armY = armY; game::Crossing c; c.read(p, true, 0); const bool is = c.read(p, true, 200);
            CHECK(is == c.seen().gateDown); CHECK(c.seen().atBridge == (is && model != 0x542481A9CAEF9406)); return is;
        };
        for (const uint64_t gate : {0x7D893C06583C94EAull, 0x913C7345011FF3BFull, 0xE841789F4AE6D65Cull, 0x4A791538CEDCC2E5ull})
            { CHECK(closed(gate, 9)); CHECK(closed(gate, 22)); }
        CHECK(closed(0x542481A9CAEF9406, 15)); CHECK(!closed(0x542481A9CAEF9406, 20)); CHECK(!closed(5, 9));
        g_armModel = 0x7D893C06583C94EA; g_armY = 9;
        game::Crossing c; c.read(p, true, 0); CHECK(c.read(p, true, 200)); CHECK(c.describe().find("BRIDGE GATE DOWN 9 m") != std::string::npos);
        g_armUp = 9999; CHECK(!c.read(p, true, 400)); CHECK(c.seen().atBridge); CHECK(!c.read(p, false, 600)); CHECK(!c.seen().atBridge);
        g_bridgeY = 12; guides::Point at; CHECK(!c.read(p, true, 1200)); CHECK(c.bridge(&at)); CHECK(at.y == 12); CHECK(!c.node(&at));  // open: changes nothing
        g_meHeld = true; CHECK(c.read(p, true, 1400)); CHECK(c.seen().atBridge); CHECK(!c.seen().gateDown);
        g_meHeld = false; CHECK(!c.read(p, true, 1600));
        // The game closes the road before the gate comes down. It only counts while standing, and near the mark.
        g_roadClosed = true; CHECK(c.read(p, true, 2100)); CHECK(c.seen().atBridge); CHECK(!std::strcmp(c.seen().closedBy, "by the road")); CHECK(c.describe().find("bridge mark 12 m CLOSED") != std::string::npos);
        CHECK(!c.read(p, false, 2700)); CHECK(c.seen().bridgeClosed); CHECK(!c.seen().roadClosed); g_bridgeY = 40; CHECK(!c.read(p, true, 3300)); CHECK(!c.seen().bridgeClosed); g_bridgeY = 12; CHECK(c.read(p, true, 3900));
        g_roadClosed = false; CHECK(!c.read(p, true, 4500));
        // The same at a railroad crossing.
        g_bridgeY = 9999; g_nodeY = 12; game::Crossing r; CHECK(!r.read(p, true, 0)); r.readExtras(p, 0); CHECK(r.describe().find("road mark 12 m, flags 0,") != std::string::npos);
        g_roadClosed = true; CHECK(r.read(p, true, 500)); r.readExtras(p, 500); CHECK(r.seen().roadClosed); CHECK(!r.seen().bridgeClosed); CHECK(!r.seen().atBridge); CHECK(!std::strcmp(r.seen().closedBy, "by the road"));
        CHECK(r.describe().find("road mark 12 m CLOSED, flags 40000,") != std::string::npos); CHECK(!r.read(p, false, 1000)); g_roadClosed = false; CHECK(!r.read(p, true, 1500));
        g_roadClosed = g_wrongBit = true; CHECK(!r.read(p, true, 4500)); g_nodeY = 9999; g_bridgeY = 12; CHECK(!r.read(p, true, 7500)); g_roadClosed = g_wrongBit = false;
        // The post of a gate that is up is no arm across the lane.
        g_armUp = 0.6f; g_cars[900] = {0.5f, 9, 0, 0, false, false}; CHECK(!closed(0x7D893C06583C94EA, 9)); CHECK(closed(0x7D893C06583C94EA, 11));
        g_armUp = 9999; g_bridgeY = 9999; g_armY = 7; g_armModel = 0x542481A9CAEF9406; g_cars.erase(900);
    }
    {   // Closed without a gate: the game holds the player's car near a crossing, or a train is close to a marked one.
        g_flagsAt = 0x18; g_train = true;
        const auto closed = [&](bool marked, bool held, float trainAt, bool standing = true) {
            g_nodeY = marked ? 12 : 9999; g_meHeld = held; g_cars[7].y = -trainAt;
            game::Crossing c; const bool is = c.read(p, standing, 0); CHECK(is == (standing && c.seen().closedBy != nullptr)); return is;
        };
        CHECK(closed(true, true, 900)); CHECK(closed(false, true, 100)); CHECK(!closed(false, true, 900)); CHECK(!closed(true, true, 900, false));
        CHECK(closed(true, false, 50)); CHECK(!closed(true, false, 90)); CHECK(!closed(false, false, 20)); CHECK(!closed(true, false, 50, false));
        g_nodeY = 9999; g_meHeld = g_train = false; g_cars[7].y = -90;
    }
    {   const game::Junction none;  // A stop sign: the mark near the player and a junction beyond it, wherever the flags go.
        for (const int flagsAt : {0x14, 0x18}) {
            g_flagsAt = flagsAt;
            const auto here = [&](float x, float mark, float middle) { g_stopX = x; g_stopY = mark; g_middleY = middle; game::StopSign s; const bool is = s.read(p, none, false, 0); CHECK(s.seen().canSearch); CHECK(is == s.seen().here); return is; };
            CHECK(here(0, 4, 13)); CHECK(here(3, 4, 13)); CHECK(here(0, -5, 6)); CHECK(here(0, 1, 23)); CHECK(here(0, 12, 14));
            CHECK(!here(0, 9999, 13)); CHECK(!here(0, 4, 9999)); CHECK(!here(0, 4, -4));  // no mark, no junction, on the way out of one
            CHECK(!here(10, 4, 13)); CHECK(here(7, 4, 13)); CHECK(!here(0, 20, 30)); CHECK(!here(0, -7, -1)); CHECK(!here(0, 4, 40));  // another road, too far, past it
        }
        g_stopX = 0; g_stopY = 4; g_middleY = 13; game::StopSign s; guides::Point at;
        CHECK(s.read(p, none, false, 0)); CHECK(s.node(&at)); CHECK(at.y == 4); g_calls = 0; CHECK(s.read(p, none, false, 400)); CHECK(g_calls == 0);  // read twice a second
        CHECK(s.describe() == "stop sign: road mark 4 m at 0.0 4.0, entrance none, nearest junction 0.0 13.0");
        CHECK(s.read(p, none, false, 500)); CHECK(g_calls > 0); CHECK(g_calls <= 12);
        g_stopY = 9999; CHECK(!s.read(p, none, false, 1000)); CHECK(!s.node(&at)); g_middleY = 9999;
        // Another junction's node is nearer to the mark, behind it: the entrance tells, unless it is for the other direction or far off.
        g_anywhere = true; g_flagsAt = 0x18; g_entrance = 1; g_light = 3; g_stopY = 4; g_middleY = -4;
        const auto by = [&](float heading, float mark) { g_heading = heading; g_stopY = mark; game::Junction j; CHECK(j.read(p, 0) == scene::Light::Unknown); game::StopSign t; const bool is = t.read(p, j, true, 0); CHECK(t.seen().entranceOnly); return is; };
        CHECK(by(340, 4)); CHECK(!by(180, 4)); CHECK(!by(340, -4)); g_middleY = 9999; CHECK(by(340, 4)); CHECK(!by(180, 4)); CHECK(!by(340, 9999));
        // On the way out of the junction, with another one ahead: the entrance (at y 12) is at the mark, but for oncoming cars.
        const auto out = [&](float heading, float mark, float middle) { g_heading = heading; g_stopY = mark; g_middleY = middle; game::Junction j; j.read(p, 0); game::StopSign t; return t.read(p, j, true, 0); };
        CHECK(!out(180, 9, 20)); CHECK(out(0, 9, 20)); CHECK(!out(90, 9, 20)); CHECK(out(180, 2, 13));  // the last: one on the far side of a small junction
        g_flagsAt = 0x40; g_stopY = 4; g_middleY = 13; game::StopSign lost; CHECK(!lost.read(p, none, false, 0)); CHECK(!lost.seen().canSearch);
        g_flagsAt = 0x18; g_stopY = g_middleY = 9999;
    }
    {   // A T-junction from a game log: a mark halfway between two junctions, nearer to the middle of the wrong one.
        // The car stands at 0 0 facing y here, so the places are turned to that: along the road and to the right of it.
        const auto stand = [&](float x, float y, float fx, float fy) {
            const auto along = [=](float px, float py) { return (px - x) * fx + (py - y) * fy; }; const auto right = [=](float px, float py) { return (px - x) * fy - (py - y) * fx; };
            const float turned = std::atan2(fx, fy) * 57.29578f;  // degrees that the turn adds to a heading
            const auto way = [&](float px, float py, float dx, float dy) { return Way{right(px, py), along(px, py), std::atan2(-dx, dy) * 57.29578f + turned}; };
            g_roads = {{right(-1396.3f, -609.5f), along(-1396.3f, -609.5f), {way(-1412.2f, -618.3f, 1, 0.1f), way(-1412.7f, -613.5f, 1, 0.1f), way(-1403.1f, -589.8f, 0.22f, -0.98f)}},
                       {right(-1427.3f, -612.4f), along(-1427.3f, -612.4f), {way(-1420.7f, -609.5f, -1, -0.1f), way(-1427.7f, -604.9f, 0.13f, -0.99f)}}};
            g_marksAt = {{right(-1412.9f, -611.1f), along(-1412.9f, -611.1f)}}; g_anywhere = true;
            game::Junction j; CHECK(j.read(p, 0) == scene::Light::Unknown); game::StopSign sign; return sign.read(p, j, true, 0);
        };
        CHECK(stand(-1417.2f, -618.6f, 0.995f, 0.1f)); CHECK(stand(-1414.7f, -618.5f, 0.9998f, 0.02f));  // towards it, in the outer lane...
        CHECK(stand(-1415.2f, -613.8f, 0.995f, 0.1f)); CHECK(stand(-1415.7f, -613.2f, 0.995f, 0.1f));    // ...and in the inner one
        CHECK(!stand(-1409.3f, -606.7f, -0.963f, -0.27f)); CHECK(!stand(-1409.6f, -606.6f, -0.98f, -0.2f)); CHECK(!stand(-1416.8f, -609.1f, -0.888f, -0.46f));  // away
        game::StopMarks marks; for (uint32_t ms = 0; ms < 700; ms += 16) marks.read(p, true, ms);
        CHECK(marks.marks().size() == 1); CHECK(marks.marks()[0].hasDirection); CHECK(marks.marks()[0].dirY < -0.8f);  // the arrow is against the way the player faces
        // A nearer entrance that is only loaded later takes over.
        const auto all = g_roads; g_roads = {all[1]}; g_roads[0].ways[0].x = g_marksAt[0].first; g_roads[0].ways[0].y = g_marksAt[0].second + 4;
        game::StopMarks late; for (uint32_t ms = 0; ms < 700; ms += 16) late.read(p, true, ms);
        CHECK(late.marks()[0].dirY > 0.8f); g_roads.push_back(all[0]); for (uint32_t ms = 2800; ms < 2900; ms += 16) late.read(p, true, ms); CHECK(late.marks()[0].dirY < -0.8f);
        g_roads.clear(); g_marksAt.clear();
    }
    {   // All marks near, each once, soon and with little to do in a frame. A direction only where an entrance is (it's at 1 12).
        g_marksAt = {{3, 10}, {-20, 5}, {-14, 5}, {30, -30}, {0, 48}, {60, 60}, {-200, 0}}; g_entrance = 1; g_heading = 90; world::Player q = p;
        game::StopMarks marks; int most = 0, ms = 0; std::vector<std::string> log;
        const auto run = [&](int until) { for (; ms < until; ms += 16) { g_calls = 0; marks.read(q, true, uint32_t(ms)); if (ms) most = std::max(most, g_calls); const std::string line = marks.news(); if (!line.empty()) log.push_back(line); } };
        run(700); CHECK(marks.marks().size() == 5); CHECK(most <= 15); CHECK(log.size() == 5);
        for (const auto& m : marks.marks()) { CHECK(m.hasDirection == (m.at.x == 3)); if (m.hasDirection) { CHECK(std::fabs(m.dirX + 1) < 0.01f); CHECK(std::fabs(m.dirY) < 0.01f); } }
        CHECK(std::count(log.begin(), log.end(), "stop mark at 3.0 10.0: traffic drives -1.00 -0.00, entrance 2.8 m off") == 1);
        g_calls = 0; marks.read(q, true, uint32_t(ms)); CHECK(g_calls == 0);  // all known: nothing to ask
        q.pose.x = -200; run(1500); CHECK(marks.marks().size() == 1); CHECK(log.size() == 6);  // elsewhere
        q.pose.x = 0; g_entrance = -1; g_marksAt = {{3, 10}}; game::StopMarks dark; dark.read(q, true, 0); dark.read(q, true, 0); CHECK(dark.marks().size() == 1); CHECK(!dark.marks()[0].hasDirection); CHECK(dark.news() == "stop mark at 3.0 10.0: direction unknown, no junction entrance near");
        g_entrance = 1; dark.read(q, true, 1000); CHECK(!dark.marks()[0].hasDirection); for (int i = 0; i < 9; ++i) dark.read(q, true, 2100 + i); CHECK(dark.marks()[0].hasDirection);  // asked again
        g_marksAt.clear(); g_anywhere = false;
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
