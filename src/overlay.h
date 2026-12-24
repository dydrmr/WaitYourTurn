// What debug mode draws over the game: the areas on the road, the junction entrance and the cars it changes.
#pragma once
#include "core/guides.h"
#include "core/scene.h"
#include "vicehook/game.h"

namespace overlay {

// Once a frame, while the player drives. `light` is the real light; `asRed`: it is treated as red all the same.
void draw(const guides::Ground& ground, const scene::Settings& settings, const scene::Findings& findings,
          scene::Light light, const game::Junction& junction, bool asRed);

// How far back drivers are quiet, and a box around each car whose horn is off.
void drawQuiet(const guides::Ground& ground, const scene::Settings& settings, const std::vector<world::Car>& cars,
               const game::Horns& horns);

// A box around the player's car while other cars have to stop for it.
void drawMarked(const world::Pose& player);

}  // namespace overlay
