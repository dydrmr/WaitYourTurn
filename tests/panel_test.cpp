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
static std::string top(const panel::State& s) { return panel::rows(s).front().label; }

int main(int argc, char** argv) {
    panel::State driving; driving.crossing.canSearch = true; driving.cars = 9;
    driving.cost = {true, 0.081, 0.42, 0.312, 0.95, 16.68};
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
    thing.cost = {true, 12.345, 23.45, 10.25, 15.55, 33.3};
    panel::State sign = driving;
    sign.findings.stopped = sign.findings.atStopSign = sign.findings.heldUp = sign.noPassing = sign.junction = true; sign.quiet = 2; sign.findings.stopSignLeft = 23;
    sign.stopSign = {true, 4, 13, true, true, false, true};
    if (argc > 1) {
        const panel::State& s = !std::strcmp(argv[1], "red") ? red : !std::strcmp(argv[1], "gate") ? gate : !std::strcmp(argv[1], "sign") ? sign : !std::strcmp(argv[1], "long") ? thing : driving;
        for (const Row& r : panel::rows(s)) std::printf("%d\t%s\t%s\t%08X\n", r.kind, r.label.c_str(), r.value.c_str(), r.colour);
        return 0;
    }
    CHECK(value(driving, "Cars near") == "9"); driving.wholeList = true; CHECK(value(driving, "Cars near") == "9, from full list"); CHECK(top(driving) == "DRIVING"); CHECK(value(driving, "Car ahead") == "-"); CHECK(value(driving, "Light") == "no junction");
    CHECK(top(red) == "FIRST AT RED"); CHECK(value(red, "Light") == "red, 12 s left"); CHECK(value(red, "Held at red") == "2 in lane, 1 beside");
    CHECK(value(red, "Passing you") == "prevented"); CHECK(value(red, "Gate") == "none"); CHECK(value(red, "Car ahead") == "none");
    CHECK(top(gate) == "CROSSING CLOSED"); CHECK(value(gate, "Gate") == "DOWN, 7 m"); CHECK(value(gate, "Train") == "86 m"); CHECK(value(gate, "Closed") == "by the gate"); CHECK(value(red, "Closed") == "no");
    CHECK(top(thing) == "IN LINE AT RED"); CHECK(value(thing, "Light") == "green, 12 s left (as red)");
    CHECK(value(thing, "Car ahead") == "7.2 m"); CHECK(value(thing, "") == "D4E2F709C3C8A8DD"); CHECK(value(thing, "Road mark") == "can't search");
    CHECK(top(sign) == "AT STOP SIGN"); CHECK(value(sign, "Here") == "yes, 23 s left"); { panel::State over = sign; over.findings.stopSignLeft = 0; CHECK(value(over, "Here") == "yes, time is up"); } CHECK(value(sign, "Junction") == "13 m"); { panel::State e = sign; e.stopSign.entranceOnly = true; CHECK(value(e, "Junction") == "entrance, 13 m"); } CHECK(value(sign, "Light") == "none here"); CHECK(value(red, "Here") == "no");
    gate.findings.red = true; CHECK(top(gate) == "FIRST AT RED");
    red.findings.red = false; CHECK(top(red) == "AT AMBER"); red.findings.heldUp = false; CHECK(top(red) == "CLEAR");
    red.hasLights = false; red.light = scene::Light::Unknown; CHECK(value(red, "Light") == "none here");
    CHECK(value(driving, "Mod") == "0.08 ms, most 0.42"); CHECK(value(driving, "Mod's share") == "0.5% of the frame");
    CHECK(value(driving, "Debug view") == "0.31 ms, most 0.95"); CHECK(value(driving, "Whole frame") == "16.7 ms, 60 fps");
    CHECK(value({}, "Mod") == "measuring");
    {   // 20 ms frames: averages over a second, the most for 10 s, nothing in the first second.
        cost::Meter m;
        const auto near = [](double a, double b) { return a - b < 1e-6 && b - a < 1e-6; };
        int frame = 0;
        const auto run = [&](int until) { for (; frame <= until; ++frame) m.add(5000 + frame * 20.0, frame == 60 ? 3 : 0.1, 0.4); };
        run(49); CHECK(!m.cost().known);
        run(50); CHECK(m.cost().known); CHECK(near(m.cost().mod, 0.1)); CHECK(near(m.cost().debug, 0.4)); CHECK(near(m.cost().frame, 20));
        run(100); CHECK(near(m.cost().mod, (49 * 0.1 + 3) / 50)); CHECK(near(m.cost().modMost, 3)); CHECK(near(m.cost().frame, 20));
        run(150); CHECK(near(m.cost().mod, 0.1)); CHECK(near(m.cost().modMost, 3));
        run(700); CHECK(near(m.cost().modMost, 0.1)); CHECK(near(m.cost().debugMost, 0.4));
    }
    std::printf(g_failed ? "%d checks failed\n" : "panel: all checks passed\n", g_failed);
    return g_failed != 0;
}
