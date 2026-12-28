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
    const std::string top = verdict(f);
    out.push_back({Row::Verdict, top == "CROSSING CLOSED" && s.crossing.atBridge ? "BRIDGE CLOSED" : top, "", verdictColour(f)});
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
    out.push_back({Row::Heading, "CROSSING OR DRAWBRIDGE", "", kGrey});
    out.push_back({Row::Pair, "Closed", c.closedBy ? c.closedBy : "no", c.closedBy ? kRed : kGrey});
    out.push_back(found("Gate", c.gate));
    if (c.gateDown) out.back() = {Row::Pair, "Gate", "DOWN, " + metres(c.inTheWay), kRed};
    out.push_back(found("Road mark", c.roadMark));
    if (c.roadClosed) out.back() = {Row::Pair, "Road mark", metres(c.roadMark) + ", road closed", kRed};
    if (!c.canSearch) out.back().value = "can't search";
    out.push_back(found("Bridge mark", c.bridgeMark));
    if (c.bridgeClosed) out.back() = {Row::Pair, "Bridge mark", metres(c.bridgeMark) + ", road closed", kRed};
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
    return out;
}

std::vector<Row> rows(const Performance& p) {
    const cost::Cost& c = p.cost;
    const auto number = [](double ms) {
        char text[24];
        std::snprintf(text, sizeof(text), "%.3f", ms);
        return std::string(text);
    };
    const auto colourOf = [](double ms) { return ms >= 5 ? kRed : ms >= 1 ? kAmber : kGreen; };  // ViceHook warns from 5 ms on
    const auto columns = [&](const char* label, const cost::Time& t, uint32_t colour) {
        return c.known ? Row{Row::Columns, label, number(t.average), colour, number(t.most)} : Row{Row::Columns, label, "-", kGrey, "-"};
    };
    const auto part = [&](const char* label, cost::Part which) {
        const cost::Time& t = c.parts[static_cast<int>(which)];
        return columns(label, t, t.most >= 1 ? kAmber : kWhite);
    };
    char text[64];
    std::vector<Row> out;
    out.push_back({Row::Verdict, "PERFORMANCE", "", kGrey});
    out.push_back({Row::Pair, "This mod", p.mod, kWhite});
    out.push_back({Row::Pair, "ViceHook", p.hook, kWhite});
    out.push_back({Row::Pair, "Game", p.game, kWhite});
    out.push_back({Row::Pair, "Plugins", std::to_string(p.plugins), kWhite});
    std::snprintf(text, sizeof(text), "%.1f ms, %.0f fps", c.frame, c.frame > 0 ? 1000 / c.frame : 0.0);
    out.push_back({Row::Pair, "Whole frame", c.known ? text : "measuring", c.known ? kWhite : kGrey});

    out.push_back({Row::Columns, "MS PER FRAME", "average", kGrey, "most in 10 s"});
    out.push_back(columns("Mod", c.mod, colourOf(c.mod.average)));
    out.push_back(part("  Player's car", cost::Part::Player));
    out.push_back(part("  Light", cost::Part::Light));
    out.push_back(part("  Road marks", cost::Part::RoadMarks));
    out.push_back(part("  Gate ahead", cost::Part::GateRays));
    out.push_back(part("  Trains", cost::Part::Trains));
    out.push_back(part("  Game's car list", cost::Part::GameList));
    out.push_back(part("  ViceHook's list", cost::Part::HookList));
    out.push_back(part("  Looking at cars", cost::Part::Cars));
    out.push_back(part("  Other drivers", cost::Part::Drivers));
    out.push_back(part("  The rest", cost::Part::Other));
    out.push_back(part("Debug view", cost::Part::Debug));
    const bool counted = p.hookAverage >= 0;
    out.push_back({Row::Columns, "Both, by ViceHook", counted ? number(p.hookAverage) : "-", counted ? kWhite : kGrey, counted ? number(p.hookMost) : "-"});

    out.push_back({Row::Heading, "BEHIND THE NUMBERS", "", kGrey});
    std::snprintf(text, sizeof(text), "%d game, %d ViceHook%s", p.gameCars, p.hookCars, p.wholeList ? " (all)" : "");
    out.push_back({Row::Pair, "Cars listed", text, kWhite});
    std::snprintf(text, sizeof(text), "%.2f ms for %.0f MB", p.scanMs, p.scanMb);
    out.push_back({Row::Pair, "1.1.0's check", p.scanMs < 0 ? "not tried yet" : text, p.scanMs < 0 ? kGrey : colourOf(p.scanMs)});
    std::snprintf(text, sizeof(text), "%.4f ms of the mod", c.timing);
    out.push_back({Row::Pair, "Measuring", c.known ? text : "-", c.known ? kWhite : kGrey});
    return out;
}

}  // namespace panel
