// The texts of the debug panel: what the mod makes of the player's situation, as rows of a label and a value.
// Game-independent, like world.h; src/overlay draws them.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "cost.h"
#include "scene.h"

namespace panel {

// Distances are in metres and negative when there is nothing.
struct Crossing {
    bool canSearch = false;  // whether the road marks can be searched at all
    float gate = -1, roadMark = -1, inTheWay = -1, train = -1;
    uint64_t model = 0;      // of the thing in the way
    bool gateDown = false;   // the thing in the way is the gate
    const char* closedBy = nullptr;  // what tells that the crossing is closed, null when nothing does
    bool heldByGame = false; // the game counts the player's car as held at a light
};

struct StopSign {
    bool canSearch = false;
    float roadMark = 0, junction = 0;  // metres ahead; the mark can also be a bit behind the player
    bool marked = false, hasJunction = false;
    bool entranceOnly = false;  // only the entrance to the junction was found, and that is where `junction` is
    bool here = false;  // both are where they have to be
};

struct State {
    scene::Findings findings;
    scene::Light light = scene::Light::Unknown;
    bool asRed = false;        // the light is treated as red all the same
    bool junction = false;     // there is an entrance to a junction ahead...
    bool hasLights = false;    // ...and it has traffic lights
    float secondsLeft = -1;    // until the light changes, negative when unknown
    size_t cars = 0, quiet = 0;
    bool wholeList = false;    // the cars come from the list of every vehicle, not from a search by radius
    bool noPassing = false;    // others must stop for the player
    bool ignoringGreen = false;
    Crossing crossing;
    StopSign stopSign;
    cost::Cost cost;
};

constexpr uint32_t kGreen = 0x30E060FF, kAmber = 0xFFC020FF, kRed = 0xFF5A5AFF, kBlue = 0x6CBCFFFF, kPurple = 0xD9A6FFFF,
                   kOrange = 0xFFA04CFF, kWhite = 0xFFFFFFFF, kGrey = 0xA8B0BAFF;

struct Row {
    enum Kind { Verdict, Pair, Heading, Note } kind;
    std::string label, value;  // only a Pair has a value
    uint32_t colour;           // of the value, or of the label when there is none
};

// The verdict in a word or two, such as FIRST AT RED.
const char* verdict(const scene::Findings& findings);
std::vector<Row> rows(const State& state);

}  // namespace panel
