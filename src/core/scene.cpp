#include "scene.h"

#include <algorithm>
#include <cmath>

namespace scene {
namespace {

constexpr float kSameWay = 0.82f;       // cosine of 35 degrees
constexpr float kMaxHeight = 3.0f;      // further up or down is another road
constexpr float kNextLanes = 5.5f;      // how far to the side the lanes beside the player's reach
constexpr float kStillSpeed = 0.5f;
constexpr float kQueueSpeed = 3.0f;     // a car in front that is faster than this is driving off
constexpr float kInFront = 3.0f;        // nearer than this it is beside the player: two cars can't be in one place
constexpr uint32_t kOpenAgainMs = 1000;    // not seen closed for this long, a crossing is open again
constexpr float kWitnessAhead = 15.0f;  // further on is past the junction

// Where a car is, seen from the player's.
struct Relative {
    float ahead, side, up;
    float sameWay;  // 1: facing the player's way, -1: the opposite way
};

Relative relativeTo(const world::Pose& player, const world::Pose& car) {
    const float dx = car.x - player.x, dy = car.y - player.y;
    return {dx * player.forwardX + dy * player.forwardY, std::fabs(dx * player.forwardY - dy * player.forwardX),
            std::fabs(car.z - player.z), player.forwardX * car.forwardX + player.forwardY * car.forwardY};
}

}  // namespace

const char* nameOf(Light light) {
    switch (light) {
        case Light::Green: return "green";
        case Light::Amber: return "amber";
        case Light::Red: return "red";
        case Light::Unknown: break;
    }
    return "?";
}

Light ignoringGreen(Light light) { return light == Light::Unknown ? light : Light::Red; }

const Findings& Scene::update(const world::Player& player, const std::vector<world::Car>& cars, Light light,
                              uint32_t nowMs, bool crossingClosed, bool stopSign) {
    Findings before = now_;
    now_ = {};
    quiet_.clear();
    if (!player.driving) {
        closedSeen_ = signSeen_ = signOver_ = false;
        return now_;
    }

    now_.stopped = player.pose.speed < (before.stopped ? settings_.goSpeed : settings_.stopSpeed);
    if (now_.stopped) {
        look(player.pose, cars, light);
        if (crossingClosed) {
            closedSeen_ = true;
            closedAt_ = nowMs;
        }
        // An open crossing is no reason to wait. A single look can miss the thin arm.
        now_.atCrossing = closedSeen_ && nowMs - closedAt_ < kOpenAgainMs;
        now_.atStopSign = stopSign && !now_.carAhead;
        if (now_.atStopSign && !signSeen_) {
            signSeen_ = true;
            signAt_ = nowMs;
        }
        if (now_.atStopSign && !signOver_) {
            now_.stopSignLeft = std::max(0.0f, settings_.stopSignSeconds - static_cast<float>(nowMs - signAt_) / 1000);
            // The time is up: they may honk and pass right now, without the times that follow a clear way.
            if (now_.stopSignLeft <= 0) {
                signOver_ = true;
                before.noHonking = before.noPassing = false;
            }
        }
        now_.heldUp = now_.heldUp || now_.atCrossing || now_.stopSignLeft > 0;
    } else {
        closedSeen_ = signSeen_ = signOver_ = false;
    }
    if (now_.heldUp) heldUpAt_ = nowMs;
    const float clearFor = static_cast<float>(nowMs - heldUpAt_) / 1000;
    now_.noHonking = now_.heldUp || (before.noHonking && clearFor < settings_.honkGraceSeconds);
    now_.noPassing = now_.heldUp || (before.noPassing && clearFor < settings_.passGraceSeconds);

    if (!now_.noHonking) return now_;
    // By distance and not by lane, so that the road may bend. Oncoming drivers have nothing to honk about.
    for (const world::Car& car : cars) {
        const Relative at = relativeTo(player.pose, car.pose);
        if (car.traffic && at.ahead < 0 && at.sameWay > 0 && std::hypot(at.ahead, at.side) < settings_.honkRange)
            quiet_.push_back(car.id);
    }
    return now_;
}

// Why the player stands still.
void Scene::look(const world::Pose& player, const std::vector<world::Car>& cars, Light light) {
    for (const world::Car& car : cars) {
        const Relative at = relativeTo(player, car.pose);
        if (at.up >= kMaxHeight) continue;
        const bool ownLane = at.side < settings_.laneHalfWidth;
        // Going the player's way, or standing in the way however it is turned.
        const bool queued = (at.sameWay > kSameWay && car.pose.speed < kQueueSpeed) || car.pose.speed < kStillSpeed;
        if (ownLane && queued && at.ahead > kInFront && at.ahead < settings_.aheadRange &&
            (!now_.carAhead || at.ahead < now_.carAheadDistance)) {
            now_.carAhead = true;
            now_.carAheadDistance = at.ahead;
        }
        if (car.traffic && car.atRedLight && at.sameWay > kSameWay && at.ahead < kWitnessAhead &&
            at.ahead > -kWitnessRange) {
            if (ownLane)
                ++now_.ownLaneAtRed;
            else if (at.side < kNextLanes)
                ++now_.nextLanesAtRed;
        }
    }
    // The next lanes may have a light of their own (a turn arrow), so they only count when the light can't be read.
    now_.red = light == Light::Red || now_.ownLaneAtRed > 0 || (light == Light::Unknown && now_.nextLanesAtRed > 0);
    // Who stops at an amber light waits for the red, and the cars behind would go round until then.
    now_.heldUp = now_.red || now_.carAhead || light == Light::Amber;
}

}  // namespace scene
