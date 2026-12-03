#include "surface/InputRouter.h"

#include "deck/boards/sp16/Controls.h"
#include "surface/ShellPort.h"

#include <cstdarg>
#include <cstdio>

namespace surface
{
namespace
{
using hal::Control;
using Kind = hal::ControlEvent::Kind;

constexpr std::string_view destinationName(Destination d) noexcept
{
    constexpr std::string_view names[] = {"sceneManager", "setScale", "setSlice", "liveSampling"};
    return names[static_cast<int>(d)];
}

bool isBar(Control c) noexcept { return c >= sp16::Control::Bar1 && c <= sp16::Control::Bar4; }
int barOf(Control c) noexcept { return static_cast<int>(c) - static_cast<int>(sp16::Control::Bar1) + 1; }
} // namespace

InputRouter::InputRouter(domain::Performer& perf, ShellPort& shell)
    : perf_(perf), shell_(shell), pads_(perf, shell), steps_(perf, shell)
{
}

void InputRouter::trace(const char* fmt, ...) const
{
    if (! log)
        return;
    char line[160];
    va_list args;
    va_start(args, fmt);
    std::vsnprintf(line, sizeof line, fmt, args);
    va_end(args);
    log(line);
}

void InputRouter::setOptions(const SurfaceOptions& o)
{
    options_ = o;
    perf_.setFeel(o.feel);
    perf_.setPreCountBars(o.preCountBars);
    perf_.setStripApplyTo(o.stripApplyTo);
    pads_.setModeHoldMs(o.modeHoldMs);
}

void InputRouter::knob(const hal::ControlEvent& e, double nowMs)
{
    if (steps_.heldStep() > 0)
        steps_.knobTurned(); // hold + turn writes a lock (the shell's): the step's release does not toggle
    hal::ControlEvent out = e;
    if (options_.accelerate && e.source == hal::kSourcePanel && ! shift_)
    {
        const int n0 = sp16::indexOf(e.control) - 1;
        const double t = e.timeNs != 0 ? static_cast<double>(e.timeNs) / 1e6 : nowMs;
        const auto turn = accel_.turn(n0, e.value, t);
        out.value = static_cast<std::int16_t>(turn.scaled(EncoderAccel::maxMultiplier(shell_.knobSteps(n0))));
    }
    shell_.forward(out, nowMs);
}

bool InputRouter::chord(const Chord& ch, const hal::ControlEvent& e, double nowMs)
{
    const auto name = sp16::nameOf(e.control);
    const bool padsCaptured = (shell_.captures() & kCapturePads) != 0;
    const int pad = sp16::isPad(e.control) ? sp16::indexOf(e.control) - 1 : -1;
    const auto open = [&](Destination d, bool toggle) {
        if (shell_.showing(d))
        {
            if (toggle)
                shell_.back(); // SHIFT + SCENE again closes it (as a tap on the lit SCENE | PATTERN item, UI-408)
        }
        else
            shell_.open(d);
        trace("SURFACE chord shift+%.*s -> %.*s (%.*s)", static_cast<int>(name.size()), name.data(),
              static_cast<int>(destinationName(d).size()), destinationName(d).data(), static_cast<int>(ch.source.size()),
              ch.source.data());
    };
    switch (ch.action)
    {
    case ChordAction::SceneManager: open(Destination::SceneManager, true); return true;
    case ChordAction::SetScale: open(Destination::SetScale, false); return true;
    case ChordAction::SetSlice: open(Destination::SetSlice, false); return true;
    case ChordAction::LiveSampling: open(Destination::LiveSampling, false); return true;
    case ChordAction::UndoRecordingPass:
    {
        const bool ok = perf_.undoRecordingPass();
        trace("SURFACE chord shift+rec -> undo recording pass %s", ok ? "ok" : "(none)");
        return true;
    }
    case ChordAction::PatternLength:
        steps_.patternKey(true, true);
        trace("SURFACE chord shift+pattern -> length mode %s", steps_.mode() == KeyMode::Length ? "on" : "off");
        return true;
    case ChordAction::ClearTriggers:
        if (padsCaptured)
            return false;
        steps_.padWhilePatternHeld();
        perf_.clearTriggers(perf_.currentScene(), perf_.currentPattern(), pad);
        trace("SURFACE chord pattern+pad%d -> clear triggers", pad + 1);
        return true;
    case ChordAction::Solo:
        if (padsCaptured)
            return false;
        pads_.solo(pad, nowMs);
        trace("SURFACE chord mute+pad%d -> solo", pad + 1);
        return true;
    case ChordAction::MuteOthers:
        if (padsCaptured)
            return false;
        pads_.muteOthers(pad, nowMs);
        trace("SURFACE chord shift+pad%d -> mute others", pad + 1);
        return true;
    case ChordAction::PauseTrack:
        if (padsCaptured)
            return false;
        pads_.pause(pad, e.value, nowMs);
        return true;
    case ChordAction::SafeEject:
        usbStopDownMs_ = nowMs;
        ejected_ = false;
        shell_.forward(e, nowMs);
        return true;
    case ChordAction::Shell: shell_.forward(e, nowMs); return true;
    }
    return false;
}

void InputRouter::setDirectPads(bool on) noexcept
{
    direct_ = on;
    if (! on)
        perf_.setDirectPads(false);
    updateSilence();
}

void InputRouter::updateSilence()
{
    perf_.setPadsSilent(direct_ && (steps_.patternHeld() || (shell_.captures() & kCapturePads) != 0));
}

void InputRouter::handle(const hal::ControlEvent& e, double nowMs)
{
    if (sp16::isPad(e.control))
        perf_.setDirectPads(direct_ && e.source < hal::kSourceMidi); // the fast path played it already
    route(e, nowMs);
    updateSilence(); // PATTERN went down / up, a screen opened that takes the pads
}

void InputRouter::route(const hal::ControlEvent& e, double nowMs)
{
    const bool press = e.kind == Kind::Press, release = e.kind == Kind::Release;
    const auto c = e.control;
    if (c == sp16::Control::Shift && (press || release))
    {
        shift_ = press;
        perf_.setShift(shift_);
        shell_.forward(e, nowMs);
        return;
    }
    if (sp16::isKnob(c) && e.kind == Kind::Turn)
    {
        knob(e, nowMs); // SHIFT + knob: fine adjust (the shell's; never accelerated)
        return;
    }
    const std::uint32_t cap = shell_.captures();
    if (press && ! (sp16::isPad(c) && pads_.latching())) // the mute latch picks pads: no MUTE + pad solo chord
    {
        ChordContext ctx;
        ctx.held = static_cast<std::uint8_t>((shift_ ? kHeldShift : 0) | (steps_.patternHeld() ? kHeldPattern : 0) |
                                             (pads_.muteHeld() ? kHeldMute : 0));
        ctx.mode = pads_.mode();
        ctx.captures = cap;
        if (const auto* ch = findChord(c, ctx); ch != nullptr && chord(*ch, e, nowMs))
            return;
    }
    if (sp16::isPad(c))
    {
        if (press || release) // length mode: a pad held picks the track whose length the keys set (TRACK LENGTH)
            steps_.pad(sp16::indexOf(c) - 1, press);
        if ((cap & kCapturePads) != 0)
        {
            shell_.forward(e, nowMs);
            return;
        }
        if (press || release)
            pads_.pad(sp16::indexOf(c) - 1, e.value, press, nowMs);
        if ((cap & kSharePads) != 0)
            shell_.forward(e, nowMs);
        return; // pressure: no consumer yet
    }
    // A SCENE / PATTERN / length mode owns the step and BAR keys over the screen's capture (StepKeys.h).
    const bool keyMode = steps_.ownsStepKeys();
    if (sp16::isStep(c) && (press || release))
    {
        if (((cap & kCaptureSteps) != 0 && ! keyMode) || ! steps_.stepKey(sp16::indexOf(c), press))
            shell_.forward(e, nowMs);
        return;
    }
    if (isBar(c) && (press || release))
    {
        if ((cap & kCaptureBars) != 0 && ! keyMode)
            shell_.forward(e, nowMs);
        else if (press)
            steps_.barKey(barOf(c), shift_);
        return;
    }
    switch (c)
    {
    case sp16::Control::PadModeTrack:
    case sp16::Control::PadModeMute:
    case sp16::Control::PadModeSlice:
    case sp16::Control::PadModeScale:
        if (press || release)
            pads_.modeKey(c, press, nowMs);
        return;
    case sp16::Control::Scene:
        steps_.sceneKey(press);
        return;
    case sp16::Control::Pattern:
        if (press || release)
            steps_.patternKey(press, false);
        return;
    case sp16::Control::Play:
        if (press)
            perf_.play();
        return;
    case sp16::Control::Stop:
        if (press)
            perf_.stop();
        return;
    case sp16::Control::Rec:
        if ((cap & kCaptureRec) != 0)
            shell_.forward(e, nowMs); // the sampler's REC
        else if (press)
            perf_.toggleRecArm();
        return;
    case sp16::Control::ExtUndo:
    case sp16::Control::ExtRedo:
        if (press)
        {
            const bool undo = c == sp16::Control::ExtUndo;
            const bool ok = undo ? perf_.undo() : perf_.redo();
            trace("EDIT %s %s", undo ? "undo" : "redo", ok ? "ok" : "refused");
        }
        return;
    case sp16::Control::ExtTap:
        if (press)
            perf_.tap(nowMs);
        return;
    case sp16::Control::ExtNudgeDown:
    case sp16::Control::ExtNudgeUp:
        if (press || release)
            perf_.nudge(c == sp16::Control::ExtNudgeUp ? 1 : -1, press);
        return;
    case sp16::Control::ExtErase:
        if (press || release)
            perf_.erase(shell_.selectedTrack(), press);
        return;
    case sp16::Control::StripMode:
        if (press)
        {
            perf_.nextStripMode();
            trace("RIBBON mode %d", perf_.stripMode());
        }
        return;
    case sp16::Control::StripHold:
        if (press)
            perf_.toggleStripHold();
        return;
    case sp16::Control::Strip:
        // Touch = contact at a position, Value = a move, Release = lifted (the position stays the last touched).
        if (e.kind == Kind::Touch || e.kind == Kind::Value || press)
            perf_.strip(e.value, true);
        else if (release)
            perf_.strip(e.value, false);
        return;
    case sp16::Control::MainVolume:
        if (e.kind == Kind::Value)
            perf_.setMainVolume(e.value);
        return;
    case sp16::Control::AfsActive:
    case sp16::Control::AfsDrive:
    case sp16::Control::AfsCutoff:
    case sp16::Control::AfsResonance:
    case sp16::Control::AfsHpCutoff:
        if (analogFilter)
            analogFilter(e);
        return;
    case sp16::Control::UsbStop:
        if (release)
        {
            usbStopDownMs_ = -1;
            ejected_ = false;
        }
        break;
    default: break;
    }
    shell_.forward(e, nowMs);
}

void InputRouter::frame(double nowMs)
{
    pads_.tick(nowMs);
    updateSilence(); // the screen changed without a key (touch)
    if (usbStopDownMs_ >= 0 && ! ejected_ && nowMs - usbStopDownMs_ >= kSafeEjectHoldMs)
    {
        ejected_ = true;
        trace("SURFACE usb.stop held -> safe eject");
        shell_.safeEject();
    }
}
} // namespace surface
