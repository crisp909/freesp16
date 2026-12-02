// The SEQUENCE screen's pattern data (view "sequence"): the selected track's cells of the current scene / pattern and
// the playing step. The domain layer keeps it current (v1 read m2::Session::patternLength / cell and the playhead
// feed). Null: an empty 16-step pattern, nothing playing.
#pragma once

#include "gui/widgets/StepGrid.h"

#include "core/Limits.h"

#include <array>

namespace gui::screens
{
struct SequenceView
{
    int length = kStepsPerBar;                                 // the selected track's steps (TRACK LENGTH, 1–64)
    int patternLength = kStepsPerBar;                          // the pattern's length (4–64)
    int trackLength = 0;                                       // the track's own TRACK LENGTH, 0 = the pattern's
    std::array<StepCellView, core::kStepsPerPattern> cells {}; // the selected track's steps (0-based)
    int playStep = 0;                                          // the track's step 1–64 while this pattern plays, 0 = none
    float playFraction = 0;                                    // position inside the playing step 0–1
};
} // namespace gui::screens
