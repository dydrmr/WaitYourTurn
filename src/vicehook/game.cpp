#include "game.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "natives.h"

namespace game {
namespace {

constexpr uint32_t kRefreshMs = 333;
constexpr uint32_t kLocateMs = 100;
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

world::Pose poseOf(Entity e) {
    const Vector3 at = ENTITY::GET_ENTITY_COORDS(e, FALSE);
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

// Whether [address, address + size) can be read without a crash.
bool readable(uint64_t address, uint64_t size) {
    const uint64_t end = address + size;
    while (address < end) {
        MEMORY_BASIC_INFORMATION info{};
        if (!VirtualQuery(reinterpret_cast<const void*>(address), &info, sizeof(info))) return false;
        if (info.State != MEM_COMMIT || (info.Protect & (PAGE_NOACCESS | PAGE_GUARD))) return false;
        address = reinterpret_cast<uint64_t>(info.BaseAddress) + info.RegionSize;
    }
    return true;
}

// The game's own list of the vehicles around a ped. The native doesn't fill the buffer it is given: it puts a pointer
// to the game's array there. The array has its count in cell 2 and 16-byte references from cell 5 on (the layout the
// Kerosene mods read in game). Nothing is added when it doesn't look like that.
void nearbyVehicles(Ped ped, std::vector<Entity>& out) {
    alignas(16) uint64_t buffer[8] = {};
    PED::GET_PED_NEARBY_VEHICLES(ped, reinterpret_cast<Any>(buffer));
    const uint64_t array = buffer[0];
    if (array < 0x10000 || (array & 7) || !readable(array, 5 * 8)) return;
    const uint64_t* cells = reinterpret_cast<const uint64_t*>(array);
    const uint64_t count = cells[2];
    if (count > kMaxNearby || !readable(array + 5 * 8, count * 16)) return;
    for (uint64_t i = 0; i < count; ++i) {
        Entity e;
        e.a = cells[5 + i * 2];
        e.b = cells[6 + i * 2];
        if (e.valid()) out.push_back(e);
    }
}

// ViceHook's list of the vehicles in the game: it goes further back, but lacks some traffic. Looked up, so that the plugin
// also loads in an older ViceHook. From 0.14.0's main.h, as is the 1.
void worldVehicles(std::vector<Entity>& out) {
    using WorldGetAll = int (*)(int kind, Entity* out, int cap);
    static const auto list = reinterpret_cast<WorldGetAll>(
        reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"ViceHook.dll"), "worldGetAll")));
    if (!list) return;
    constexpr int kMost = 512;
    static Entity all[kMost];
    const int count = std::min(list(1, all, kMost), kMost);
    for (int i = 0; i < count; ++i)
        if (all[i].valid()) out.push_back(all[i]);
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

uint32_t timeMs() { return static_cast<uint32_t>(MISC::GET_GAME_TIMER()); }

world::Player readPlayer() {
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
    known_.clear();
    cars_.clear();
    fresh_ = false;
}

void Traffic::refresh(const world::Pose& player, float range, bool askAtRed) {
    const Ped me = PLAYER::PLAYER_PED_ID();
    const Vehicle mine = PED::GET_VEHICLE_PED_IS_USING(me, FALSE);
    std::vector<Entity> found;
    nearbyVehicles(me, found);
    worldVehicles(found);
    for (const Known& k : known_) found.push_back(entityOf(k.id));  // once seen, a car stays in while it is in range

    // The lists overlap: each car is looked at once.
    const auto before = [](const Entity& x, const Entity& y) { return x.a != y.a ? x.a < y.a : x.b < y.b; };
    std::sort(found.begin(), found.end(), before);
    found.erase(std::unique(found.begin(), found.end()), found.end());

    known_.clear();
    askAtRed = askAtRed && nativeExists(kStoppedAtLights);
    for (const Entity& e : found) {
        if (e == mine || !ENTITY::DOES_ENTITY_EXIST(e)) continue;
        const Vector3 at = ENTITY::GET_ENTITY_COORDS(e, FALSE);
        const float distance = std::hypot(at.x - player.x, at.y - player.y);
        if (distance > range) continue;
        const bool traffic = isTraffic(e, me);
        const bool atRed = askAtRed && traffic && distance <= scene::kWitnessRange &&
                           VEHICLE::IS_VEHICLE_STOPPED_AT_TRAFFIC_LIGHTS(e);
        known_.push_back({idOf(e), traffic, atRed});
    }
}

void Traffic::locate() {
    cars_.clear();
    for (const Known& k : known_) {
        const Entity e = entityOf(k.id);
        if (ENTITY::DOES_ENTITY_EXIST(e)) cars_.push_back({k.id, poseOf(e), k.traffic, k.atRedLight});
    }
}

const std::vector<world::Car>& Traffic::read(const world::Player& player, float range, bool askAtRed, uint32_t nowMs) {
    const bool refreshNow = !fresh_ || nowMs - refreshedAt_ >= kRefreshMs;
    if (refreshNow) {
        refresh(player.pose, range, askAtRed);
        fresh_ = true;
        refreshedAt_ = nowMs;
    }
    if (refreshNow || nowMs - locatedAt_ >= kLocateMs) {
        locate();
        locatedAt_ = nowMs;
    } else {
        const float seconds = static_cast<float>(nowMs - movedAt_) / 1000;
        for (world::Car& car : cars_) {
            car.pose.x += car.pose.forwardX * car.pose.speed * seconds;
            car.pose.y += car.pose.forwardY * car.pose.speed * seconds;
        }
    }
    movedAt_ = nowMs;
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
    ours_ = false;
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
    ours_ = -std::sin(heading) * player.forwardX + std::cos(heading) * player.forwardY > kSameDirection;
    return ours_;
}

scene::Light Junction::read(const world::Player& player, uint32_t nowMs) {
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

float Junction::secondsLeft() const {
    const float left = floatAt(info_, kInfoSeconds);
    return ours_ && state_ >= 0 && state_ <= 2 && left >= 0 && left < 300 ? left : -1.0f;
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
    for (const world::Id& id : muted) {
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
    }
}

bool StopForMe::available() { return nativeExists(kForceOthersToStop); }

void StopForMe::set(bool on, uint32_t nowMs) {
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
