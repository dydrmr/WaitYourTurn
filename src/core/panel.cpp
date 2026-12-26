#include "panel.h"

#include <cstdio>

namespace panel {
namespace {

std::string metres(float distance, const char* format = "%.0f m") {
    char text[32];
    std::snprintf(text, sizeof(text), format, distance);
    return text;
}

uint32_t verdictColour(const scene::Findings& f) {
    if (!f.stopped) return kGrey;
    if (f.red || f.atCrossing || f.stopSignLeft > 0) return kRed;
    if (f.carAhead) return kOrange;
    return f.heldUp ? kAmber : kGreen;
}

Row lightRow(const State& s) {
    uint32_t colour = kGrey;
    std::string text = !s.junction ? "no junction" : !s.hasLights ? "none here" : "unknown";
    if (s.light != scene::Light::Unknown) {
        colour = s.light == scene::Light::Red ? kRed : s.light == scene::Light::Amber ? kAmber : kGreen;
        text = scene::nameOf(s.light);
        if (s.secondsLeft >= 0) text += metres(s.secondsLeft, ", %.0f s left");
        if (s.asRed) text += " (as red)";
    }
    return {Row::Pair, "Light", text, colour};
}

std::string milliseconds(double average, double most) {
    char text[48];
    std::snprintf(text, sizeof(text), "%.2f ms, most %.2f", average, most);
    return text;
}

void addCost(std::vector<Row>& out, const cost::Cost& c) {
    out.push_back({Row::Heading, "PERFORMANCE, PER FRAME", "", kGrey});
    if (!c.known) {
        for (const char* label : {"Mod", "Mod's share", "Debug view", "Whole frame"})
            out.push_back({Row::Pair, label, "measuring", kGrey});
        return;
    }
    const uint32_t colour = c.mod >= 5 ? kRed : c.mod >= 1 ? kAmber : kGreen;  // ViceHook warns about a plugin from 5 ms on
    char share[32], frame[48];
    std::snprintf(share, sizeof(share), "%.1f%% of the frame", c.frame > 0 ? 100 * c.mod / c.frame : 0.0);
    std::snprintf(frame, sizeof(frame), "%.1f ms, %.0f fps", c.frame, c.frame > 0 ? 1000 / c.frame : 0.0);
    out.push_back({Row::Pair, "Mod", milliseconds(c.mod, c.modMost), colour});
    out.push_back({Row::Pair, "Mod's share", share, colour});
    out.push_back({Row::Pair, "Debug view", milliseconds(c.debug, c.debugMost), kWhite});
    out.push_back({Row::Pair, "Whole frame", frame, kWhite});
}

Row found(const char* label, float distance) {
    return distance < 0 ? Row{Row::Pair, label, "none", kGrey} : Row{Row::Pair, label, metres(distance), kWhite};
}

}  // namespace

const char* verdict(const scene::Findings& f) {
    return !f.stopped            ? "DRIVING"
           : f.red && !f.carAhead ? "FIRST AT RED"
           : f.red                ? "IN LINE AT RED"
           : f.carAhead           ? "BLOCKED"
           : f.atCrossing         ? "CROSSING CLOSED"
           : f.atStopSign         ? "AT STOP SIGN"
           : f.heldUp             ? "AT AMBER"
                                  : "CLEAR";
}

std::vector<Row> rows(const State& s) {
    const scene::Findings& f = s.findings;
    std::vector<Row> out;
    out.push_back({Row::Verdict, verdict(f), "", verdictColour(f)});
    if (s.ignoringGreen) out.push_back({Row::Note, "Green lights count as red", "", kAmber});

    // The car ahead and the drivers at a red are only looked for once the player has stopped.
    out.push_back(lightRow(s));
    if (f.stopped) {
        out.push_back({Row::Pair, "Car ahead", f.carAhead ? metres(f.carAheadDistance, "%.1f m") : "none",
                       f.carAhead ? kOrange : kGrey});
        const bool any = f.ownLaneAtRed + f.nextLanesAtRed > 0;
        out.push_back({Row::Pair, "Held at red",
                       any ? std::to_string(f.ownLaneAtRed) + " in lane, " + std::to_string(f.nextLanesAtRed) + " beside"
                           : "none",
                       any ? kWhite : kGrey});
    } else {
        out.push_back({Row::Pair, "Car ahead", "-", kGrey});
        out.push_back({Row::Pair, "Held at red", "-", kGrey});
    }

    out.push_back({Row::Heading, "OTHER DRIVERS", "", kGrey});
    out.push_back({Row::Pair, "Passing you", s.noPassing ? "prevented" : "allowed", s.noPassing ? kBlue : kGrey});
    out.push_back({Row::Pair, "Kept quiet", std::to_string(s.quiet), s.quiet ? kPurple : kGrey});
    out.push_back({Row::Pair, "Cars near", std::to_string(s.cars) + (s.wholeList ? ", from full list" : ""), s.cars ? kWhite : kGrey});

    const StopSign& sign = s.stopSign;
    out.push_back({Row::Heading, "STOP SIGN", "", kGrey});
    out.push_back({Row::Pair, "Here", !sign.here ? "no" : !f.atStopSign ? "yes" : f.stopSignLeft > 0 ? metres(f.stopSignLeft, "yes, %.0f s left") : "yes, time is up",
                   sign.here ? kRed : kGrey});
    out.push_back({Row::Pair, "Road mark", !sign.canSearch ? "can't search" : sign.marked ? metres(sign.roadMark) : "none",
                   sign.marked ? kWhite : kGrey});
    out.push_back({Row::Pair, "Junction", sign.hasJunction ? metres(sign.junction, sign.entranceOnly ? "entrance, %.0f m" : "%.0f m") : sign.marked ? "none ahead" : "-",
                   sign.hasJunction ? kWhite : kGrey});

    const Crossing& c = s.crossing;
    out.push_back({Row::Heading, "RAILROAD CROSSING", "", kGrey});
    out.push_back({Row::Pair, "Closed", c.closedBy ? c.closedBy : "no", c.closedBy ? kRed : kGrey});
    out.push_back(found("Gate", c.gate));
    if (c.gateDown) out.back() = {Row::Pair, "Gate", "DOWN, " + metres(c.inTheWay), kRed};
    out.push_back(found("Road mark", c.roadMark));
    if (!c.canSearch) out.back().value = "can't search";
    out.push_back(found("In the way", c.gateDown ? -1 : c.inTheWay));
    if (c.gateDown) {
        out.back() = {Row::Pair, "In the way", "the gate", kRed};
    } else if (c.inTheWay >= 0) {  // the model tells which object it is, should the gate be one the mod doesn't know
        char model[24];
        std::snprintf(model, sizeof(model), "%016llX", static_cast<unsigned long long>(c.model));
        out.push_back({Row::Pair, "", model, kGrey});
    }
    out.push_back(found("Train", c.train));
    out.push_back({Row::Pair, "Game says", c.heldByGame ? "held at a light" : "not held", c.heldByGame ? kWhite : kGrey});
    addCost(out, s.cost);
    return out;
}

}  // namespace panel
