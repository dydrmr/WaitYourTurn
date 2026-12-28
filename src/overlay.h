// What debug mode draws over the game: the areas on the road, the junction entrance and the cars it changes.
#pragma once
#include "core/guides.h"
#include "core/panel.h"
#include "core/scene.h"
#include "vicehook/game.h"

namespace overlay {

// Once a frame, while the player drives. `light` is the real light; `asRed`: it is treated as red all the same.
void draw(const guides::Ground& ground, const scene::Settings& settings, const scene::Findings& findings,
          scene::Light light, const game::Junction& junction, bool asRed);

// The railroad crossing ahead: a ring at its gate and one at the road node the game marks as a crossing.
void drawCrossing(const game::Crossing& crossing, bool closed);

// The road node the game marks for a stop sign: red when it counts for the player.
void drawStopSign(const game::StopSign& sign);

// All stop marks near the player, each with an arrow the way traffic drives there, or a text that this isn't known. The one
// that counts for the player is red. Takes the place of drawStopSign.
void drawStopMarks(const std::vector<game::StopMarks::Mark>& marks, const game::StopSign& sign);

// How far back drivers are quiet, and a box around each car whose horn is off.
void drawQuiet(const guides::Ground& ground, const scene::Settings& settings, const std::vector<world::Car>& cars,
               const game::Horns& horns);

// The panel in the top left corner of the screen, in 12 pixel text whatever the resolution. `column`: 1 is right
// of 0.
void drawPanel(const std::vector<panel::Row>& rows, int column);

// A box around the player's car while other cars have to stop for it.
void drawMarked(const world::Pose& player);

}  // namespace overlay
