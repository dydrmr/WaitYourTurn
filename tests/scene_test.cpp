// Offline tests of when the player counts as held up, and for how long the drivers behind wait and keep quiet.
#include "../src/core/scene.h"

#include <cstdio>

using scene::Light;
using world::Car;
static int g_failed = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAILED line %d: %s\n", __LINE__, #c); ++g_failed; } } while (0)

static Car car(uint64_t n, float ahead, float side = 0, float speed = 0) {
    Car c;
    c.id = {n, 1};
    c.traffic = true;
    c.pose.y = ahead;
    c.pose.x = side;
    c.pose.speed = speed;
    return c;
}

static world::Player going(float speed) {
    world::Player p;
    p.driving = true;
    p.pose.speed = speed;
    return p;
}

int main() {
    const world::Player me = going(0);
    {   // Stopped below 1 m/s, until faster than 2 m/s or out of the car.
        scene::Scene s;
        const auto at = [&](float speed) { return s.update(going(speed), {}, Light::Green, 0).stopped; };
        CHECK(!at(1.5f)); CHECK(at(0.9f)); CHECK(at(1.9f)); CHECK(!at(2.1f)); CHECK(!at(1.5f)); CHECK(at(0));
        CHECK(!s.update({}, {}, Light::Red, 0).stopped); CHECK(!s.findings().noPassing); CHECK(at(0));
    }
    {   // Held up at a red or amber, or behind a car. Not at a green, on an open road or while driving.
        const auto heldUp = [&](const world::Player& p, const std::vector<Car>& cars, Light light) {
            scene::Scene s;
            const scene::Findings& f = s.update(p, cars, light, 0);
            CHECK(f.noPassing == f.heldUp); CHECK(f.noHonking == f.heldUp);
            return f.heldUp;
        };
        CHECK(heldUp(me, {}, Light::Red)); CHECK(heldUp(me, {}, Light::Amber));
        CHECK(heldUp(me, {car(1, 7)}, Light::Green)); CHECK(heldUp(me, {car(1, 7)}, Light::Unknown));
        CHECK(!heldUp(me, {car(1, -7)}, Light::Green)); CHECK(!heldUp(me, {}, Light::Unknown));
        CHECK(!heldUp(going(5), {car(1, 7)}, Light::Red));
    }
    {   // Ignoring green, for tests. A junction without lights doesn't become a red one.
        CHECK(scene::ignoringGreen(Light::Green) == Light::Red); CHECK(scene::ignoringGreen(Light::Amber) == Light::Red);
        CHECK(scene::ignoringGreen(Light::Red) == Light::Red); CHECK(scene::ignoringGreen(Light::Unknown) == Light::Unknown);
    }
    {   // In front: a car with no driver counts, the nearest one is reported.
        scene::Scene s;
        Car parked = car(2, 6.5f); parked.traffic = false; parked.pose.forwardX = 1; parked.pose.forwardY = 0;
        const auto& f = s.update(me, {car(1, 13), parked, car(3, -7)}, Light::Green, 0);
        CHECK(f.carAhead); CHECK(f.carAheadDistance == 6.5f); CHECK(!f.red);
    }
    {   // Not in the way: next lane, crossing in front, driving off, on a bridge, across the junction, squeezing past.
        scene::Scene s;
        Car crossing = car(2, 8, 0, 2); crossing.pose.forwardX = 1; crossing.pose.forwardY = 0;
        Car above = car(4, 8); above.pose.z = 6;
        CHECK(!s.update(me, {car(1, 7, 3.5f), crossing, car(3, 9, 0, 6), above, car(5, 20)}, Light::Green, 0).carAhead);
        CHECK(!s.update(me, {car(1, 1.8f, 1.7f, 1)}, Light::Green, 16).carAhead);
    }
    {   // The drivers' word: the own lane always counts, the next lane only without a reading. Oncoming ones never do.
        Car own = car(1, -7), next = car(2, 0, 3.5f), oncoming = car(3, 5, 3.5f);
        own.atRedLight = next.atRedLight = oncoming.atRedLight = true; oncoming.pose.forwardY = -1;
        const auto red = [&](const Car& c, Light light) { scene::Scene s; return s.update(me, {c}, light, 0).red; };
        CHECK(red(own, Light::Green)); CHECK(red(next, Light::Unknown)); CHECK(!red(next, Light::Green)); CHECK(!red(oncoming, Light::Unknown));
    }
    {   // Quiet: traffic up to 50 m back, in other lanes and round a bend too. Not in front, oncoming, further or police.
        scene::Scene s;
        Car oncoming = car(5, -7, -3.5f), police = car(6, -7); oncoming.pose.forwardY = -1; police.traffic = false;
        s.update(me, {car(1, -7), car(2, -40, 20), car(3, 7), car(4, -51), oncoming, police}, Light::Red, 0);
        CHECK(s.quiet().size() == 2); CHECK(s.quiet()[0].a == 1); CHECK(s.quiet()[1].a == 2);
        s.update(me, {car(1, 1, 3)}, Light::Red, 16); CHECK(s.quiet().empty());  // it got in front
    }
    {   // After the light turns green they honk again after 2 s and may pass after 5, whether the player stands or drives.
        // The timer wraps meanwhile.
        for (const float speed : {0.0f, 8.0f}) {
            scene::Scene s;
            const uint32_t t = 0xFFFFFF00u;
            const std::vector<Car> behind = {car(1, -7)};
            CHECK(!s.update(me, behind, Light::Green, t - 9000).noPassing);  // never held up: nothing to run out
            CHECK(s.update(me, behind, Light::Red, t - 8000).noPassing); CHECK(s.update(me, behind, Light::Red, t).noHonking);
            const auto after = [&](uint32_t ms) { s.update(going(speed), behind, Light::Green, t + ms); return s.findings(); };
            CHECK(after(1900).noHonking); CHECK(s.quiet().size() == 1); CHECK(after(1900).noPassing); CHECK(!after(1900).heldUp);
            CHECK(!after(2000).noHonking); CHECK(s.quiet().empty()); CHECK(after(2000).noPassing);
            CHECK(after(4900).noPassing); CHECK(!after(5000).noPassing); CHECK(!after(5100).noPassing); CHECK(!after(5100).noHonking);
            // Held up again, in the middle of it too: both count anew.
            s.update(me, behind, Light::Red, t + 6000); CHECK(after(10000).noPassing); CHECK(!after(10000).noHonking);
            s.update(me, behind, Light::Red, t + 10500); CHECK(after(12400).noHonking); CHECK(after(15000).noPassing); CHECK(!after(15500).noPassing);
        }
    }
    {   // Getting out ends both at once.
        scene::Scene s;
        s.update(me, {car(1, -7)}, Light::Red, 0);
        s.update({}, {car(1, -7)}, Light::Red, 16); CHECK(!s.findings().noPassing); CHECK(!s.findings().noHonking); CHECK(s.quiet().empty());
        CHECK(!s.update(me, {car(1, -7)}, Light::Green, 32).noPassing);
    }
    {   // At a railroad crossing: held up while it is closed, whatever a light says. Not at an open one, nor while driving.
        const auto held = [&](const world::Player& p, bool down, Light light) {
            scene::Scene s; const auto& f = s.update(p, {}, light, 0, down); CHECK(f.noPassing == f.atCrossing); CHECK(f.noHonking == f.atCrossing); return f.atCrossing;
        };
        CHECK(held(me, true, Light::Unknown)); CHECK(held(me, true, Light::Green)); CHECK(!held(me, false, Light::Unknown));
        CHECK(!held(me, false, Light::Green)); CHECK(!held(going(5), true, Light::Unknown));
    }
    {   // Once it was closed, its opening ends it 1 s later, and the times to honk and pass run from there.
        scene::Scene s;
        const auto at = [&](uint32_t ms, bool down, float speed = 0) { return s.update(going(speed), {}, Light::Unknown, ms, down); };
        CHECK(!at(0, false).noPassing); CHECK(at(500, true).atCrossing); CHECK(at(1400, false).atCrossing); CHECK(at(1500, true).atCrossing);
        CHECK(at(2400, false).atCrossing); CHECK(!at(2500, false).atCrossing); CHECK(at(2500, false).noHonking); CHECK(at(7300, false).noPassing);
        CHECK(!at(7500, false).noPassing); CHECK(at(8000, true).atCrossing);
        CHECK(!at(9000, false, 8).atCrossing); CHECK(!at(9500, false).atCrossing);  // the next stop starts anew
    }
    {   // First at a stop sign: held up for 30 s from the stop. Not behind a car, nor while driving.
        scene::Scene s;
        const auto at = [&](uint32_t ms, bool sign, float speed, const std::vector<Car>& cars) { return s.update(going(speed), cars, Light::Unknown, ms, false, sign); };
        const auto both = [](const scene::Findings& f) { return f.noHonking && f.noPassing; };
        const auto neither = [](const scene::Findings& f) { return !f.noHonking && !f.noPassing; };
        CHECK(neither(at(0, true, 8, {}))); CHECK(both(at(1000, true, 0, {}))); CHECK(s.findings().atStopSign); CHECK(s.findings().stopSignLeft == 30);
        CHECK(both(at(30900, true, 0, {}))); CHECK(neither(at(31000, true, 0, {}))); CHECK(s.findings().atStopSign); CHECK(!s.findings().heldUp);  // both end at 30 s
        CHECK(neither(at(90000, true, 0, {}))); CHECK(neither(at(90100, true, 1.5f, {})));  // creeping forward isn't a new stop
        // A car or a red light still count after that, with their usual times.
        CHECK(both(at(91000, true, 0, {car(1, 7)}))); CHECK(both(at(92000, true, 0, {}))); CHECK(!at(93100, true, 0, {}).noHonking); CHECK(at(93100, true, 0, {}).noPassing); CHECK(neither(at(96100, true, 0, {})));
        CHECK(neither(at(97000, false, 8, {})));
        // Driving off in time: the usual 2 and 5 s. The next stop has its own 30 s.
        CHECK(both(at(100000, true, 0, {}))); CHECK(both(at(110000, true, 0, {}))); CHECK(both(at(111000, false, 8, {}))); CHECK(!at(112500, false, 8, {}).noHonking);
        CHECK(at(112500, false, 8, {}).noPassing); CHECK(neither(at(115500, false, 8, {})));
        // The time behind another car doesn't count.
        const std::vector<Car> ahead = {car(1, 7)};
        CHECK(both(at(200000, true, 0, ahead))); CHECK(!s.findings().atStopSign); CHECK(both(at(260000, true, 0, ahead))); CHECK(both(at(261000, true, 0, {})));
        CHECK(both(at(290900, true, 0, {}))); CHECK(neither(at(291000, true, 0, {})));
        // Off when set to 0; a red light has no such limit.
        scene::Settings zero; zero.stopSignSeconds = 0; scene::Scene off(zero);
        CHECK(neither(off.update(me, {}, Light::Unknown, 0, false, true)));
        scene::Scene red; CHECK(both(red.update(me, {}, Light::Red, 0))); CHECK(both(red.update(me, {}, Light::Red, 300000)));
    }
    {   // No grace at all, when it is set so.
        scene::Settings none; none.honkGraceSeconds = none.passGraceSeconds = 0;
        scene::Scene s(none);
        CHECK(s.update(me, {}, Light::Red, 0).noHonking); CHECK(!s.update(me, {}, Light::Green, 16).noHonking); CHECK(!s.findings().noPassing);
    }
    std::printf(g_failed ? "%d checks failed\n" : "scene: all checks passed\n", g_failed);
    return g_failed != 0;
}
