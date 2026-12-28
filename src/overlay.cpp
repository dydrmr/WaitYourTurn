#include "overlay.h"

#include <cstdio>

#include "main.h"

namespace overlay {
namespace {

using guides::Point;

constexpr float kLine = 0.003f, kThin = 0.0018f, kText = 0.017f;
constexpr uint32_t kAhead = 0x35D07FFF, kAheadBlocked = 0xFF8A1FFF, kMarked = 0x4AA8FFFF, kHorn = 0xD9A6FFFF;

uint32_t faded(uint32_t rgba) { return (rgba & 0xFFFFFF00u) | 0x60u; }

uint32_t colourOf(scene::Light light) {
    switch (light) {
        case scene::Light::Green: return 0x30E060FF;
        case scene::Light::Amber: return 0xFFC020FF;
        case scene::Light::Red: return 0xFF3030FF;
        case scene::Light::Unknown: break;
    }
    return 0xFFFFFFFF;
}

// ViceHook 0.11.0's line, looked up so that the plugin also loads in an older one (then only the texts show).
void lineOnScreen(float x1, float y1, float x2, float y2, float width, uint32_t rgba) {
    static const auto draw = reinterpret_cast<decltype(&drawLine)>(
        reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"ViceHook.dll"), "drawLine")));
    if (draw) draw(x1, y1, x2, y2, width, rgba);
}

void path(const std::vector<Point>& points, float width, uint32_t rgba) {
    float lastX = 0, lastY = 0;
    bool last = false;
    for (const Point& p : points) {
        float x = 0, y = 0;
        const bool seen = game::toScreen(p, &x, &y);
        if (seen && last) lineOnScreen(lastX, lastY, x, y, width, rgba);
        last = seen;
        lastX = x;
        lastY = y;
    }
}

void label(const Point& at, const char* text, uint32_t rgba) {
    float x = 0, y = 0;
    if (game::toScreen(at, &x, &y)) drawText(text, x, y, kText, rgba, 1);
}

// The size in pixels of the game's window, asked once a second. ViceHook doesn't tell it.
struct Window {
    float width = 1920, height = 1080;
};

BOOL CALLBACK largestOfOurs(HWND window, LPARAM out) {
    DWORD process = 0;
    GetWindowThreadProcessId(window, &process);
    RECT r{};
    if (process != GetCurrentProcessId() || !IsWindowVisible(window) || !GetClientRect(window, &r)) return TRUE;
    RECT& best = *reinterpret_cast<RECT*>(out);
    if (static_cast<int64_t>(r.right) * r.bottom > static_cast<int64_t>(best.right) * best.bottom) best = r;
    return TRUE;
}

const Window& gameWindow() {
    static Window size;
    static ULONGLONG askedAt = 0;
    const ULONGLONG now = GetTickCount64();
    if (askedAt != 0 && now - askedAt < 1000) return size;
    askedAt = now;
    RECT r{};
    EnumWindows(largestOfOurs, reinterpret_cast<LPARAM>(&r));
    if (r.right > 0 && r.bottom > 0) size = {static_cast<float>(r.right), static_cast<float>(r.bottom)};
    return size;
}

}  // namespace

// Everything here is in pixels, so that it stays small on a large screen.
void drawPanel(const std::vector<panel::Row>& rows, int column) {
    constexpr float kFont = 12, kMargin = 12, kPad = 8, kWidth = 244, kValueAt = 88, kFirstEndsAt = 154;
    constexpr float kRow = 16, kVerdict = 22, kHeading = 22;
    constexpr uint32_t kBack = 0x0C1016C8, kOnVerdict = 0x0C1016FF, kDivider = 0xFFFFFF30, kLabel = 0xC8D0DAFF;
    const Window& window = gameWindow();
    const auto rect = [&](float x, float y, float w, float h, uint32_t rgba) {
        drawRect(x / window.width, y / window.height, w / window.width, h / window.height, rgba);
    };
    const auto text = [&](const std::string& s, float x, float y, uint32_t rgba) {
        drawText(s.c_str(), x / window.width, y / window.height, kFont / window.height, rgba, 0);
    };

    float height = kPad;
    for (const panel::Row& row : rows)
        height += row.kind == panel::Row::Verdict ? kVerdict + 4 : row.kind == panel::Row::Heading ? kHeading : kRow;
    const float edge = kMargin + static_cast<float>(column) * (kWidth + kMargin / 2);
    rect(edge, kMargin, kWidth, height, kBack);

    const float left = edge + kPad, right = edge + kWidth - kPad;
    const auto textUntil = [&](const std::string& s, float x, float y, uint32_t rgba) {
        drawText(s.c_str(), x / window.width, y / window.height, kFont / window.height, rgba, 2);
    };
    float y = kMargin;
    for (const panel::Row& row : rows) {
        switch (row.kind) {
            case panel::Row::Verdict:
                rect(edge, y, kWidth, kVerdict, row.colour);
                text(row.label, left, y + 4, kOnVerdict);
                textUntil("Wait Your Turn", right, y + 4, kOnVerdict);
                y += kVerdict + 4;
                break;
            case panel::Row::Heading:
                rect(left, y + 3, kWidth - 2 * kPad, 1, kDivider);
                text(row.label, left, y + 6, row.colour);
                y += kHeading;
                break;
            case panel::Row::Note:
                text(row.label, left, y, row.colour);
                y += kRow;
                break;
            case panel::Row::Columns:
                text(row.label, left, y, kLabel);
                textUntil(row.value, left + kFirstEndsAt, y, row.colour);
                textUntil(row.second, right, y, row.colour);
                y += kRow;
                break;
            case panel::Row::Pair:
                text(row.label, left, y, kLabel);
                text(row.value, left + kValueAt, y, row.colour);
                y += kRow;
                break;
        }
    }
}

void draw(const guides::Ground& ground, const scene::Settings& settings, const scene::Findings& findings,
          scene::Light light, const game::Junction& junction, bool asRed) {
    char text[96];

    // Faint while the player drives: the area only counts once they have stopped.
    const uint32_t aheadColour = !findings.stopped ? faded(kAhead) : findings.carAhead ? kAheadBlocked : kAhead;
    path(guides::area(ground, 0, settings.aheadRange, settings.laneHalfWidth), kLine, aheadColour);
    std::snprintf(text, sizeof(text), "AheadRange %.0f m, LaneHalfWidth %.1f m", settings.aheadRange,
                  settings.laneHalfWidth);
    label(guides::onRoad(ground, settings.aheadRange, 0), text, aheadColour);
    if (findings.carAhead) {
        const Point car = guides::onRoad(ground, findings.carAheadDistance, 0);
        path(guides::ring(car, 0.8f), kLine, aheadColour);
        std::snprintf(text, sizeof(text), "car ahead %.1f m", findings.carAheadDistance);
        label({car.x, car.y, car.z + 2.0f}, text, aheadColour);
    }

    Point entrance;
    if (!junction.position(&entrance)) return;
    const uint32_t lightColour = colourOf(light);
    path(guides::ring(entrance, 1.5f), kLine, lightColour);
    const Point top = {entrance.x, entrance.y, entrance.z + 3.0f};
    path({entrance, {entrance.x, entrance.y, entrance.z + 1.5f}, top}, kLine, lightColour);
    if (junction.phases() == 0)
        std::snprintf(text, sizeof(text), "junction entrance %d: no traffic lights", junction.entrance());
    else if (junction.secondsLeft() < 0)
        std::snprintf(text, sizeof(text), "junction entrance %d: %s", junction.entrance(), scene::nameOf(light));
    else
        std::snprintf(text, sizeof(text), "junction entrance %d: %s, changes in %.0f s", junction.entrance(),
                      scene::nameOf(light), junction.secondsLeft());
    label(top, text, lightColour);
    if (asRed) label({top.x, top.y, top.z + 0.7f}, "TREATED AS RED", colourOf(scene::Light::Red));
}

void drawCrossing(const game::Crossing& crossing, bool closed) {
    const uint32_t colour = colourOf(closed ? scene::Light::Red : scene::Light::Unknown);
    Point at;
    if (crossing.gate(&at)) {
        path(guides::ring(at, 1.0f), kLine, colour);
        label({at.x, at.y, at.z + 2.0f}, "crossing gate", colour);
    }
    if (crossing.node(&at)) {
        path(guides::ring(at, 2.0f), kLine, colour);
        label({at.x, at.y, at.z + 1.0f}, "crossing road mark", colour);
    }
    if (crossing.bridge(&at)) {
        path(guides::ring(at, 2.0f), kLine, colour);
        label({at.x, at.y, at.z + 1.0f}, "drawbridge road mark", colour);
    }
}

void drawStopSign(const game::StopSign& sign) {
    Point at;
    if (!sign.node(&at)) return;
    const uint32_t colour = colourOf(sign.seen().here ? scene::Light::Red : scene::Light::Unknown);
    path(guides::ring(at, 1.2f), kLine, colour);
    label({at.x, at.y, at.z + 1.0f}, "stop sign road mark", colour);
}

void drawStopMarks(const std::vector<game::StopMarks::Mark>& marks, const game::StopSign& sign) {
    Point mine;
    const bool here = sign.node(&mine) && sign.seen().here;
    for (const game::StopMarks::Mark& mark : marks) {
        const Point at = {mark.at.x, mark.at.y, mark.at.z + 0.1f};
        float x = 0, y = 0;  // each point costs a call to the game, so nothing is drawn of what is out of view
        if (!game::toScreen(at, &x, &y) || x < -0.1f || x > 1.1f || y < -0.1f || y > 1.1f) continue;
        const uint32_t colour = colourOf(here && mine.x == mark.at.x && mine.y == mark.at.y ? scene::Light::Red : scene::Light::Unknown);
        path(guides::ring(at, 1.2f), kLine, colour);
        if (mark.hasDirection) path(guides::arrow(at, mark.dirX, mark.dirY, 5.0f), kLine, colour);
        label({at.x, at.y, at.z + 1.0f}, mark.hasDirection ? "stop mark" : "stop mark, direction unknown", colour);
    }
}

void drawQuiet(const guides::Ground& ground, const scene::Settings& settings, const std::vector<world::Car>& cars,
               const game::Horns& horns) {
    char text[64];
    path(guides::behind(ground, settings.honkRange), kThin, kHorn);
    std::snprintf(text, sizeof(text), "HonkRange %.0f m, %zu quiet", settings.honkRange, horns.count());
    label(guides::onRoad(ground, -settings.honkRange, 0), text, kHorn);
    for (const world::Car& car : cars) {
        if (!horns.isOff(car.id)) continue;
        for (const std::vector<Point>& line : guides::carBox(car.pose)) path(line, kThin, kHorn);
        label({car.pose.x, car.pose.y, car.pose.z + 1.6f}, "quiet", kHorn);
    }
}

void drawMarked(const world::Pose& player) {
    for (const std::vector<Point>& line : guides::carBox(player)) path(line, kThin, kMarked);
    label({player.x, player.y, player.z + 1.8f}, "others must stop for you", kMarked);
}

}  // namespace overlay
