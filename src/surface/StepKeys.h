// The step keys, the BAR keys and the SCENE / PATTERN keys (plan §12.3; ported in behaviour from v1
// ui/input/scenes/ScenePatternKeys and ui/input/steps/StepController, spec SCN-011/020…027, SEQ-040, UI-153…155):
//
//   PATTERN          toggles PATTERN mode: the step keys show the current scene's 16 patterns in the scene colour
//                    (content dim, empty off, current full, pending blinking 2 Hz, SCN-022); a key selects that
//                    pattern — queued to PATTERN QUANTIZE while playing (SCN-020), the current one again cancels
//                    (SCN-021). PATTERN held + a pad clears that track's triggers (A p.23, a KeyChords row): the
//                    release then restores the mode the press found.
//   SCENE            toggles SCENE mode: the keys show the 16 scenes; a scene key shows that scene's patterns, a
//                    pattern key commits scene + pattern; leaving without one sends nothing (SCN-027).
//   SHIFT + PATTERN  pattern-length mode (A p.89): BAR key n = n bars of the bar group; step key k = (bars − 1) × 16
//                    + k in the last bar of the current length, 4–128 (SCN-011; manual A p.83); PATTERN leaves. With a
//                    pad held (TRACK LENGTH) the keys set that track's length instead, 1–128, and show it: the BAR
//                    keys its bars, the step keys of its last bar lit up to its last step in the track's colour.
//   bar groups       (freesp16: patterns up to 8 bars) the four BAR keys work in groups of four bars: group 1 = bars
//                    1–4, group 2 = bars 5–8. SHIFT + BAR n chooses group n, BAR n is bar n of the group. In step
//                    entry the group is the shown bar's (SHIFT + BAR 2 shows bar 5); length mode starts in group 1
//                    (a plain BAR key there makes a long pattern shorter: SHIFT + BAR 2 first).
//   step entry       no mode on and the screen does not take the step keys: a short press of step key n toggles a
//                    trigger of the selected track on step (bar × 16 + n) of the current pattern (SEQ-040). Holding the
//                    key and turning a knob writes a lock instead (the shell's UID-166); its release then does not
//                    toggle. The BAR keys choose the bar the step keys show (the shell's: ShellPort::shownBar).
//   precedence       a SCENE / PATTERN / length mode owns the step and BAR keys even on a screen that takes them
//                    (SEQUENCE): the keys change patterns everywhere, as their lamps show.
//
// Message thread.
#pragma once

#include "core/Limits.h"
#include "domain/Performer.h"

#include <cstdint>

namespace surface
{
class ShellPort;
struct LampFrame;

enum class KeyMode : std::uint8_t { Off, Pattern, Scene, ScenePatterns, Length };

class StepKeys
{
public:
    static constexpr int kKeys = core::kPads; // step keys
    static constexpr int kBars = core::kMaxBars, kGroupBars = core::kBarGroupBars, kGroups = kBars / kGroupBars;

    StepKeys(domain::Performer& perf, ShellPort& shell) noexcept;

    void sceneKey(bool pressed);
    void patternKey(bool pressed, bool shift);
    void padWhilePatternHeld() noexcept { patternUsed_ = true; }
    // A pad press / release (track 0–15): held in length mode, the keys set that track's length.
    void pad(int track, bool pressed) noexcept;
    // A step key (1–16) press / release; true = the surface took it (a mode is on: nothing else may act on it).
    bool stepKey(int key, bool pressed);
    // A BAR key (1–4) press, SHIFT held or not; true = taken.
    bool barKey(int bar, bool shift = false);
    void knobTurned() noexcept { lockWritten_ = heldStep_ > 0; }

    KeyMode mode() const noexcept { return mode_; }
    bool ownsStepKeys() const noexcept { return mode_ != KeyMode::Off; }
    bool patternHeld() const noexcept { return patternDown_; }
    int heldStep() const noexcept { return heldStep_; }
    int shownBar() const; // 1–8, inside the length
    int shownScene() const noexcept;

    // The step, SCENE / PATTERN and BAR key lamps (playStep: 0-based step of the current pattern, −1 = not playing).
    // runStep: the run step (TRACK LENGTH's free-running tracks), −1 = the pattern's step.
    void lamps(LampFrame&, int playStep, double beatPhase, bool playing, long long runStep = -1) const noexcept;

private:
    void select(int scene, int pattern);
    int bars() const noexcept;      // the pattern's bars (length mode) or the selected track's (step entry)
    int trackBars(int track) const noexcept;

    domain::Performer& perf_;
    ShellPort& shell_;
    KeyMode mode_ = KeyMode::Off;
    KeyMode modeBeforePattern_ = KeyMode::Off;
    int chosenScene_ = 0;
    bool patternDown_ = false, patternUsed_ = false;
    int heldStep_ = 0; // step entry: the key held (1–16), 0 = none
    int heldPad_ = -1; // length mode: the pad held (track 0–15), −1 = none
    int lengthGroup_ = 0; // length mode: the BAR keys' bar group (0 = bars 1–4)
    bool lockWritten_ = false, added_ = false; // added_: the held key's press set its trigger
};
} // namespace surface
