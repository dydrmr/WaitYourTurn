// What the mod costs per frame and where in it the time goes, with the debug view apart. Game-independent, like world.h.
#pragma once
#include <algorithm>
#include <cstdint>

namespace cost {

// The parts add up to the mod's whole time: a part that begins inside another one interrupts that one's time.
enum class Part {
    Other,      // the rest, the decisions among it
    Player,     // the player's car. The same few calls to the game in each frame, so also a measure of how slow those are
    Light,
    RoadMarks,  // stop signs, crossings and drawbridges on the road
    GateRays,
    Trains,     // without the lists it goes through
    GameList,   // the game's list of cars
    HookList,   // ViceHook's list
    Cars,       // looking at each car
    Drivers,    // horns, voices, waiting behind the player
    Debug,      // the debug view and what is only looked up for it
};
constexpr int kParts = static_cast<int>(Part::Debug) + 1;

// Milliseconds a frame: the average of the last second, and the most in one frame in the last 10 s.
struct Time {
    double average = 0, most = 0;
};
struct Cost {
    bool known = false;  // not in the first second
    Time mod;            // all parts but the debug view
    Time parts[kParts];
    double timing = 0;   // about what measuring takes of it, average
    double frame = 0;    // the game's whole frame
};

class Profiler {
public:
    // `clock` gives milliseconds; one reading of it takes `clockCost`.
    void setClock(double (*clock)(), double clockCost) {
        clock_ = clock;
        clockCost_ = clockCost;
    }

    // Around everything the mod does in a frame. While it is off nothing is timed, and what was known is forgotten.
    void beginFrame(bool on) {
        on = on && clock_;
        if (!on) {
            if (known_ || frames_ || framesTimed_) forget();
            on_ = false;
            return;
        }
        const double now = clock_();
        if (on_ && lastBegin_ >= 0) {
            period_ += now - lastBegin_;
            ++framesTimed_;
        }
        if (!on_) forget();
        on_ = inFrame_ = true;
        lastBegin_ = since_ = now;
        if (secondAt_ < 0) secondAt_ = now;
        current_ = Part::Other;
        reads_ = 2;
        std::fill(now_, now_ + kParts, 0.0);
    }
    void endFrame() {
        if (!on_ || !inFrame_) return;
        inFrame_ = false;
        const double now = clock_();
        now_[index(current_)] += now - since_;
        double mod = 0;
        for (int i = 0; i < kParts; ++i) {
            sum_[i] += now_[i];
            most_[second_][i] = std::max(most_[second_][i], now_[i]);
            if (i != index(Part::Debug)) mod += now_[i];
        }
        sumMod_ += mod;
        mostMod_[second_] = std::max(mostMod_[second_], mod);
        allReads_ += reads_;
        ++frames_;
        if (now - secondAt_ >= 1000 && framesTimed_ > 0) finishSecond(now);
    }
    const Cost& cost() const { return known_ ? cost_ : unknown_; }

private:
    friend class Timer;
    static int index(Part p) { return static_cast<int>(p); }
    static constexpr int kSeconds = 10;

    // FALSE when there is nothing to leave: it is off, or inside the debug view, which counts as a whole.
    bool enter(Part part, Part* before) {
        if (!on_ || !inFrame_ || current_ == Part::Debug) return false;
        *before = current_;
        change(part);
        return true;
    }
    void change(Part to) {
        const double now = clock_();
        ++reads_;
        now_[index(current_)] += now - since_;
        since_ = now;
        current_ = to;
    }
    void finishSecond(double now) {
        known_ = cost_.known = true;
        cost_.mod = {sumMod_ / frames_, *std::max_element(mostMod_, mostMod_ + kSeconds)};
        for (int i = 0; i < kParts; ++i) {
            cost_.parts[i] = {sum_[i] / frames_, 0};
            for (const auto& second : most_) cost_.parts[i].most = std::max(cost_.parts[i].most, second[i]);
        }
        cost_.timing = clockCost_ * static_cast<double>(allReads_) / frames_;
        cost_.frame = period_ / framesTimed_;
        second_ = (second_ + 1) % kSeconds;
        std::fill(most_[second_], most_[second_] + kParts, 0.0);
        mostMod_[second_] = 0;
        startSecond(now);
    }
    void startSecond(double now) {
        secondAt_ = now;
        std::fill(sum_, sum_ + kParts, 0.0);
        sumMod_ = period_ = 0;
        frames_ = framesTimed_ = 0;
        allReads_ = 0;
    }
    void forget() {
        startSecond(-1);
        lastBegin_ = -1;
        known_ = false;
        second_ = 0;
        for (auto& second : most_) std::fill(second, second + kParts, 0.0);
        std::fill(mostMod_, mostMod_ + kSeconds, 0.0);
    }

    double (*clock_)() = nullptr;
    double clockCost_ = 0;
    bool on_ = false, inFrame_ = false, known_ = false;
    Part current_ = Part::Other;
    double since_ = 0, lastBegin_ = -1, secondAt_ = -1;
    double now_[kParts] = {}, sum_[kParts] = {}, most_[kSeconds][kParts] = {}, mostMod_[kSeconds] = {};
    double sumMod_ = 0, period_ = 0;
    int second_ = 0, frames_ = 0, framesTimed_ = 0;
    int64_t reads_ = 0, allReads_ = 0;
    Cost cost_;
    const Cost unknown_{};
};

// The script thread's one.
inline Profiler& profiler() {
    static Profiler p;
    return p;
}

// Counts the time until the end of the block as that part's. Costs next to nothing while the profiler is off.
class Timer {
public:
    explicit Timer(Part part) : entered_(profiler().enter(part, &before_)) {}
    ~Timer() {
        if (entered_) profiler().change(before_);
    }
    Timer(const Timer&) = delete;
    Timer& operator=(const Timer&) = delete;

private:
    Part before_ = Part::Other;
    bool entered_;
};

}  // namespace cost
