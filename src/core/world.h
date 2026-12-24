// What the rest of the mod knows about the player and the cars around them.
// Game-independent: no natives, no Windows. Distances in metres, speeds in m/s, times in ms.
#pragma once
#include <cstdint>

namespace world {

// A car or a person in the game.
struct Id {
    uint64_t a = 0, b = 0;
    bool operator==(const Id& o) const { return a == o.a && b == o.b; }
};

// Where a car is and which way it faces (a unit vector on the ground plane).
struct Pose {
    float x = 0, y = 0, z = 0;
    float forwardX = 0, forwardY = 1;
    float speed = 0;
};

struct Player {
    bool driving = false;  // at the wheel, and nothing (a wanted level, say) that should let traffic go
    Pose pose;
};

struct Car {
    Id id;
    Pose pose;
    bool traffic = false;     // ordinary traffic: an NPC at the wheel, not police, not a mission's, not after the player
    bool atRedLight = false;  // the game says its driver is held at a red light
};

}  // namespace world
