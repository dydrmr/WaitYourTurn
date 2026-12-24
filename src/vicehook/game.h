// Everything that touches GTA VI through ViceHook's natives. Script thread only.
#pragma once
#include <string>
#include <vector>

#include "../core/guides.h"
#include "../core/scene.h"
#include "../core/world.h"

namespace game {

// Empty when every native needed is in this game build, else the missing ones' names.
std::string missingNatives();

uint32_t timeMs();
world::Player readPlayer();
guides::Ground groundUnder(const world::Player& player);
// Where a place in the world is on the screen, 0 to 1. FALSE when it is out of view.
bool toScreen(const guides::Point& at, float* x, float* y);

// All cars near the player, parked and police ones too (Car::traffic says which are ordinary traffic). The list and each
// driver's checks are refreshed three times a second and positions ten times; in between the cars are moved along by their
// speed. Reading all of it every frame took most of the mod's time.
class Traffic {
public:
    // Up to `range` metres away. `askAtRed`: fill in Car::atRedLight for the cars that are near enough to matter.
    const std::vector<world::Car>& read(const world::Player& player, float range, bool askAtRed, uint32_t nowMs);
    void clear();

private:
    struct Known {
        world::Id id;
        bool traffic;
        bool atRedLight;
    };
    void refresh(const world::Pose& player, float range, bool askAtRed);
    void locate();

    std::vector<Known> known_;
    std::vector<world::Car> cars_;
    bool fresh_ = false;
    uint32_t refreshedAt_ = 0, locatedAt_ = 0, movedAt_ = 0;
};

// The light at the player's side of the junction ahead, read five times a second.
class Junction {
public:
    static std::string missingNatives();
    scene::Light read(const world::Player& player, uint32_t nowMs);
    void clear();
    int entrance() const { return entrance_; }
    int phases() const { return phases_; }  // how many the lights go through, 0 without lights
    // The seconds until the light changes, negative when the game doesn't say.
    float secondsLeft() const;
    // The entrance's place. FALSE without an entrance for the player's direction.
    bool position(guides::Point* out) const;

private:
    bool fresh_ = false;
    uint32_t readAt_ = 0;
    int entrance_ = -1, state_ = -1, phases_ = 0;
    uint32_t info_[16] = {};
    bool ours_ = false;  // the entrance leads the way the player faces
    bool lookUp(const world::Pose& player, float ahead);
};

// Turns horns off and silences the people in those cars, until a car is no longer on the list.
class Horns {
public:
    static bool available();
    // Every frame, with all the cars that have to be quiet.
    void apply(const std::vector<world::Id>& muted, uint32_t nowMs);
    size_t count() const { return muted_.size(); }
    bool isOff(const world::Id& id) const;

private:
    struct Muted {
        world::Id id;
        uint32_t at;
        std::vector<world::Id> people;  // the ones this has silenced
    };
    static void silence(Muted& muted);
    std::vector<Muted> muted_;
};

// Marks the player's car as one that other cars have to stop for. What the native does isn't written down anywhere, only
// its name says so. In the game cars wait with it on and go round when it's switched off.
class StopForMe {
public:
    static bool available();
    void set(bool on, uint32_t nowMs);  // every frame; the car is unmarked when it is off or the player changes cars
    bool marked() const { return marked_.a != 0 || marked_.b != 0; }

private:
    world::Id marked_;
    uint32_t at_ = 0;
};

}  // namespace game
