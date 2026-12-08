// The tunes of the celebrations, timed to their pictures. All of them are our
// own: no melody or sound here comes from a game or a record.
// Pure C++, no Arduino dependencies, so it can be unit-tested on the host.
#pragma once

#include "celebrate.h"
#include "synth.h"

namespace celebrate {

// Game, day start: footsteps, a jump, a short bright tune.
// Game, goal: a drop, the minutes and steps ticking up, three stars, a winner's tune.
// Garden, day start: birds, the seed landing, two soft bells.
// Garden, goal: a harp rising while the flower grows, bells as it opens, birds.
synth::Tune tune(Theme theme, Moment moment);

// How long the celebration stays on screen; its tune ends within it.
float showSeconds(Theme theme, Moment moment);

}  // namespace celebrate
