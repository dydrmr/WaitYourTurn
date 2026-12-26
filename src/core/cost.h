// What the mod costs per frame, with the debug view apart from the rest. Game-independent, like world.h.
#pragma once
#include <algorithm>

namespace cost {

// Milliseconds a frame: the averages of the last second, and the most in one frame in the last 10 s.
struct Cost {
    bool known = false;  // not in the first second
    double mod = 0, modMost = 0, debug = 0, debugMost = 0;
    double frame = 0;    // the game's whole frame
};

class Meter {
public:
    // Once a frame: when it is, and what the two took in it.
    void add(double nowMs, double mod, double debug) {
        if (frames_ == 0 && !cost_.known) startedAt_ = nowMs;  // that frame's own time only opens the first second
        else ++timed_;
        ++frames_;
        mod_ += mod;
        debug_ += debug;
        Most& most = most_[second_];
        most.mod = std::max(most.mod, mod);
        most.debug = std::max(most.debug, debug);
        if (nowMs - startedAt_ < 1000 || timed_ == 0) return;

        cost_ = {true, mod_ / frames_, 0, debug_ / frames_, 0, (nowMs - startedAt_) / timed_};
        for (const Most& m : most_) {
            cost_.modMost = std::max(cost_.modMost, m.mod);
            cost_.debugMost = std::max(cost_.debugMost, m.debug);
        }
        second_ = (second_ + 1) % kSeconds;
        most_[second_] = {};
        frames_ = timed_ = 0;
        mod_ = debug_ = 0;
        startedAt_ = nowMs;
    }
    const Cost& cost() const { return cost_; }

private:
    static constexpr int kSeconds = 10;
    struct Most {
        double mod = 0, debug = 0;
    };
    Cost cost_;
    Most most_[kSeconds];
    int second_ = 0, frames_ = 0, timed_ = 0;
    double startedAt_ = 0, mod_ = 0, debug_ = 0;
};

}  // namespace cost
