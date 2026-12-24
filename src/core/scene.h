// Whether the player has stopped for a red light or a car in front, and what the other drivers do about it: they wait
// behind the player and keep quiet. Once the way is clear they first honk again, and a little later may go round.
// Game-independent, like world.h.
#pragma once
#include <vector>

#include "world.h"

namespace scene {

// What the game says about the light at the player's side of the junction.
enum class Light { Unknown, Green, Amber, Red };
const char* nameOf(Light light);
// For testing: green and amber as red. Without a light, or when it can't be read, nothing changes.
Light ignoringGreen(Light light);

// How near a driver held at a red light has to be to say something about the player's light.
constexpr float kWitnessRange = 25.0f;

struct Settings {
    float stopSpeed = 1.0f;         // the player counts as stopped below this...
    float goSpeed = 2.0f;           // ...until they go faster than this
    float laneHalfWidth = 1.8f;     // how far to the side a car's centre may be and still be in the player's lane
    float aheadRange = 14.0f;       // a car in front counts up to here, centre to centre
    float honkRange = 50.0f;        // drivers are quiet this far back
    float honkGraceSeconds = 2.0f;  // they stay quiet this long after the way is clear...
    float passGraceSeconds = 5.0f;  // ...and wait behind the player this long
};

// One update's findings.
struct Findings {
    bool stopped = false;
    bool carAhead = false;
    float carAheadDistance = 0;
    int ownLaneAtRed = 0;    // drivers the game holds at a red light, in the player's lane...
    int nextLanesAtRed = 0;  // ...and in the lanes beside it
    bool red = false;        // the verdict from the light and those drivers together
    bool heldUp = false;     // the player has stopped for a light or a car in front
    bool noHonking = false;  // held up, or only just not any more
    bool noPassing = false;  // the same, with its own time
};

class Scene {
public:
    explicit Scene(Settings settings = {}) : settings_(settings) {}

    // Once a frame. `cars` are all cars near the player, with and without a driver.
    const Findings& update(const world::Player& player, const std::vector<world::Car>& cars, Light light,
                           uint32_t nowMs);
    const Findings& findings() const { return now_; }
    // The cars whose drivers have to be quiet now.
    const std::vector<world::Id>& quiet() const { return quiet_; }

private:
    void look(const world::Pose& player, const std::vector<world::Car>& cars, Light light);

    Settings settings_;
    Findings now_;
    uint32_t heldUpAt_ = 0;  // when the player was last held up, while either of the two still lasts
    std::vector<world::Id> quiet_;
};

}  // namespace scene
