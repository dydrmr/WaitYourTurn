// Everything that touches GTA VI through ViceHook's natives. Script thread only.
#pragma once
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "../core/guides.h"
#include "../core/panel.h"
#include "../core/scene.h"
#include "../core/world.h"

namespace game {

// Empty when every native needed is in this game build, else the missing ones' names.
std::string missingNatives();

// How many vehicles the game's and ViceHook's list had when they were last asked for, whatever they were asked for.
struct Lists {
    int game = 0, hook = 0;
};
Lists listed();
// Only for the debug panel: the check of the game's memory that versions up to 1.1.0 made about six times a second, to see
// what it takes on this PC. Gives how many MB it went through, negative before the game's list was read.
double scanMemory();

uint32_t timeMs();
world::Player readPlayer();
guides::Ground groundUnder(const world::Player& player);
// Where a place in the world is on the screen, 0 to 1. FALSE when it is out of view.
bool toScreen(const guides::Point& at, float* x, float* y);

// All cars near the player, parked and police ones too (Car::traffic says which are ordinary traffic). They are listed and
// their drivers checked three times a second, and positions are read ten times; in between the cars are moved along by
// their speed. The work is spread over the frames: all of it in one frame could make the game stutter.
class Traffic {
public:
    // Up to `range` metres away. `askAtRed`: fill in Car::atRedLight for the cars that are near enough to matter.
    // After clear() it takes a few frames until all are there, the nearest first.
    const std::vector<world::Car>& read(const world::Player& player, float range, bool askAtRed, uint32_t nowMs);
    void clear();
    // Whether every vehicle in the game has to be gone through, because ViceHook can't search by radius.
    bool wholeList() const { return wholeList_; }

private:
    void list(const world::Pose& player, float range);
    int check(const world::Id& id, const world::Pose& player, float range, bool askAtRed, uint32_t nowMs);
    void forget(size_t index);

    std::vector<world::Car> cars_;
    std::vector<uint32_t> locatedAt_;  // when each of them was last read
    std::vector<world::Id> waiting_;   // the last list; those from next_ on are still to be checked
    size_t next_ = 0;
    bool fresh_ = false, hurry_ = false, wholeList_ = false;
    uint32_t listedAt_ = 0, movedAt_ = 0;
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
    // The place of the entrance when it is one for oncoming cars: the player is on that road on the way out. FALSE otherwise.
    bool oncoming(guides::Point* out) const;

private:
    bool fresh_ = false;
    uint32_t readAt_ = 0;
    int entrance_ = -1, state_ = -1, phases_ = 0;
    uint32_t info_[16] = {};
    bool ours_ = false;      // the entrance leads the way the player faces...
    bool oncoming_ = false;  // ...or the opposite way
    bool lookUp(const world::Pose& player, float ahead);
};

// The railroad crossing or drawbridge ahead. It is closed when any of these says so:
// - rays along the lane hit the gate (works in the game, but not every crossing lowers one);
// - the game counts the player's car as held at a light, near a crossing. In a log it did so from 2 s before the gate was
//   down until 1 s after, and not while the crossing was open;
// - a drawbridge has gates of its own, and a mark of its own on the road. While it is closed the game sets another mark
//   there, well before the gate comes down. That is looked for at a railroad crossing as well. A bridge's traffic lights can't be read: they belong to no junction;
// - a train is as near as it was in that log, and the crossing is marked on the road.
// The bells can't be asked for. The debug view also shows the nearest object with the gate's model, never found so far.
class Crossing {
public:
    // Whether it is closed. Only looked for while `standing`; what is ahead is also read without that.
    bool read(const world::Player& player, bool standing, uint32_t nowMs);
    // Only for the debug view and the log, after read(): the gate's model, and trains when there is no crossing.
    void readExtras(const world::Player& player, uint32_t nowMs);
    void clear();
    // What was found, for the log and for the debug panel.
    std::string describe() const;
    panel::Crossing seen() const;
    // Where the gate and the marked road node are. FALSE without one.
    bool gate(guides::Point* out) const;
    bool node(guides::Point* out) const;
    bool bridge(guides::Point* out) const;  // the road node marked as a drawbridge

private:
    struct Place {
        bool found = false;
        guides::Point at;
        float ahead = 0;
        int id = -1;          // the road node's
        bool closed = false;  // the game has closed the road there
    };
    Place findGate(const world::Pose& player) const;
    Place findNode(const world::Pose& player, int flag, int closedFlag);
    void castRays(const world::Player& player);
    void findTrain(const world::Pose& player, uint32_t nowMs);
    const char* closedBy() const;

    bool fresh_ = false, extras_ = false, trainRead_ = false;
    uint32_t foundAt_ = 0, rayAt_ = 0, trainAt_ = 0, gateAt_ = 0;
    bool oddRays_ = false;
    Place gate_, node_, bridge_;
    bool down_ = false, bridgeGate_ = false;  // a gate is down, and it is a drawbridge's
    uint32_t flags_ = 0;  // the crossing's road node's, only for the log
    bool atBridge_ = false;  // what was last seen closed here is a drawbridge
    float hitAt_ = -1;       // how far ahead the rays hit a thing, negative without one...
    uint64_t hitModel_ = 0;  // ...and its model
    struct Seen {
        world::Id id;
        bool train;
    };
    std::vector<Seen> vehicles_;  // those around at the last search for trains
    float train_ = -1;       // how far the nearest train is, negative without one
    bool heldByGame_ = false;
    int layout_ = 0;  // where the search for a node takes its flags: 0 not known yet, else a byte offset
};

// A stop sign at the player's side of the junction ahead. The signs themselves can't be searched for, but the game marks
// the road node in front of a junction where drivers have to stop. The mark doesn't say in which direction it counts, so
// either of these has to show that the player is on the way in, not out:
// - the game's own entrance at the mark (nearest to it, and no more than 6 m away) leads the way the player faces. If it
//   leads another way, the mark isn't for the player, whatever the rest says;
// - the game's entrance to the junction ahead of the player is near the mark and leads the way the player faces;
// - the junction's road node nearest to the mark is beyond it. Not enough alone: another junction's can be nearer.
// An entrance for oncoming cars right at the mark says that the player is on the way out, whatever the nodes say.
class StopSign {
public:
    // `junction` has to be read before, for the same player. `askEntrance`: whether the junction natives may be used.
    bool read(const world::Player& player, const Junction& junction, bool askEntrance, uint32_t nowMs);
    void clear();
    std::string describe() const;  // for the log
    panel::StopSign seen() const;
    bool node(guides::Point* out) const;  // the marked road node. FALSE without one

private:
    bool here() const { return marked_ && !wayOut_ && (atEntrance_ || beyond_); }

    bool fresh_ = false, marked_ = false;
    bool hasEntrance_ = false, atEntrance_ = false;  // an entrance for the player's direction, and near the mark
    bool wayOut_ = false;  // the entrance at the mark is for oncoming cars
    bool hasJunction_ = false, beyond_ = false;      // a junction's node near the mark, and beyond it
    uint32_t readAt_ = 0;
    guides::Point at_, entrance_, junction_;
    float ahead_ = 0, entranceAhead_ = 0, junctionAhead_ = 0;
    int layout_ = 0;  // as in Crossing
};

// For the debug view: every stop mark near the player, with the way traffic drives there where the game tells. The game
// only gives the mark nearest to a place, so places 8 m apart are asked, a few in each frame. Marks don't move, so what is
// known is kept while it is near.
class StopMarks {
public:
    struct Mark {
        guides::Point at;
        bool hasDirection = false;  // whether an entrance to a junction is right there; if so:
        float dirX = 0, dirY = 0;   // the way cars drive in, a unit vector
    };
    void read(const world::Player& player, bool askEntrance, uint32_t nowMs);
    std::vector<Mark> marks() const;
    // A line for the log about each mark, once. Empty without news.
    std::string news();

private:
    struct Known {
        int id;
        Mark mark;
        float entranceAt;  // how far off the nearest entrance is, negative without one
        bool asked, told;
        uint32_t askedAt;
    };
    std::vector<Known> known_;
    std::map<std::pair<int, int>, uint32_t> searched_;  // the places asked, and when
    int layout_ = 0;  // as in Crossing
};

// Turns horns off and silences the people in those cars, until a car is no longer on the list.
class Horns {
public:
    static bool available();
    // Every frame, with all the cars that have to be quiet. A few are done in each, but all that no longer have to be
    // are given their horn back at once.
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
