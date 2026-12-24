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

}  // namespace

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
