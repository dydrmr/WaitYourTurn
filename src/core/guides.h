// The shapes that debug mode draws in the world: the areas the mod looks at, and where it thinks the light is.
// Game-independent, like world.h: points in the world, no drawing.
#pragma once
#include <vector>

#include "world.h"

namespace guides {

struct Point {
    float x = 0, y = 0, z = 0;
};

// Where the player's car stands: its pose, how much the road climbs per metre ahead, and how far down the road is.
struct Ground {
    world::Pose pose;
    float rise = 0;
    float below = 0.4f;
};

// A point on the road, that far ahead of the middle of the player's car (negative: behind) and to the right of it.
Point onRoad(const Ground& ground, float ahead, float right);

// The outline of the area from `from` to `to` metres ahead and `halfWidth` to either side. It is closed (the last point
// is the first) and has a point every 2 m or less, so that the part in view shows when a corner is behind the camera.
std::vector<Point> area(const Ground& ground, float from, float to, float halfWidth);

// The half of a circle on the road that is behind the player's car.
std::vector<Point> behind(const Ground& ground, float radius);

// A ring lying flat.
std::vector<Point> ring(const Point& middle, float radius);

// An arrow lying flat, from a point in a direction (a unit vector), as one line to draw.
std::vector<Point> arrow(const Point& from, float dirX, float dirY, float length);

// A box around a car, as lines to draw: the bottom, the top and the four posts. It has one size for every car.
std::vector<std::vector<Point>> carBox(const world::Pose& car);

}  // namespace guides
