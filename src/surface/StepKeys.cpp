#include "surface/StepKeys.h"

#include "surface/LampRules.h"
#include "surface/ShellPort.h"

#include <algorithm>
#include <array>

namespace surface
{
StepKeys::StepKeys(domain::Performer& perf, ShellPort& shell) noexcept : perf_(perf), shell_(shell) {}

int StepKeys::shownScene() const noexcept
{
    return mode_ == KeyMode::ScenePatterns ? chosenScene_ : perf_.currentScene();
}

int StepKeys::bars() const noexcept
{
    if (mode_ == KeyMode::Off) // step entry: the selected track's own steps (TRACK LENGTH)
        return trackBars(shell_.selectedTrack());
    const int length = perf_.patternLength(perf_.currentScene(), perf_.currentPattern());
    return std::clamp((length + kKeys - 1) / kKeys, 1, kBars);
}

int StepKeys::trackBars(int track) const noexcept
{
    const int length = perf_.trackSteps(perf_.currentScene(), perf_.currentPattern(), track);
    return std::clamp((length + kKeys - 1) / kKeys, 1, kBars);
}

void StepKeys::pad(int track, bool pressed) noexcept
{
    if (pressed && mode_ == KeyMode::Length)
        heldPad_ = track;
    else if (! pressed && track == heldPad_)
        heldPad_ = -1;
}

int StepKeys::shownBar() const
{
    return std::clamp(shell_.shownBar() + 1, 1, bars());
}

void StepKeys::select(int scene, int pattern)
{
    perf_.requestPattern(scene, pattern);
}

void StepKeys::sceneKey(bool pressed)
{
    if (pressed)
        mode_ = mode_ == KeyMode::Scene || mode_ == KeyMode::ScenePatterns ? KeyMode::Off : KeyMode::Scene;
}

void StepKeys::patternKey(bool pressed, bool shift)
{
    if (! pressed)
    {
        if (patternDown_ && patternUsed_)
            mode_ = modeBeforePattern_; // PATTERN + pad was a clear gesture, not a mode change
        patternDown_ = false;
        return;
    }
    patternDown_ = true;
    patternUsed_ = false;
    modeBeforePattern_ = mode_;
    if (shift)
    {
        mode_ = mode_ == KeyMode::Length ? KeyMode::Off : KeyMode::Length;
        lengthGroup_ = 0; // length mode starts in group 1
    }
    else
        mode_ = mode_ == KeyMode::Pattern || mode_ == KeyMode::Length ? KeyMode::Off : KeyMode::Pattern;
}

bool StepKeys::stepKey(int key, bool pressed)
{
    if (key < 1 || key > kKeys)
        return false;
    const int scene = perf_.currentScene(), pattern = perf_.currentPattern();
    switch (mode_)
    {
    case KeyMode::Off:
    {
        // An empty step gets its trigger on the press, so it plays this pass; a set one is cleared on the release,
        // unless hold + turn locked it meanwhile.
        // Inside the selected track's steps (TRACK LENGTH: a track longer than its pattern runs on past its end).
        const int step = (shownBar() - 1) * kKeys + key - 1;
        const bool inside = step < perf_.trackSteps(scene, pattern, shell_.selectedTrack());
        if (pressed)
        {
            heldStep_ = key;
            lockWritten_ = false;
            added_ = inside && perf_.setStepTrigger(scene, pattern, shell_.selectedTrack(), step, true,
                                                    1 + std::clamp(shell_.stepEntry(), 0, 2));
        }
        else if (heldStep_ == key)
        {
            if (inside && ! added_ && ! lockWritten_)
                perf_.setStepTrigger(scene, pattern, shell_.selectedTrack(), step, false);
            heldStep_ = 0;
        }
        return false; // the shell sees the step keys too (hold + turn = a lock)
    }
    case KeyMode::Pattern:
        if (pressed)
            select(scene, key - 1);
        return true;
    case KeyMode::Scene:
        if (pressed)
        {
            chosenScene_ = key - 1; // stage 2: the keys show that scene's patterns
            mode_ = KeyMode::ScenePatterns;
        }
        return true;
    case KeyMode::ScenePatterns:
        if (pressed)
            select(chosenScene_, key - 1);
        return true;
    case KeyMode::Length:
        if (pressed && heldPad_ >= 0) // TRACK LENGTH: in the last bar of the track's length
            perf_.setTrackLength(scene, pattern, heldPad_, (trackBars(heldPad_) - 1) * kKeys + key);
        else if (pressed)
            perf_.setPatternLength(scene, pattern, (bars() - 1) * kKeys + key);
        return true;
    }
    return false;
}

bool StepKeys::barKey(int bar, bool shift)
{
    if (bar < 1 || bar > kGroupBars)
        return false;
    if (mode_ == KeyMode::Length)
    {
        if (shift) // SHIFT + BAR n: bar group n (no length change)
            lengthGroup_ = std::min(bar - 1, kGroups - 1);
        else if (heldPad_ >= 0)
            perf_.setTrackLength(perf_.currentScene(), perf_.currentPattern(), heldPad_,
                                 (lengthGroup_ * kGroupBars + bar) * kKeys);
        else
            perf_.setPatternLength(perf_.currentScene(), perf_.currentPattern(),
                                   (lengthGroup_ * kGroupBars + bar) * kKeys);
    }
    else if (mode_ == KeyMode::Off)
    {
        // SHIFT + BAR n: group n's first bar; BAR n: bar n of the shown bar's group (bars past the length: nothing).
        const int group = shift ? bar - 1 : (shownBar() - 1) / kGroupBars;
        const int target = group * kGroupBars + (shift ? 1 : bar);
        if (group < kGroups && target <= bars())
            shell_.showBar(target - 1);
    }
    return true;
}

void StepKeys::lamps(LampFrame& f, int playStep, double beatPhase, bool playing, long long runStep) const noexcept
{
    const int curScene = perf_.currentScene(), curPattern = perf_.currentPattern();
    const int pendPattern = perf_.pendingPattern();
    const int pendScene = pendPattern >= 0 ? perf_.pendingScene() : -1;
    // Step entry shows the selected track: its own step plays (TRACK LENGTH, the pattern's step mod its length).
    if (mode_ == KeyMode::Off && playStep >= 0)
        playStep = perf_.trackStepAt(curScene, curPattern, shell_.selectedTrack(), runStep >= 0 ? runStep : playStep);
    const int bar = shownBar(), playingBar = playing && playStep >= 0 ? playStep / kKeys + 1 : 0;
    // Every mode: the BAR keys show the pattern length and the position lamps the playing bar (UI-155).
    barLamps(bars(), bar, playingBar, playing, beatPhase, f);
    std::array<SlotState, kKeys> slots {};
    std::array<std::uint32_t, kKeys> rgb {};
    switch (mode_)
    {
    case KeyMode::Length:
        if (heldPad_ >= 0)
            trackLengthLamps(perf_.trackSteps(curScene, curPattern, heldPad_),
                             ledColour(perf_.track(curScene, heldPad_).colour), lengthGroup_, f);
        else
            lengthModeLamps(bars(), lengthGroup_, f);
        return;
    case KeyMode::Scene:
        for (int s = 0; s < kKeys; ++s)
        {
            const auto i = static_cast<std::size_t>(s);
            rgb[i] = ledColour(perf_.sceneColour(s));
            slots[i] = s == curScene                ? SlotState::Current
                       : s == pendScene             ? SlotState::Pending
                       : perf_.sceneHasContent(s) ? SlotState::Recorded
                                                    : SlotState::Empty;
        }
        slotStepLamps(slots, rgb, f);
        return;
    case KeyMode::Pattern:
    case KeyMode::ScenePatterns:
    {
        const int shown = shownScene();
        const auto content = perf_.patternContent(shown);
        for (int q = 0; q < kKeys; ++q)
        {
            const auto i = static_cast<std::size_t>(q);
            rgb[i] = ledColour(perf_.sceneColour(shown));
            slots[i] = shown == curScene && q == curPattern   ? SlotState::Current
                       : shown == pendScene && q == pendPattern ? SlotState::Pending
                       : (content >> q & 1u) != 0               ? SlotState::Recorded
                                                                : SlotState::Empty;
        }
        slotStepLamps(slots, rgb, f);
        return;
    }
    case KeyMode::Off: break;
    }
    // Step entry: the shown bar of the selected track (UI-153), its locked steps, the playing step white.
    const int track = shell_.selectedTrack();
    const int length = perf_.trackSteps(curScene, curPattern, track); // TRACK LENGTH: its own steps
    const int first = (bar - 1) * kKeys;
    std::array<std::uint8_t, kKeys> trig {};
    for (int k = 0; k < kKeys && first + k < length; ++k)
        trig[static_cast<std::size_t>(k)] = static_cast<std::uint8_t>(perf_.stepTrig(curScene, curPattern, track, first + k));
    // The bar's locked steps (up to the track's length): 16 bits from a 128-step mask (freesp16: 8 bars).
    auto locked = core::barBits(perf_.lockedSteps(curScene, curPattern, track), first);
    if (length - first < kKeys)
        locked = static_cast<std::uint16_t>(locked & ((1u << std::max(0, length - first)) - 1));
    const int play = playingBar == bar ? playStep % kKeys + 1 : 0;
    sequenceStepLamps(trig, locked, ledColour(perf_.track(curScene, track).colour), play, f);
}
} // namespace surface
