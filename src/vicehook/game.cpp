#include "game.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <utility>

#include "../core/cost.h"
#include "natives.h"

namespace game {
namespace {

constexpr uint32_t kRefreshMs = 333;
constexpr uint32_t kSpreadMs = 250;   // a list's cars are looked at over this long
constexpr uint32_t kLocateMs = 100;
constexpr uint32_t kWholeListMs = 1000;
constexpr int kMostCalls = 80;        // to the game in one frame for looking at cars, about eight near ones
constexpr float kNearSlack = 5.0f;    // the search by radius counts the height too, the checks after it don't
constexpr size_t kHornsAFrame = 3;
constexpr uint64_t kMaxNearby = 512;
constexpr uint32_t kLightMs = 200;
constexpr float kLookAhead = 8.0f;  // from the middle of the player's car towards the stop line
constexpr uint32_t kRepeatMs = 1000;  // what is switched off or on is told to the game again after this

// These have no names in the SDK's natives.h. What they do is from github.com/ragetools/vi-natives (natives/PATH and
// natives/VEHICLE), which read it out of the game's code. The three junction ones work in the game.
constexpr uint64_t kJunctionIdAt = 0x59B3347D71B7FBF2ull;     // (coords, int* id) -> bool
constexpr uint64_t kJunctionEntranceAt = 0x9504A68AF6E55DABull;  // (id, coords) -> the entrance within 30 m, or -1
constexpr uint64_t kJunctionEntranceInfo = 0xC20997AF2658F6ADull;  // (id, entrance, 0x40-byte struct*) -> bool
constexpr uint64_t kJunctionLightPhases = 0x1BB5DAAD21AA23D1ull;  // (coords) -> int
constexpr uint64_t kStopHorn = 0xF11E7CCD193A47CCull;         // (vehicle)
constexpr uint64_t kStopSpeaking = 0xAADF1C2C629B28BFull, kSpeechDisabled = 0x95D3C0006CD3D2F6ull;
constexpr uint64_t kStopSpeech = 0x90F124F047413F35ull;
constexpr int kSeats = 4;  // the driver's is -1
constexpr uint64_t kSetHornEnabled = 0xF7A6B2F189297C3Eull;
constexpr uint64_t kStoppedAtLights = 0xA6F8F9EADD35F464ull;
constexpr uint64_t kForceOthersToStop = 0x45EDAF98C943DDEDull;  // SET_VEHICLE_WILL_FORCE_OTHER_VEHICLES_TO_STOP(vehicle, on)
constexpr uint64_t kScreenFromWorld = 0x3374F13934AF2850ull;  // (coords, float* x, float* y) -> bool
// In that struct: the entrance's place first, then this. Checked in the game: the light's colour and seconds, the place
// and the heading fit what a drive through eight junctions logged (2026-12-24).
constexpr int kInfoHeading = 0x10 / 4;  // degrees, the way cars drive in
constexpr int kInfoLight = 0x30 / 4;    // 0 green, 1 amber, 2 red, 3 none
constexpr int kInfoSeconds = 0x34 / 4;  // until it changes
constexpr float kSameDirection = 0.6f;

// The crossing. The gate models' names are in Kerosene's list of objects, and a model's key is the low half of the
// MurmurHash3 x64_128 of its name. The node search is from the notes of rage.tools and VISE.
constexpr uint64_t kGateModels[] = {0xF4E2F709C3C8A837ull, 0x542481A9CAEF9406ull, 0xBDD70A07B5CBEAAFull};  // prop_am_barrier_train_01a, b, c
// A drawbridge's gates are of other models. In the game the first one was hit 9 m ahead. The first four are in Kerosene's
// list; 01a_l and 01c_l aren't, but the others come in pairs.
constexpr uint64_t kBridgeGateModels[] = {0x7D893C06583C94EAull, 0x913C7345011FF3BFull, 0xE841789F4AE6D65Cull, 0x4A791538CEDCC2E5ull,
                                          0xB2A8CF3979A35C15ull, 0x57190221094D24CFull};  // prop_am_barrier_bridge_01a_r, b_l, b_r, c_r, a_l, c_l
constexpr uint64_t kClosestObject = 0xB6C9BC961EBC05DDull;   // (coords, radius, model key, bool, bool, bool) -> object
constexpr uint64_t kFindNode = 0x079672557DDCDDD8ull;        // (struct*) -> node id
constexpr uint64_t kNodeValid = 0x0B0F4C34A7D65FD5ull;       // (id) -> bool
constexpr uint64_t kNodePosition = 0xDB211E0471728D00ull;    // (id, 16-byte aligned coords*)
constexpr uint64_t kNodeHasFlag = 0x6A8C223DC7097FB8ull;     // (id, bit below 25) -> bool
constexpr uint64_t kModelOf = 0x6DEF2C9A2589560Cull;         // (entity) -> model key
constexpr uint64_t kIsTrain = 0x3E120E8B03F73707ull;         // (model key) -> bool
constexpr uint64_t kRay = 0x5CE1AA79C886F927ull;             // (from, to, flags, ignored entity, options) -> handle
constexpr uint64_t kRayResult = 0xAEF704E212175383ull;       // (handle, hit*, end*, normal*, entity*, bool) -> 2 when done
constexpr int kNodeWater = 3, kNodeJunction = 4, kNodeStop = 29, kNodeRailwayCrossing = 34, kNodeDrawbridge = 37;  // bits of the game's ePathNodeFlags
// Set on the road nodes of a drawbridge or a railroad crossing while it is closed to cars. Neither has a name in the notes.
// Drawbridge: in the log of one opening (2026-12-28) it came 15 s before the gate was down, and went as the gate went up;
// bit 12 did the same. Railroad crossing: in the log of one train (2026-12-28) it came 3.6 s before the gate was seen down,
// and went 2 s after the gate was last seen. While open none has it, in the public road data (12 crossings).
constexpr int kNodeBridgeClosed = 21, kNodeCrossingClosed = 18;
// Nearer than this to its foot, a ray has hit the gate's post, which also stands there while the gate is up.
constexpr float kGatePost = 1.2f;
constexpr uint32_t kCrossingMs = 500, kRayMs = 200, kTrainMs = 500;
constexpr float kTrainClose = 60.0f, kTrainAround = 150.0f, kTrainHeight = 10.0f;
constexpr float kCrossingAhead = 25.0f, kCrossingSide = 12.0f, kCrossingHeight = 4.0f;
// The stop sign. In the road data that is public (github.com/moooohung/pqpnavi, 246 marked nodes) the mark is 2 to 23 m
// before the middle of the junction, mostly 5 to 14 m. The node is in the middle of the road, not of the lane:
// in the outer one of two lanes, a player was 6.7 m to the side of it.
constexpr uint32_t kStopSignMs = 500;
constexpr float kSignAhead = 14.0f, kSignBehind = 8.0f, kSignSide = 8.5f;  // from the middle of the player's car
constexpr float kMarkRange = 50.0f, kMarkGrid = 8.0f, kMarkReach = 8.0f;  // finds all 246 marks of that data
constexpr int kMarksAFrame = 4;
constexpr uint32_t kMarkAgainMs = 20000, kDirectionAgainMs = 2000;  // the road or a junction may not have been loaded
constexpr float kJunctionsAround = 12.0f;
constexpr float kSignToEntrance = 15.0f, kSignAtEntrance = 6.0f, kSignToJunction = 24.0f, kJunctionSide = 10.0f, kPastSign = 1.0f;
// From the middle of the player's car. At a drawbridge the line to stop at is further from the gate than at a crossing.
constexpr float kRayLength = 25.0f, kTrainGateReach = 16.0f;
constexpr int kRays = 8;
constexpr float kLowestRay = 0.0f, kRayStep = 0.15f;  // above the middle of the car, so about 0.45 to 1.5 m above the road

float floatAt(const uint32_t* words, int index) {
    float value;
    std::memcpy(&value, words + index, sizeof(value));
    return value;
}

Entity entityOf(const world::Id& id) {
    Entity e;
    e.a = id.a;
    e.b = id.b;
    return e;
}
world::Id idOf(const Entity& e) { return {e.a, e.b}; }

world::Pose poseOf(Entity e, const Vector3& at) {
    const Vector3 forward = ENTITY::GET_ENTITY_FORWARD_VECTOR(e);
    world::Pose pose;
    pose.x = at.x;
    pose.y = at.y;
    pose.z = at.z;
    const float length = std::sqrt(forward.x * forward.x + forward.y * forward.y);
    if (length > 0.01f) {
        pose.forwardX = forward.x / length;
        pose.forwardY = forward.y / length;
    }
    pose.speed = ENTITY::GET_ENTITY_SPEED(e);
    return pose;
}
world::Pose poseOf(Entity e) { return poseOf(e, ENTITY::GET_ENTITY_COORDS(e, FALSE)); }

// Copies from the game's memory, FALSE instead of a crash when it can't be read. Not checked with VirtualQuery: that goes
// through the whole region the address is in, which in the game's heap can take milliseconds (10 ms for 1 GB in use,
// by ViceHook's measurements).
bool copyFrom(uint64_t address, void* out, size_t size) {
    SIZE_T done = 0;
    return ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(address), out, size, &done) && done == size;
}

// For the debug panel: how long the lists were, and where the game's is.
Lists g_lists;
uint64_t g_gameListAt;

// The game's own list of the vehicles around a ped. The native doesn't fill the buffer it is given: it puts a pointer
// to the game's array there. The array has its count in cell 2 and 16-byte references from cell 5 on (the layout the
// Kerosene mods read in game). Nothing is added when it doesn't look like that.
void nearbyVehicles(Ped ped, std::vector<Entity>& out) {
    const cost::Timer timer(cost::Part::GameList);
    alignas(16) uint64_t buffer[8] = {};
    PED::GET_PED_NEARBY_VEHICLES(ped, reinterpret_cast<Any>(buffer));
    const uint64_t array = buffer[0];
    if (array < 0x10000 || (array & 7)) return;
    uint64_t head[5];
    g_lists.game = 0;
    if (!copyFrom(array, head, sizeof(head))) return;
    g_gameListAt = array;
    const uint64_t count = head[2];
    static uint64_t cells[kMaxNearby * 2];
    if (count == 0 || count > kMaxNearby || !copyFrom(array + sizeof(head), cells, static_cast<size_t>(count) * 16)) return;
    g_lists.game = static_cast<int>(count);
    for (uint64_t i = 0; i < count; ++i) {
        Entity e;
        e.a = cells[i * 2];
        e.b = cells[i * 2 + 1];
        if (e.valid()) out.push_back(e);
    }
}

// ViceHook's list of the vehicles in the game: it goes further back, but lacks some traffic. Looked up, so that the plugin
// also loads in an older ViceHook. From 0.14.0's main.h, as is the 1. Only used with a ViceHook before 0.32.0, where one
// call can take milliseconds, so it is asked at most once a second and the last list is used in between.
void worldVehicles(std::vector<Entity>& out) {
    const cost::Timer timer(cost::Part::HookList);
    using WorldGetAll = int (*)(int kind, Entity* out, int cap);
    static const auto list = reinterpret_cast<WorldGetAll>(
        reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"ViceHook.dll"), "worldGetAll")));
    if (!list) return;
    constexpr int kMost = 512;
    static Entity all[kMost];
    static int count = 0;
    static ULONGLONG askedAt = 0;
    const ULONGLONG now = GetTickCount64();
    if (askedAt == 0 || now - askedAt >= kWholeListMs) {
        count = std::min(list(1, all, kMost), kMost);
        askedAt = now;
    }
    g_lists.hook = std::max(count, 0);
    for (int i = 0; i < count; ++i)
        if (all[i].valid()) out.push_back(all[i]);
}

// The same list, but only what is within `radius`, nearest first. FALSE when it can't be had: it came with ViceHook 0.32.0.
bool worldVehiclesNear(const world::Pose& middle, float radius, std::vector<Entity>& out) {
    const cost::Timer timer(cost::Part::HookList);
    using WorldGetNear = int (*)(int kind, const Vector3* pos, float radius, Entity* out, int cap);
    static const auto list = reinterpret_cast<WorldGetNear>(
        reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"ViceHook.dll"), "worldGetNear")));
    if (!list) return false;
    Vector3 at;
    at.x = middle.x;
    at.y = middle.y;
    at.z = middle.z;
    constexpr int kMost = 512;
    static Entity near_[kMost];  // near is a Windows macro
    const int count = std::min(list(1, &at, radius, near_, kMost), kMost);
    if (count < 0) return false;
    g_lists.hook = count;
    for (int i = 0; i < count; ++i)
        if (near_[i].valid()) out.push_back(near_[i]);
    return true;
}

// Both lists of vehicles, at least as far as `radius`. FALSE when it had to be the whole of ViceHook's. Some are in it twice.
bool vehiclesNear(Ped me, const world::Pose& middle, float radius, std::vector<Entity>& out) {
    const bool byRadius = worldVehiclesNear(middle, radius + kNearSlack, out);
    nearbyVehicles(me, out);
    if (!byRadius) worldVehicles(out);
    return byRadius;
}

// An ordinary driver. Police with the siren on, mission cars and anyone fleeing or after the player go where they like.
bool isTraffic(Vehicle vehicle, Ped me) {
    const Ped driver = VEHICLE::GET_DRIVER_OF_VEHICLE(vehicle);
    return driver.valid() && driver != me && !PED::IS_PED_DEAD_OR_DYING(driver, TRUE) &&
           !ENTITY::IS_ENTITY_A_MISSION_ENTITY(vehicle) && !VEHICLE::IS_VEHICLE_SIREN_ON(vehicle) &&
           !PED::IS_PED_FLEEING(driver) && !PED::IS_PED_IN_COMBAT(driver, me);
}

}  // namespace

std::string missingNatives() {
    static const struct {
        uint64_t id;
        const char* name;
    } needed[] = {
        {0x6471F11FF69D8A77ull, "PLAYER_PED_ID"},
        {0xE5D157829F6B52FEull, "GET_VEHICLE_PED_IS_USING"},
        {0x9C8175D8D69C4A3Eull, "GET_DRIVER_OF_VEHICLE"},
        {0xA44F6468DBED263Full, "GET_ENTITY_FORWARD_VECTOR"},
        {0x5ACC207E04945AEFull, "GET_ENTITY_SPEED"},
        {0x582C0998B0981713ull, "GET_GAME_TIMER"},
    };
    std::string missing;
    for (const auto& n : needed)
        if (!nativeExists(n.id)) missing += std::string(missing.empty() ? "" : ", ") + n.name;
    return missing;
}

Lists listed() { return g_lists; }

double scanMemory() {
    MEMORY_BASIC_INFORMATION info{};
    if (g_gameListAt == 0 || !VirtualQuery(reinterpret_cast<const void*>(g_gameListAt), &info, sizeof(info))) return -1;
    return static_cast<double>(info.RegionSize) / (1024 * 1024);
}

uint32_t timeMs() { return static_cast<uint32_t>(MISC::GET_GAME_TIMER()); }

world::Player readPlayer() {
    const cost::Timer timer(cost::Part::Player);
    world::Player player;
    const Ped me = PLAYER::PLAYER_PED_ID();
    if (!me.valid()) return player;
    const Vehicle vehicle = PED::GET_VEHICLE_PED_IS_USING(me, FALSE);
    if (!vehicle.valid() || VEHICLE::GET_DRIVER_OF_VEHICLE(vehicle) != me) return player;
    player.pose = poseOf(vehicle);
    player.driving = PLAYER::GET_PLAYER_WANTED_LEVEL(me) <= 0;
    return player;
}

guides::Ground groundUnder(const world::Player& player) {
    guides::Ground ground;
    ground.pose = player.pose;
    const Vehicle vehicle = PED::GET_VEHICLE_PED_IS_USING(PLAYER::PLAYER_PED_ID(), FALSE);
    if (!vehicle.valid()) return ground;
    const Vector3 forward = ENTITY::GET_ENTITY_FORWARD_VECTOR(vehicle);
    const float length = std::sqrt(forward.x * forward.x + forward.y * forward.y);
    if (length > 0.5f) ground.rise = forward.z / length;
    return ground;
}

bool toScreen(const guides::Point& at, float* x, float* y) {
    if (!nativeExists(kScreenFromWorld)) return false;
    Vector3 place;
    place.x = at.x;
    place.y = at.y;
    place.z = at.z;
    alignas(16) float sx[4] = {}, sy[4] = {};
    if (!vh::invoke<bool>(kScreenFromWorld, place, reinterpret_cast<Any>(sx), reinterpret_cast<Any>(sy))) return false;
    *x = sx[0];
    *y = sy[0];
    return std::isfinite(*x) && std::isfinite(*y);
}

void Traffic::clear() {
    cars_.clear();
    locatedAt_.clear();
    waiting_.clear();
    next_ = 0;
    fresh_ = false;
}

void Traffic::forget(size_t index) {
    cars_.erase(cars_.begin() + index);
    locatedAt_.erase(locatedAt_.begin() + index);
}

// Which cars to look at next. Those known already come along: once seen, a car stays in while it is in range.
void Traffic::list(const world::Pose& player, float range) {
    const Ped me = PLAYER::PLAYER_PED_ID();
    const world::Id mine = idOf(PED::GET_VEHICLE_PED_IS_USING(me, FALSE));
    std::vector<Entity> found;
    wholeList_ = !vehiclesNear(me, player, range, found);
    for (const world::Car& car : cars_) found.push_back(entityOf(car.id));

    waiting_.clear();
    next_ = 0;
    for (const Entity& e : found) {
        const world::Id id = idOf(e);
        if (!(id == mine) && std::find(waiting_.begin(), waiting_.end(), id) == waiting_.end()) waiting_.push_back(id);
    }
}

// All there is to know about one car. Gives about how many calls to the game it took.
int Traffic::check(const world::Id& id, const world::Pose& player, float range, bool askAtRed, uint32_t nowMs) {
    const Entity e = entityOf(id);
    const size_t index = std::find_if(cars_.begin(), cars_.end(), [&](const world::Car& c) { return c.id == id; }) - cars_.begin();
    const bool exists = ENTITY::DOES_ENTITY_EXIST(e);
    const Vector3 at = exists ? ENTITY::GET_ENTITY_COORDS(e, FALSE) : Vector3{};
    const float distance = std::hypot(at.x - player.x, at.y - player.y);
    if (!exists || distance > range) {
        if (index < cars_.size()) forget(index);
        return 2;
    }
    world::Car car{id, poseOf(e, at), isTraffic(e, PLAYER::PLAYER_PED_ID()), false};
    car.atRedLight = askAtRed && car.traffic && distance <= scene::kWitnessRange && nativeExists(kStoppedAtLights) &&
                     VEHICLE::IS_VEHICLE_STOPPED_AT_TRAFFIC_LIGHTS(e);
    if (index == cars_.size()) {
        cars_.push_back(car);
        locatedAt_.push_back(nowMs);
    } else {
        cars_[index] = car;
        locatedAt_[index] = nowMs;
    }
    return 11;
}

const std::vector<world::Car>& Traffic::read(const world::Player& player, float range, bool askAtRed, uint32_t nowMs) {
    const cost::Timer timer(cost::Part::Cars);
    const float seconds = static_cast<float>(nowMs - movedAt_) / 1000;
    movedAt_ = nowMs;
    for (world::Car& car : cars_) {
        car.pose.x += car.pose.forwardX * car.pose.speed * seconds;
        car.pose.y += car.pose.forwardY * car.pose.speed * seconds;
    }

    if (!fresh_ || (next_ == waiting_.size() && nowMs - listedAt_ >= kRefreshMs)) {
        hurry_ = !fresh_;
        list(player.pose, range);
        fresh_ = true;
        listedAt_ = nowMs;
    }
    // Evenly over the time until the next list, but the first one as fast as the most calls in a frame allow.
    const size_t due = hurry_ ? waiting_.size()
                              : std::min(waiting_.size(), waiting_.size() * (nowMs - listedAt_) / kSpreadMs + 1);
    for (int calls = 0; next_ < due && calls < kMostCalls; ++next_)
        calls += check(waiting_[next_], player.pose, range, askAtRed, nowMs);

    // Each car has its own time to be read again, so they don't all come up in the same frame.
    for (size_t i = cars_.size(); i-- > 0;) {
        if (nowMs - locatedAt_[i] < kLocateMs) continue;
        const Entity e = entityOf(cars_[i].id);
        if (!ENTITY::DOES_ENTITY_EXIST(e)) {
            forget(i);
            continue;
        }
        cars_[i].pose = poseOf(e);
        locatedAt_[i] = nowMs;
    }
    return cars_;
}

std::string Junction::missingNatives() {
    std::string missing;
    for (const uint64_t id : {kJunctionIdAt, kJunctionEntranceAt, kJunctionEntranceInfo}) {
        if (nativeExists(id)) continue;
        char text[24];
        std::snprintf(text, sizeof(text), " %016llX", static_cast<unsigned long long>(id));
        missing += text;
    }
    return missing;
}

void Junction::clear() {
    fresh_ = false;
    ours_ = oncoming_ = false;
    entrance_ = state_ = -1;
    phases_ = 0;
    std::memset(info_, 0, sizeof(info_));
}

// The entrance nearest a point that far ahead of the player. TRUE when it leads the way the player faces.
bool Junction::lookUp(const world::Pose& player, float ahead) {
    clear();
    Vector3 at;
    at.x = player.x + player.forwardX * ahead;
    at.y = player.y + player.forwardY * ahead;
    at.z = player.z;
    alignas(16) int id[8] = {};
    if (!vh::invoke<bool>(kJunctionIdAt, at, reinterpret_cast<Any>(id))) return false;
    entrance_ = vh::invoke<int>(kJunctionEntranceAt, id[0], at);
    if (nativeExists(kJunctionLightPhases)) phases_ = vh::invoke<int>(kJunctionLightPhases, at);
    alignas(16) uint32_t info[64] = {};  // more room than the 0x40 bytes it needs
    if (entrance_ < 0 || !vh::invoke<bool>(kJunctionEntranceInfo, id[0], entrance_, reinterpret_cast<Any>(info)))
        return false;
    std::memcpy(info_, info, sizeof(info_));
    state_ = static_cast<int>(info[kInfoLight]);
    const float heading = floatAt(info_, kInfoHeading) * 3.14159265f / 180;
    const float sameWay = -std::sin(heading) * player.forwardX + std::cos(heading) * player.forwardY;
    ours_ = sameWay > kSameDirection;
    oncoming_ = sameWay < -kSameDirection;
    return ours_;
}

scene::Light Junction::read(const world::Player& player, uint32_t nowMs) {
    const cost::Timer timer(cost::Part::Light);
    if (!fresh_ || nowMs - readAt_ >= kLightMs) {
        // On the far side of a narrow junction the nearest entrance can be the oncoming one: look again, nearer.
        if (!lookUp(player.pose, kLookAhead)) lookUp(player.pose, 0);
        fresh_ = true;
        readAt_ = nowMs;
    }
    if (!ours_) return scene::Light::Unknown;
    switch (state_) {
        case 0: return scene::Light::Green;
        case 1: return scene::Light::Amber;
        case 2: return scene::Light::Red;
        default: return scene::Light::Unknown;  // 3: a junction without lights, mostly
    }
}

bool Junction::position(guides::Point* out) const {
    if (!ours_) return false;
    *out = {floatAt(info_, 0), floatAt(info_, 1), floatAt(info_, 2)};
    return true;
}

bool Junction::oncoming(guides::Point* out) const {
    if (oncoming_) *out = {floatAt(info_, 0), floatAt(info_, 1), floatAt(info_, 2)};
    return oncoming_;
}

float Junction::secondsLeft() const {
    const float left = floatAt(info_, kInfoSeconds);
    return ours_ && state_ >= 0 && state_ <= 2 && left >= 0 && left < 300 ? left : -1.0f;
}

void Crossing::clear() {
    const int layout = layout_;
    std::vector<Seen> vehicles = std::move(vehicles_);  // so that not all are asked again at each stop
    *this = {};
    layout_ = layout;
    vehicles_ = std::move(vehicles);
}

namespace {

Vector3 vectorOf(float x, float y, float z) {
    Vector3 v;
    v.x = x;
    v.y = y;
    v.z = z;
    return v;
}

// The nearest road node within the radius that has the flag (any node when it is negative), or -1. Two readings of the
// struct exist: the wanted flags from byte 0x14 on, or from 0x18 on.
int nodeWith(const Vector3& at, float radius, int flag, int layout) {
    alignas(16) unsigned char wishes[128] = {};
    const float head[5] = {at.x, at.y, at.z, 0, radius};
    std::memcpy(wishes, head, sizeof(head));
    if (flag >= 0) {
        const uint64_t bits = 1ull << flag;
        std::memcpy(wishes + layout, &bits, sizeof(bits));
    }
    const int id = vh::invoke<int>(kFindNode, reinterpret_cast<Any>(wishes));
    return id != -1 && (id & 0xFFFF) != 0xFFFF && vh::invoke<bool>(kNodeValid, id) ? id : -1;
}

guides::Point nodeAt(int id) {
    alignas(16) float at[4] = {};
    vh::invoke<void>(kNodePosition, id, reinterpret_cast<Any>(at));
    return {at[0], at[1], at[2]};
}

float flatDistance(const guides::Point& a, const guides::Point& b) { return std::hypot(a.x - b.x, a.y - b.y); }

// The entrance to a junction nearest to a place, and the way cars drive in there as a unit vector. FALSE without one.
// The game gives the entrances of one junction only, the one whose middle is nearest. Halfway between two junctions the
// nearest entrance can be the other one's, so those around are asked too.
bool entranceNear(const guides::Point& at, guides::Point* entrance, float* dirX, float* dirY) {
    for (const uint64_t native : {kJunctionIdAt, kJunctionEntranceAt, kJunctionEntranceInfo})
        if (!nativeExists(native)) return false;
    constexpr float kAround[][2] = {{0, 0}, {1, 0}, {0, 1}, {-1, 0}, {0, -1}};
    const Vector3 place = vectorOf(at.x, at.y, at.z);
    int asked[5];
    int count = 0;
    bool found = false;
    for (const auto& side : kAround) {
        alignas(16) int id[8] = {};
        const Vector3 from = vectorOf(at.x + side[0] * kJunctionsAround, at.y + side[1] * kJunctionsAround, at.z);
        if (!vh::invoke<bool>(kJunctionIdAt, from, reinterpret_cast<Any>(id))) continue;
        if (std::find(asked, asked + count, id[0]) != asked + count) continue;
        asked[count++] = id[0];
        const int index = vh::invoke<int>(kJunctionEntranceAt, id[0], place);
        alignas(16) uint32_t info[64] = {};  // more room than the 0x40 bytes it needs
        if (index < 0 || !vh::invoke<bool>(kJunctionEntranceInfo, id[0], index, reinterpret_cast<Any>(info))) continue;
        const guides::Point here = {floatAt(info, 0), floatAt(info, 1), floatAt(info, 2)};
        if (found && flatDistance(here, at) >= flatDistance(*entrance, at)) continue;
        found = true;
        *entrance = here;
        const float heading = floatAt(info, kInfoHeading) * 3.14159265f / 180;
        *dirX = -std::sin(heading);
        *dirY = std::cos(heading);
    }
    return found;
}

// Finds out where the search takes its flags, once. FALSE while that isn't known.
bool knowLayout(const world::Pose& player, int& layout) {
    if (!nativeExists(kFindNode) || !nativeExists(kNodeValid) || !nativeExists(kNodePosition)) return false;
    if (layout != 0) return true;
    // The search obeys the flags when it finds a node here, but no water node. 0x14 has to be first: tried at 0x18
    // while 0x14 is right, the flag would mean another one, and the test would pass.
    constexpr float kNear = 15;
    const Vector3 here = vectorOf(player.x, player.y, player.z);
    if (nodeWith(here, kNear, -1, 0x14) == -1) return false;
    for (const int at : {0x14, 0x18})
        if (layout == 0 && nodeWith(here, kNear, kNodeWater, at) == -1) layout = at;
    return layout != 0;
}

}  // namespace

// In front of the player, near enough to be what they wait for.
static bool inFront(const world::Pose& player, const guides::Point& at, float* ahead) {
    const float dx = at.x - player.x, dy = at.y - player.y;
    *ahead = dx * player.forwardX + dy * player.forwardY;
    return *ahead > 0 && *ahead < kCrossingAhead &&
           std::fabs(dx * player.forwardY - dy * player.forwardX) < kCrossingSide &&
           std::fabs(at.z - player.z) < kCrossingHeight;
}

Crossing::Place Crossing::findGate(const world::Pose& player) const {
    Place best;
    if (!nativeExists(kClosestObject)) return best;
    // Searched from ahead, so that the gate just behind the player doesn't hide the one in front.
    const Vector3 middle = vectorOf(player.x + player.forwardX * kCrossingAhead / 2,
                                    player.y + player.forwardY * kCrossingAhead / 2, player.z);
    for (const uint64_t model : kGateModels) {
        const Object gate = vh::invoke<Object>(kClosestObject, middle, kCrossingAhead / 2 + 5, model, FALSE, FALSE, FALSE);
        if (!gate.valid() || !ENTITY::DOES_ENTITY_EXIST(gate)) continue;
        const Vector3 at = ENTITY::GET_ENTITY_COORDS(gate, FALSE);
        Place place;
        place.at = {at.x, at.y, at.z};
        place.found = inFront(player, place.at, &place.ahead);
        if (place.found && (!best.found || place.ahead < best.ahead)) best = place;
    }
    return best;
}

Crossing::Place Crossing::findNode(const world::Pose& player, int flag, int closedFlag) {
    const cost::Timer timer(cost::Part::RoadMarks);
    Place place;
    if (!knowLayout(player, layout_)) return place;
    const Vector3 middle = vectorOf(player.x + player.forwardX * kCrossingAhead / 2,
                                    player.y + player.forwardY * kCrossingAhead / 2, player.z);
    const int id = nodeWith(middle, kCrossingAhead / 2 + 3, flag, layout_);
    if (id == -1) return place;
    place.at = nodeAt(id);
    place.found = inFront(player, place.at, &place.ahead);
    place.id = id;
    place.closed = place.found && nativeExists(kNodeHasFlag) && vh::invoke<bool>(kNodeHasFlag, id, closedFlag);
    return place;
}

// Level with the road, at eight heights, and halfway between those every other time: the gate's arm is thin.
void Crossing::castRays(const world::Player& player) {
    const cost::Timer timer(cost::Part::GateRays);
    down_ = bridgeGate_ = false;
    hitAt_ = -1;
    hitModel_ = 0;
    if (!nativeExists(kRay) || !nativeExists(kRayResult) || !nativeExists(kModelOf)) return;
    const Vehicle mine = PED::GET_VEHICLE_PED_IS_USING(PLAYER::PLAYER_PED_ID(), FALSE);
    const guides::Ground ground = groundUnder(player);
    oddRays_ = !oddRays_;
    for (int i = 0; i < kRays && !down_; ++i) {
        const float up = kLowestRay + kRayStep * (static_cast<float>(i) + (oddRays_ ? 0.5f : 0.0f));
        const guides::Point end = guides::onRoad(ground, kRayLength, 0);
        const Vector3 from = vectorOf(player.pose.x, player.pose.y, player.pose.z + up);
        const Vector3 to = vectorOf(end.x, end.y, end.z + ground.below + up);
        constexpr int kEverything = -1, kGlassStops = 4;
        const int handle = vh::invoke<int>(kRay, from, to, kEverything, mine, kGlassStops);
        if (handle == 0) return;  // the game has only a few results to give out at a time
        alignas(16) uint64_t hit[2] = {};
        alignas(16) float at[4] = {}, normal[4] = {};
        alignas(16) Entity entity[1] = {};
        const int state = vh::invoke<int>(kRayResult, handle, reinterpret_cast<Any>(hit), reinterpret_cast<Any>(at),
                                          reinterpret_cast<Any>(normal), reinterpret_cast<Any>(entity), TRUE);
        if (state != 2) return;
        if (static_cast<uint32_t>(hit[0]) == 0 || !entity[0].valid()) continue;
        const uint64_t model = vh::invoke<uint64_t>(kModelOf, entity[0]);
        const float distance = std::hypot(at[0] - from.x, at[1] - from.y);
        const auto isOneOf = [model](const auto& models) { return std::find(std::begin(models), std::end(models), model) != std::end(models); };
        bridgeGate_ = isOneOf(kBridgeGateModels);
        if (bridgeGate_) {
            const Vector3 foot = ENTITY::GET_ENTITY_COORDS(entity[0], FALSE);
            bridgeGate_ = std::hypot(at[0] - foot.x, at[1] - foot.y) > kGatePost;
        }
        down_ = bridgeGate_ || (isOneOf(kGateModels) && distance < kTrainGateReach);
        if (down_ || hitAt_ < 0 || distance < hitAt_) {
            hitAt_ = distance;
            hitModel_ = model;
        }
    }
}

// The nearest car of a train, on this level.
void Crossing::findTrain(const world::Pose& player, uint32_t nowMs) {
    if (trainRead_ && nowMs - trainAt_ < kTrainMs) return;
    const cost::Timer timer(cost::Part::Trains);
    trainRead_ = true;
    trainAt_ = nowMs;
    train_ = -1;
    if (!nativeExists(kIsTrain) || !nativeExists(kModelOf)) return;
    std::vector<Entity> found;
    vehiclesNear(PLAYER::PLAYER_PED_ID(), player, kTrainAround, found);
    // What is a train stays one, so each vehicle is only asked once while it is on the list.
    std::vector<Seen> before;
    before.swap(vehicles_);
    for (const Entity& e : found) {
        const world::Id id = idOf(e);
        const auto same = [&](const Seen& v) { return v.id == id; };
        if (std::any_of(vehicles_.begin(), vehicles_.end(), same)) continue;
        const auto known = std::find_if(before.begin(), before.end(), same);
        if (known == before.end() && !ENTITY::DOES_ENTITY_EXIST(e)) continue;
        const bool train = known != before.end() ? known->train : vh::invoke<bool>(kIsTrain, vh::invoke<uint64_t>(kModelOf, e));
        vehicles_.push_back({id, train});
        if (!train || !ENTITY::DOES_ENTITY_EXIST(e)) continue;
        const Vector3 at = ENTITY::GET_ENTITY_COORDS(e, FALSE);
        if (std::fabs(at.z - player.z) > kTrainHeight) continue;
        const float distance = std::hypot(at.x - player.x, at.y - player.y);
        if (train_ < 0 || distance < train_) train_ = distance;
    }
}

const char* Crossing::closedBy() const {
    if (down_) return "by the gate";
    if (node_.closed || bridge_.closed) return "by the road";
    if (heldByGame_ && (node_.found || bridge_.found || (train_ >= 0 && train_ < kTrainAround))) return "by the game";
    if (node_.found && train_ >= 0 && train_ < kTrainClose) return "by a train";
    return nullptr;
}

bool Crossing::read(const world::Player& player, bool standing, uint32_t nowMs) {
    if (!fresh_ || nowMs - foundAt_ >= kCrossingMs) {
        node_ = findNode(player.pose, kNodeRailwayCrossing, kNodeCrossingClosed);
        bridge_ = findNode(player.pose, kNodeDrawbridge, kNodeBridgeClosed);
        foundAt_ = nowMs;
    }
    if (!standing) {
        down_ = bridgeGate_ = heldByGame_ = atBridge_ = false;
        hitAt_ = -1;
        hitModel_ = 0;
    } else if (!fresh_ || nowMs - rayAt_ >= kRayMs) {
        castRays(player);
        heldByGame_ = nativeExists(kStoppedAtLights) &&
                      VEHICLE::IS_VEHICLE_STOPPED_AT_TRAFFIC_LIGHTS(
                          PED::GET_VEHICLE_PED_IS_USING(PLAYER::PLAYER_PED_ID(), FALSE));
        rayAt_ = nowMs;
    }
    fresh_ = true;
    if (!standing) return false;
    if (node_.found || heldByGame_) findTrain(player.pose, nowMs);
    if (closedBy() == nullptr) return false;
    atBridge_ = bridgeGate_ || (!down_ && !node_.closed && (bridge_.closed || (!node_.found && bridge_.found)));  // kept while single looks miss the gate
    return true;
}

void Crossing::readExtras(const world::Player& player, uint32_t nowMs) {
    if (!extras_ || nowMs - gateAt_ >= kCrossingMs) {
        gate_ = findGate(player.pose);
        flags_ = 0;
        if (node_.found && nativeExists(kNodeHasFlag))
            for (int bit = 0; bit < 25; ++bit) flags_ |= static_cast<uint32_t>(vh::invoke<bool>(kNodeHasFlag, node_.id, bit)) << bit;
        gateAt_ = nowMs;
    }
    extras_ = true;
    findTrain(player.pose, nowMs);
}

std::string Crossing::describe() const {
    char gate[24] = "none", node[48] = "none", bridge[24] = "none", hit[48] = "nothing", train[24] = "none";
    if (gate_.found) std::snprintf(gate, sizeof(gate), "%.0f m", gate_.ahead);
    if (node_.found)
        std::snprintf(node, sizeof(node), "%.0f m%s, flags %X", node_.ahead, node_.closed ? " CLOSED" : "", flags_);
    if (bridge_.found) std::snprintf(bridge, sizeof(bridge), "%.0f m%s", bridge_.ahead, bridge_.closed ? " CLOSED" : "");
    if (layout_ == 0) std::snprintf(node, sizeof(node), "can't search");
    if (down_)
        std::snprintf(hit, sizeof(hit), "%s DOWN %.0f m", bridgeGate_ ? "BRIDGE GATE" : "GATE", hitAt_);
    else if (hitAt_ >= 0)
        std::snprintf(hit, sizeof(hit), "%016llX %.0f m", static_cast<unsigned long long>(hitModel_), hitAt_);
    if (train_ >= 0) std::snprintf(train, sizeof(train), "%.0f m", train_);
    char text[256];
    std::snprintf(text, sizeof(text), "crossing: gate %s, road mark %s, bridge mark %s, in the way: %s, train %s, game says you're %s", gate,
                  node, bridge, hit, train, heldByGame_ ? "held at a light" : "not held");
    return text;
}

panel::Crossing Crossing::seen() const {
    panel::Crossing c;
    c.canSearch = layout_ != 0;
    if (gate_.found) c.gate = gate_.ahead;
    if (node_.found) c.roadMark = node_.ahead;
    if (bridge_.found) c.bridgeMark = bridge_.ahead;
    c.roadClosed = node_.closed;
    c.bridgeClosed = bridge_.closed;
    c.atBridge = atBridge_;
    c.inTheWay = hitAt_;
    c.model = hitModel_;
    c.gateDown = down_;
    c.train = train_;
    c.heldByGame = heldByGame_;
    c.closedBy = closedBy();
    return c;
}

bool Crossing::gate(guides::Point* out) const {
    if (gate_.found) *out = gate_.at;
    return gate_.found;
}

bool Crossing::node(guides::Point* out) const {
    if (node_.found) *out = node_.at;
    return node_.found;
}

bool Crossing::bridge(guides::Point* out) const {
    if (bridge_.found) *out = bridge_.at;
    return bridge_.found;
}

void StopSign::clear() {
    const int layout = layout_;
    *this = {};
    layout_ = layout;
}

bool StopSign::read(const world::Player& player, const Junction& junction, bool askEntrance, uint32_t nowMs) {
    const cost::Timer timer(cost::Part::RoadMarks);
    if (fresh_ && nowMs - readAt_ < kStopSignMs) return here();
    clear();
    fresh_ = true;
    readAt_ = nowMs;
    const world::Pose& p = player.pose;
    if (!knowLayout(p, layout_)) return false;
    const auto along = [&](const guides::Point& at) { return (at.x - p.x) * p.forwardX + (at.y - p.y) * p.forwardY; };
    const auto aside = [&](const guides::Point& at) { return std::fabs((at.x - p.x) * p.forwardY - (at.y - p.y) * p.forwardX); };

    constexpr float kMiddle = (kSignAhead - kSignBehind) / 2, kReach = (kSignAhead + kSignBehind) / 2;
    const int sign = nodeWith(vectorOf(p.x + p.forwardX * kMiddle, p.y + p.forwardY * kMiddle, p.z), kReach + 2, kNodeStop, layout_);
    if (sign == -1) return false;
    at_ = nodeAt(sign);
    ahead_ = along(at_);
    marked_ = ahead_ > -kSignBehind && ahead_ < kSignAhead && aside(at_) < kSignSide && std::fabs(at_.z - p.z) < kCrossingHeight;
    if (!marked_) return false;

    guides::Point own;
    float dirX = 0, dirY = 0;
    const bool atMark = askEntrance && entranceNear(at_, &own, &dirX, &dirY) && flatDistance(own, at_) < kSignAtEntrance;
    if (atMark) {  // the same as the arrow in the debug view
        wayOut_ = dirX * p.forwardX + dirY * p.forwardY <= kSameDirection;
        hasEntrance_ = atEntrance_ = !wayOut_;
        entrance_ = own;
        entranceAhead_ = along(own);
    } else if ((hasEntrance_ = junction.position(&entrance_))) {
        entranceAhead_ = along(entrance_);
        atEntrance_ = flatDistance(entrance_, at_) < kSignToEntrance &&
                      std::fabs(entrance_.z - at_.z) < kCrossingHeight;
    }
    guides::Point other;
    if (!atMark) wayOut_ = junction.oncoming(&other) && flatDistance(other, at_) < kSignAtEntrance;
    const int middle = nodeWith(vectorOf(at_.x, at_.y, at_.z), kSignToJunction, kNodeJunction, layout_);
    hasJunction_ = middle != -1;
    if (!hasJunction_) return here();
    junction_ = nodeAt(middle);
    junctionAhead_ = along(junction_);
    beyond_ = junctionAhead_ > kPastSign && junctionAhead_ - ahead_ > kPastSign &&
                   aside(junction_) < kJunctionSide &&
                   std::fabs(junction_.z - p.z) < kCrossingHeight;
    return here();
}

std::string StopSign::describe() const {
    char mark[48] = "none", entrance[48] = "none", junction[64] = "none";
    if (marked_) std::snprintf(mark, sizeof(mark), "%.0f m at %.1f %.1f", ahead_, at_.x, at_.y);
    if (layout_ == 0) std::snprintf(mark, sizeof(mark), "can't search");
    if (hasEntrance_)
        std::snprintf(entrance, sizeof(entrance), "%.1f %.1f%s", entrance_.x, entrance_.y, atEntrance_ ? "" : " (too far)");
    if (wayOut_) std::snprintf(entrance, sizeof(entrance), "for another direction");
    if (hasJunction_)
        std::snprintf(junction, sizeof(junction), "%.1f %.1f%s", junction_.x, junction_.y, beyond_ ? "" : " (not beyond it)");
    char text[256];
    std::snprintf(text, sizeof(text), "stop sign: road mark %s, entrance %s, nearest junction %s", mark, entrance, junction);
    return text;
}

panel::StopSign StopSign::seen() const {
    panel::StopSign s;
    s.canSearch = layout_ != 0;
    s.marked = marked_;
    s.roadMark = ahead_;
    s.hasJunction = here();
    s.junction = beyond_ ? junctionAhead_ : entranceAhead_;
    s.entranceOnly = !beyond_;
    s.here = here();
    return s;
}

bool StopSign::node(guides::Point* out) const {
    if (marked_) *out = at_;
    return marked_;
}

void StopMarks::read(const world::Player& player, bool askEntrance, uint32_t nowMs) {
    const world::Pose& p = player.pose;
    if (!knowLayout(p, layout_)) return;
    const guides::Point here = {p.x, p.y, p.z};
    const auto place = [](const std::pair<int, int>& cell) { return guides::Point{static_cast<float>(cell.first) * kMarkGrid, static_cast<float>(cell.second) * kMarkGrid, 0}; };
    // A bit further than they are looked for, so that they don't come and go at the edge.
    const auto gone = [&](const guides::Point& at) { return flatDistance(at, here) > kMarkRange + 2 * kMarkGrid; };
    known_.erase(std::remove_if(known_.begin(), known_.end(), [&](const Known& k) { return gone(k.mark.at); }), known_.end());
    for (auto it = searched_.begin(); it != searched_.end();)
        it = gone(place(it->first)) || nowMs - it->second >= kMarkAgainMs ? searched_.erase(it) : std::next(it);

    // The nearest places that haven't been asked.
    std::vector<std::pair<float, std::pair<int, int>>> left;
    const int middleX = static_cast<int>(std::lround(p.x / kMarkGrid)), middleY = static_cast<int>(std::lround(p.y / kMarkGrid));
    constexpr int kCells = static_cast<int>(kMarkRange / kMarkGrid) + 1;
    for (int x = middleX - kCells; x <= middleX + kCells; ++x)
        for (int y = middleY - kCells; y <= middleY + kCells; ++y) {
            const float distance = flatDistance(place({x, y}), here);
            if (distance <= kMarkRange && !searched_.count({x, y})) left.push_back({distance, {x, y}});
        }
    const size_t now = std::min(left.size(), static_cast<size_t>(kMarksAFrame));
    std::partial_sort(left.begin(), left.begin() + static_cast<std::ptrdiff_t>(now), left.end());
    for (size_t i = 0; i < now; ++i) {
        const guides::Point at = place(left[i].second);
        searched_[left[i].second] = nowMs;
        const int id = nodeWith(vectorOf(at.x, at.y, p.z), kMarkReach, kNodeStop, layout_);
        if (id == -1 || std::any_of(known_.begin(), known_.end(), [&](const Known& k) { return k.id == id; })) continue;
        Known found{id, {}, -1, false, false, 0};
        found.mark.at = nodeAt(id);
        known_.push_back(found);
    }

    // One mark's direction in a frame.
    if (!askEntrance) return;
    for (Known& k : known_) {
        if (k.asked && nowMs - k.askedAt < kDirectionAgainMs) continue;
        k.asked = true;
        k.askedAt = nowMs;
        guides::Point entrance;
        float dirX = 0, dirY = 0;
        // Asked again and again, also when known: a junction that is nearer may only be loaded now.
        if (entranceNear(k.mark.at, &entrance, &dirX, &dirY)) {
            const float distance = flatDistance(entrance, k.mark.at);
            if (k.entranceAt < 0 || distance < k.entranceAt - 0.1f) {
                k.entranceAt = distance;
                if (distance < kSignAtEntrance) k.mark = {k.mark.at, true, dirX, dirY};
                k.told = false;
            }
        }
        break;
    }
}

std::vector<StopMarks::Mark> StopMarks::marks() const {
    std::vector<Mark> out;
    for (const Known& k : known_) out.push_back(k.mark);
    return out;
}

std::string StopMarks::news() {
    for (Known& k : known_) {
        if (k.told || !k.asked) continue;
        k.told = true;
        char way[64] = "direction unknown, no junction entrance near";
        if (k.mark.hasDirection)
            std::snprintf(way, sizeof(way), "traffic drives %.2f %.2f, entrance %.1f m off", k.mark.dirX, k.mark.dirY, k.entranceAt);
        else if (k.entranceAt >= 0)
            std::snprintf(way, sizeof(way), "direction unknown, nearest entrance %.1f m off", k.entranceAt);
        char text[128];
        std::snprintf(text, sizeof(text), "stop mark at %.1f %.1f: %s", k.mark.at.x, k.mark.at.y, way);
        return text;
    }
    return {};
}

bool Horns::available() { return nativeExists(kSetHornEnabled); }

// Someone a mission has already told to be silent is left alone, so that they aren't given their voice back here.
void Horns::silence(Muted& muted) {
    if (!nativeExists(kStopSpeaking) || !nativeExists(kSpeechDisabled)) return;
    const Vehicle vehicle = entityOf(muted.id);
    for (int seat = -1; seat < kSeats - 1; ++seat) {
        const Ped ped = VEHICLE::GET_PED_IN_VEHICLE_SEAT(vehicle, seat);
        if (!ped.valid() || AUDIO::IS_AMBIENT_SPEECH_DISABLED(ped)) continue;
        if (nativeExists(kStopSpeech)) AUDIO::STOP_CURRENT_PLAYING_AMBIENT_SPEECH(ped, 0);
        AUDIO::STOP_PED_SPEAKING(ped, TRUE);
        const world::Id id = idOf(ped);
        if (std::find(muted.people.begin(), muted.people.end(), id) == muted.people.end()) muted.people.push_back(id);
    }
}

bool Horns::isOff(const world::Id& id) const {
    return std::any_of(muted_.begin(), muted_.end(), [&](const Muted& m) { return m.id == id; });
}

void Horns::apply(const std::vector<world::Id>& muted, uint32_t nowMs) {
    const cost::Timer timer(cost::Part::Drivers);
    for (auto it = muted_.begin(); it != muted_.end();) {
        const bool stays = std::find(muted.begin(), muted.end(), it->id) != muted.end();
        if (!stays) {
            const Vehicle vehicle = entityOf(it->id);
            if (ENTITY::DOES_ENTITY_EXIST(vehicle)) AUDIO::SET_HORN_ENABLED(vehicle, TRUE);
            for (const world::Id& person : it->people)
                if (ENTITY::DOES_ENTITY_EXIST(entityOf(person))) AUDIO::STOP_PED_SPEAKING(entityOf(person), FALSE);
            it = muted_.erase(it);
        } else {
            ++it;
        }
    }
    size_t done = 0;  // the rest has its turn in the next frames: each car takes about a dozen calls to the game
    for (const world::Id& id : muted) {
        if (done == kHornsAFrame) break;
        auto it = std::find_if(muted_.begin(), muted_.end(), [&](const Muted& m) { return m.id == id; });
        const bool isNew = it == muted_.end();
        if (!isNew && nowMs - it->at < kRepeatMs) continue;
        const Vehicle vehicle = entityOf(id);
        if (!ENTITY::DOES_ENTITY_EXIST(vehicle)) continue;
        if (isNew && nativeExists(kStopHorn)) vh::invoke<void>(kStopHorn, vehicle);  // it may be honking already
        AUDIO::SET_HORN_ENABLED(vehicle, FALSE);
        if (isNew) {
            muted_.push_back({id, nowMs, {}});
            it = muted_.end() - 1;
        }
        it->at = nowMs;
        silence(*it);
        ++done;
    }
}

bool StopForMe::available() { return nativeExists(kForceOthersToStop); }

void StopForMe::set(bool on, uint32_t nowMs) {
    const cost::Timer timer(cost::Part::Drivers);
    const Vehicle mine = on ? PED::GET_VEHICLE_PED_IS_USING(PLAYER::PLAYER_PED_ID(), FALSE) : Vehicle{};
    const Vehicle before = entityOf(marked_);
    if (before.valid() && !(before == mine)) {
        if (ENTITY::DOES_ENTITY_EXIST(before)) vh::invoke<void>(kForceOthersToStop, before, FALSE);
        marked_ = {};
    }
    if (!mine.valid() || (before == mine && nowMs - at_ < kRepeatMs)) return;
    vh::invoke<void>(kForceOthersToStop, mine, TRUE);
    marked_ = idOf(mine);
    at_ = nowMs;
}

}  // namespace game
