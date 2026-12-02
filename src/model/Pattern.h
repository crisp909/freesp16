// Patterns, step cells and step locks (plan §4.1). A pattern always holds 16 tracks × 64 cells; `length` only limits
// playback. Locks are sparse, one record per locked (step, track, slot), kept sorted.
#pragma once

#include "core/Limits.h"
#include "model/Enums.h"
#include "model/Unknown.h"

#include <array>
#include <cstdint>
#include <tuple>
#include <vector>

namespace model
{
struct StepCell // 4 bytes: 16 × 64 cells × 16 patterns × 16 scenes = 1 MB a project
{
    Trig trig = Trig::Off;
    std::uint8_t velocity = 127; // 1–127
    std::int8_t offset = 0;      // micro timing, 1/24 step units (−23…+23)
    std::uint8_t retrig = 0;     // per-step retrigger count (0 = off)
    bool empty() const noexcept { return trig == Trig::Off; }
    friend bool operator== (const StepCell&, const StepCell&) = default;
};
static_assert(sizeof(StepCell) == 4);

struct StepLock
{
    std::uint8_t step = 0, track = 0;
    LockSlot slot = LockSlot::Volume;
    double value = 0.0; // the locked parameter's value, in its ParamSpec unit (frames stay exact)
    LockChange change = LockChange::Revert;
    friend bool operator== (const StepLock&, const StepLock&) = default;
    // The order locks are kept in: by step, track, slot.
    static bool before(const StepLock& a, const StepLock& b) noexcept
    {
        return std::tuple(a.step, a.track, a.slot) < std::tuple(b.step, b.track, b.slot);
    }
};

using TrackSteps = std::array<StepCell, core::kStepsPerPattern>;

struct Pattern
{
    int length = 16; // 4–64 (A p.83); files may hold 1–64
    std::array<bool, core::kTracks> trackMutes {}, trackSolos {};
    // TRACK LENGTH (freesp16): per track 1–64 steps, 0 = the pattern's length. A track with its own length runs free
    // across the pattern's passes (trackStep); the pattern stays the master clock for changes and chains.
    std::array<int, core::kTracks> trackLength {};
    std::array<TrackSteps, core::kTracks> cells {}; // cells[track][step] (track-major, as the stock StepData)
    std::vector<StepLock> locks {};                 // sorted by (step, track, slot), no duplicates
    Unknown unknown {};
    friend bool operator== (const Pattern&, const Pattern&) = default;

    // Track t's steps: its TRACK LENGTH, else the pattern's length (1–64).
    int trackSteps(int t) const noexcept;
    // The track's step at run step g (pass × length + step from the run's start): a track with its own length runs
    // free across the passes (g mod its length), the others play the pattern's step (g mod the pattern's length).
    int trackStep(int t, long long g) const noexcept
    {
        const long long n = trackSteps(t);
        return static_cast<int>((g % n + n) % n);
    }

    const StepLock* lock(int step, int track, LockSlot slot) const noexcept;
    void setLock(StepLock lock);
    bool clearLock(int step, int track, LockSlot slot);
};
} // namespace model
