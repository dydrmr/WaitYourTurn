// src/core/panel.cpp: what the debug panel says. With an argument it prints one state's rows, to make a picture of.
#include <cstdio>
#include <cstring>

#include "../src/core/panel.h"

using panel::Row;
static int g_failed = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAILED line %d: %s\n", __LINE__, #c); ++g_failed; } } while (0)

static std::string value(const panel::State& s, const char* label) {
    for (const Row& r : panel::rows(s)) if (r.kind == Row::Pair && r.label == label) return r.value;
    return "no such row";
}
static const Row* find(const std::vector<Row>& rows, const char* label) {
    for (const Row& r : rows) if (r.label == label) return &r;
    return nullptr;
}
static double g_clock;
static double clockNow() { return g_clock; }
static std::string top(const panel::State& s) { return panel::rows(s).front().label; }

int main(int argc, char** argv) {
    panel::State driving; driving.crossing.canSearch = true; driving.cars = 9;
    panel::Performance perf;
    perf.mod = "test build 39"; perf.hook = "0.36.0 release 1a2b3c4"; perf.game = "Xbox Series 1.0.2.1"; perf.plugins = 6;
    perf.hookAverage = 0.231f; perf.hookMost = 1.62f; perf.gameCars = 14; perf.hookCars = 9; perf.scanMs = 0.31; perf.scanMb = 64;
    perf.cost.known = true; perf.cost.mod = {0.081, 0.42}; perf.cost.frame = 16.68; perf.cost.timing = 0.0012;
    const double times[][2] = {{0.003, 0.012}, {0.006, 0.02}, {0.002, 0.03}, {0.004, 0.11}, {0.019, 0.24}, {0, 0.001}, {0.002, 0.06}, {0.004, 0.09}, {0.036, 0.17}, {0.005, 0.12}, {0.152, 1.21}};
    for (int i = 0; i < cost::kParts; ++i) perf.cost.parts[i] = {times[i][0], times[i][1]};
    panel::State red = driving;
    red.findings.stopped = red.findings.red = red.findings.heldUp = true;
    red.findings.ownLaneAtRed = 2; red.findings.nextLanesAtRed = 1;
    red.light = scene::Light::Red; red.junction = red.hasLights = true; red.secondsLeft = 12;
    red.noPassing = true; red.quiet = 4; red.crossing.heldByGame = true;
    panel::State gate = driving;
    gate.findings.stopped = gate.findings.atCrossing = gate.findings.heldUp = true;
    gate.noPassing = true; gate.quiet = 3;
    gate.crossing.gate = 9; gate.crossing.roadMark = 14; gate.crossing.inTheWay = 7; gate.crossing.gateDown = true; gate.crossing.closedBy = "by the gate"; gate.crossing.train = 86;
    panel::State thing = red;  // the longest texts
    thing.light = scene::Light::Green; thing.asRed = thing.ignoringGreen = true;
    thing.findings.ownLaneAtRed = 10; thing.findings.nextLanesAtRed = 10;
    thing.findings.carAhead = true; thing.findings.carAheadDistance = 7.24f;
    thing.crossing.inTheWay = 5; thing.crossing.model = 0xD4E2F709C3C8A8DDull; thing.crossing.canSearch = false;
    panel::State sign = driving;
    sign.findings.stopped = sign.findings.atStopSign = sign.findings.heldUp = sign.noPassing = sign.junction = true; sign.quiet = 2; sign.findings.stopSignLeft = 23;
    sign.stopSign = {true, 4, 13, true, true, false, true};
    if (argc > 1) {
        const panel::State& s = !std::strcmp(argv[1], "red") ? red : !std::strcmp(argv[1], "gate") ? gate : !std::strcmp(argv[1], "sign") ? sign : !std::strcmp(argv[1], "long") ? thing : driving;
        const std::vector<Row> rows = !std::strcmp(argv[1], "performance") ? panel::rows(perf) : panel::rows(s);
        for (const Row& r : rows) std::printf("%d\t%s\t%s\t%08X\t%s\n", r.kind, r.label.c_str(), r.value.c_str(), r.colour, r.second.c_str());
        return 0;
    }
    CHECK(value(driving, "Cars near") == "9"); driving.wholeList = true; CHECK(value(driving, "Cars near") == "9, from full list"); CHECK(top(driving) == "DRIVING"); CHECK(value(driving, "Car ahead") == "-"); CHECK(value(driving, "Light") == "no junction");
    CHECK(top(red) == "FIRST AT RED"); CHECK(value(red, "Light") == "red, 12 s left"); CHECK(value(red, "Held at red") == "2 in lane, 1 beside");
    CHECK(value(red, "Passing you") == "prevented"); CHECK(value(red, "Gate") == "none"); CHECK(value(red, "Car ahead") == "none");
    CHECK(top(gate) == "CROSSING CLOSED"); CHECK(value(gate, "Gate") == "DOWN, 7 m"); CHECK(value(gate, "Train") == "86 m"); CHECK(value(gate, "Closed") == "by the gate"); CHECK(value(red, "Closed") == "no");
    CHECK(top(thing) == "IN LINE AT RED"); CHECK(value(thing, "Light") == "green, 12 s left (as red)");
    CHECK(value(thing, "Car ahead") == "7.2 m"); CHECK(value(thing, "") == "D4E2F709C3C8A8DD"); CHECK(value(thing, "Road mark") == "can't search");
    CHECK(top(sign) == "AT STOP SIGN"); CHECK(value(sign, "Here") == "yes, 23 s left"); { panel::State over = sign; over.findings.stopSignLeft = 0; CHECK(value(over, "Here") == "yes, time is up"); } CHECK(value(sign, "Junction") == "13 m"); { panel::State e = sign; e.stopSign.entranceOnly = true; CHECK(value(e, "Junction") == "entrance, 13 m"); } CHECK(value(sign, "Light") == "none here"); CHECK(value(red, "Here") == "no");
    { panel::State r = gate; r.crossing.roadClosed = true; bool told = false; for (const Row& row : panel::rows(r)) told = told || (row.label == "Road mark" && row.value == "14 m, road closed"); CHECK(told); CHECK(top(r) == "CROSSING CLOSED"); }
    { panel::State b = gate; b.crossing.atBridge = true; b.crossing.bridgeMark = 20; CHECK(top(b) == "BRIDGE CLOSED"); CHECK(value(b, "Bridge mark") == "20 m"); b.crossing.bridgeClosed = true; CHECK(value(b, "Bridge mark") == "20 m, road closed"); b.findings.red = true; CHECK(top(b) == "FIRST AT RED"); }
    gate.findings.red = true; CHECK(top(gate) == "FIRST AT RED");
    red.findings.red = false; CHECK(top(red) == "AT AMBER"); red.findings.heldUp = false; CHECK(top(red) == "CLEAR");
    red.hasLights = false; red.light = scene::Light::Unknown; CHECK(value(red, "Light") == "none here");
    {
        std::vector<Row> rows = panel::rows(perf);
        CHECK(find(rows, "Mod")->value == "0.081"); CHECK(find(rows, "Mod")->second == "0.420"); CHECK(find(rows, "Mod")->colour == panel::kGreen);
        CHECK(find(rows, "  Light")->second == "0.030"); CHECK(find(rows, "Debug view")->value == "0.152"); CHECK(find(rows, "Debug view")->colour == panel::kAmber);
        CHECK(find(rows, "Both, by ViceHook")->value == "0.231"); CHECK(find(rows, "Whole frame")->value == "16.7 ms, 60 fps");
        CHECK(find(rows, "Cars listed")->value == "14 game, 9 ViceHook"); CHECK(find(rows, "1.1.0's check")->value == "0.31 ms for 64 MB");
        rows = panel::rows(panel::Performance{});
        CHECK(find(rows, "Mod")->value == "-"); CHECK(find(rows, "Whole frame")->value == "measuring"); CHECK(find(rows, "Both, by ViceHook")->value == "-"); CHECK(find(rows, "1.1.0's check")->value == "not tried yet");
    }
    {   // 20 ms frames: averages over a second, the most for 10 s, nothing in the first second. Parts add up to the whole.
        cost::Profiler& p = cost::profiler();
        const auto near = [](double a, double b) { return a - b < 1e-6 && b - a < 1e-6; };
        const auto part = [&](cost::Part which) { return p.cost().parts[static_cast<int>(which)]; };
        p.setClock(clockNow, 0.001);
        int frame = 0;
        const auto run = [&](int until, bool on = true) {
            for (; frame <= until; ++frame) {
                g_clock = 5000 + frame * 20.0;
                p.beginFrame(on);
                g_clock += 0.1;  // the rest
                {
                    const cost::Timer cars(cost::Part::Cars);
                    g_clock += 0.2;
                    { const cost::Timer list(cost::Part::GameList); g_clock += frame == 60 ? 3 : 0.3; }
                    g_clock += 0.1;
                }
                { const cost::Timer debug(cost::Part::Debug); g_clock += 0.4; { const cost::Timer inside(cost::Part::Cars); g_clock += 0.5; } }
                p.endFrame();
            }
        };
        run(49); CHECK(!p.cost().known);
        run(50); CHECK(p.cost().known); CHECK(near(p.cost().mod.average, 0.7)); CHECK(near(p.cost().mod.most, 0.7)); CHECK(near(p.cost().frame, 20));
        CHECK(near(part(cost::Part::Cars).average, 0.3)); CHECK(near(part(cost::Part::GameList).average, 0.3)); CHECK(near(part(cost::Part::Other).average, 0.1));
        CHECK(near(part(cost::Part::Debug).average, 0.9)); CHECK(near(part(cost::Part::Light).most, 0)); CHECK(near(p.cost().timing, 0.008));
        run(100); CHECK(near(part(cost::Part::GameList).most, 3)); CHECK(near(p.cost().mod.most, 3.4)); CHECK(near(part(cost::Part::GameList).average, (49 * 0.3 + 3) / 50)); CHECK(near(p.cost().frame, 20));
        run(150); CHECK(near(part(cost::Part::GameList).average, 0.3)); CHECK(near(p.cost().mod.most, 3.4));
        run(700); CHECK(near(p.cost().mod.most, 0.7)); CHECK(near(part(cost::Part::GameList).most, 0.3));
        run(701, false); CHECK(!p.cost().known); run(720); CHECK(!p.cost().known); run(760); CHECK(p.cost().known); CHECK(near(p.cost().frame, 20));  // off and on again starts afresh
    }
    std::printf(g_failed ? "%d checks failed\n" : "panel: all checks passed\n", g_failed);
    return g_failed != 0;
}
