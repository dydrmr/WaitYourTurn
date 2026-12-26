#include "guides.h"

#include <algorithm>
#include <cmath>

namespace guides {
namespace {

constexpr float kStep = 2.0f;
constexpr float kPi = 3.14159265f;

}  // namespace

Point onRoad(const Ground& g, float ahead, float right) {
    return {g.pose.x + g.pose.forwardX * ahead + g.pose.forwardY * right,
            g.pose.y + g.pose.forwardY * ahead - g.pose.forwardX * right, g.pose.z - g.below + g.rise * ahead};
}

std::vector<Point> area(const Ground& ground, float from, float to, float halfWidth) {
    const float corners[5][2] = {{from, -halfWidth}, {to, -halfWidth}, {to, halfWidth}, {from, halfWidth}, {from, -halfWidth}};
    std::vector<Point> points = {onRoad(ground, from, -halfWidth)};
    for (int side = 0; side < 4; ++side) {
        const float* a = corners[side];
        const float* b = corners[side + 1];
        const float length = std::fabs(b[0] - a[0]) + std::fabs(b[1] - a[1]);
        const int steps = std::max(1, static_cast<int>(std::ceil(length / kStep)));
        for (int i = 1; i <= steps; ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(steps);
            points.push_back(onRoad(ground, a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t));
        }
    }
    return points;
}

std::vector<Point> behind(const Ground& ground, float radius) {
    constexpr int kSteps = 40;
    std::vector<Point> points;
    for (int i = 0; i <= kSteps; ++i) {
        const float angle = kPi * static_cast<float>(i) / kSteps;
        points.push_back(onRoad(ground, -std::sin(angle) * radius, std::cos(angle) * radius));
    }
    return points;
}

std::vector<Point> ring(const Point& middle, float radius) {
    std::vector<Point> points;
    for (int i = 0; i <= 12; ++i) {
        const float angle = static_cast<float>(i % 12) * 2 * kPi / 12;
        points.push_back({middle.x + std::cos(angle) * radius, middle.y + std::sin(angle) * radius, middle.z});
    }
    return points;
}

std::vector<Point> arrow(const Point& from, float dirX, float dirY, float length) {
    constexpr float kHead = 1.4f;
    const Point tip = {from.x + dirX * length, from.y + dirY * length, from.z};
    const auto wing = [&](float side) {
        return Point{tip.x - (dirX + dirY * side * 0.7f) * kHead, tip.y - (dirY - dirX * side * 0.7f) * kHead, tip.z};
    };
    return {from, tip, wing(-1), tip, wing(1)};
}

std::vector<std::vector<Point>> carBox(const world::Pose& car) {
    constexpr float kHalfLength = 2.4f, kHalfWidth = 1.0f, kUp = 1.1f;
    Ground bottom;
    bottom.pose = car;
    Ground top = bottom;
    top.below = -kUp;
    const float corners[5][2] = {{kHalfLength, -kHalfWidth}, {kHalfLength, kHalfWidth}, {-kHalfLength, kHalfWidth},
                                 {-kHalfLength, -kHalfWidth}, {kHalfLength, -kHalfWidth}};
    std::vector<std::vector<Point>> lines(2);
    for (int i = 0; i < 5; ++i) {
        const Point low = onRoad(bottom, corners[i][0], corners[i][1]), high = onRoad(top, corners[i][0], corners[i][1]);
        lines[0].push_back(low);
        lines[1].push_back(high);
        if (i < 4) lines.push_back({low, high});
    }
    return lines;
}

}  // namespace guides
