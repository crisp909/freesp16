// The instrument's fixed dimensions. These are the only literal counts the code base may use (lint-specifics flags
// a bare 16 or 6 used as a track/scene/knob count elsewhere). Manual references: A = v1.60 addendum, BM = v1.00.
#pragma once

#include <bitset>
#include <cstddef>
#include <cstdint>

namespace core
{
inline constexpr int kScenes = 16;            // BM: 16 scenes per project
inline constexpr int kTracks = 16;            // BM: 16 tracks per scene
inline constexpr int kPatterns = 16;          // A: 16 patterns per scene (stock files store 4 PatternData nodes)
inline constexpr int kStepsPerBar = 16;       // a bar: the 16 step keys
inline constexpr int kMaxBars = 8;            // freesp16: up to 8 bars (BM: 4); the BAR keys in groups of 4
inline constexpr int kBarGroupBars = 4;       // the BAR keys: bars 1–4 of a group (SHIFT + BAR n = group n)
inline constexpr int kStepsPerPattern = kStepsPerBar * kMaxBars; // 128 (BM: up to 64 steps)
inline constexpr int kStockSteps = 64;        // what the stock firmware and its .prj hold
inline constexpr int kMaxSlices = 64;         // SET SLICE: up to 64 slices (SLC-001)
inline constexpr int kMinPatternSteps = 4;    // A p.83: minimum pattern length 4 steps
inline constexpr int kKnobs = 6;              // the six parameter encoders under the screen
inline constexpr int kInsertsPerTrack = 2;    // FX1, FX2
inline constexpr int kPads = 16;
inline constexpr int kMidiChannels = 16;
inline constexpr int kMidiNotesPerStep = 4;   // NOTE + NOTE2..4
inline constexpr int kArrangerRows = 999;     // A: arranger rows

inline constexpr double kEngineRate = 44100.0; // the engine's only sample rate (the codec domain)
inline constexpr int kBlockFrames = 64;        // the engine's fixed block (the stock firmware also renders 64)
inline constexpr int kMaxDevicePeriod = 2048;  // frames
inline constexpr int kPpqn = 24;               // MIDI clock ticks per quarter note

// Steps as bits (a pattern's triggers, the steps holding locks): one bit per step, step 0 = bit 0.
using StepMask = std::bitset<kStepsPerPattern>;
// The 16 bits of the bar from step `first` on (bit n = step first + n; steps past the pattern: 0).
inline std::uint16_t barBits(const StepMask& m, int first) noexcept
{
    std::uint16_t bits = 0;
    for (int n = 0; n < kStepsPerBar; ++n)
        if (first + n >= 0 && first + n < kStepsPerPattern && m.test(static_cast<std::size_t>(first + n)))
            bits = static_cast<std::uint16_t>(bits | (1u << n));
    return bits;
}
} // namespace core
