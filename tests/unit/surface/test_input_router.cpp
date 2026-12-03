// surface::InputRouter with PadModes, StepKeys, KeyChords and the encoder acceleration, over a real engine and a fake
// shell: what each control does in each mode, what reaches the shell, and the chords of plan §12.3 / A p.89.
// Covers PAD-001/004/006/007, SCN-011/020/021/027, SEQ-040, UI-104, A p.23, p.89.
#include "surface/InputRouter.h"

#include "deck/base/rt/RealtimeContract.h"
#include "deck/boards/sp16/Controls.h"
#include "domain/PadTriggers.h"
#include "edit/CommandBus.h"
#include "edit/Commands.h"
#include "engine/Engine.h"
#include "engine/bridge/EngineBridge.h"
#include "model/Project.h"
#include "params/Params.h"
#include "surface/ShellPort.h"

#include <catch_amalgamated.hpp>

#include <array>
#include <memory>
#include <vector>

using hal::Control;
using Kind = hal::ControlEvent::Kind;
using domain::PadMode;
using surface::Destination;

namespace
{
struct FakeShell final : surface::ShellPort
{
    std::vector<hal::ControlEvent> forwarded;
    std::vector<Destination> opened;
    int backs = 0, ejects = 0, selected = 0;
    std::uint32_t capture = 0;
    long long steps = 0;
    Destination showingNow = Destination::SetSlice;
    bool showingAny = false;
    std::vector<int> hits;

    void forward(const hal::ControlEvent& e, double) override { forwarded.push_back(e); }
    int selectedTrack() const override { return selected; }
    void selectTrack(int t) override { selected = t; }
    int bar = 0;
    int shownBar() const override { return bar; }
    void showBar(int b) override { bar = b; }
    int entry = 0;
    int stepEntry() const override { return entry; }
    void trackHit(int t, double) override { hits.push_back(t); }
    bool showing(Destination d) const override { return showingAny && showingNow == d; }
    void open(Destination d) override
    {
        opened.push_back(d);
        showingAny = true;
        showingNow = d;
    }
    void back() override
    {
        ++backs;
        showingAny = false;
    }
    std::uint32_t captures() const override { return capture; }
    long long knobSteps(int) const override { return steps; }
    void safeEject() override { ++ejects; }
    bool forwardedControl(Control c) const
    {
        for (const auto& e : forwarded)
            if (e.control == c)
                return true;
        return false;
    }
};

void runBlocks(engine::Engine& e, int blocks)
{
    std::vector<std::vector<float>> bufs(engine::Engine::kOutputs, std::vector<float>(engine::kBlockFrames));
    std::array<float*, engine::Engine::kOutputs> out {};
    for (int c = 0; c < engine::Engine::kOutputs; ++c)
        out[static_cast<std::size_t>(c)] = bufs[static_cast<std::size_t>(c)].data();
    for (int k = 0; k < blocks; ++k)
    {
        engine::AudioIO io;
        io.out = out.data();
        io.numOut = engine::Engine::kOutputs;
        io.frames = engine::kBlockFrames;
        base::rt::ScopedRealtimeThread rt;
        e.process(io);
    }
}

struct Rig
{
    std::unique_ptr<engine::Engine> engine = [] {
        auto e = std::make_unique<engine::Engine>();
        e->prepare(engine::EngineConfig {});
        return e;
    }();
    engine::bridge::EngineBridge bridge {*engine};
    edit::CommandBus bus;
    domain::Performer perf {bus, &bridge};
    FakeShell shell;
    surface::InputRouter router {perf, shell};
    double now = 1000.0;

    void ev(Kind k, Control c, int value = 100, std::uint8_t source = hal::kSourceKeyboard)
    {
        hal::ControlEvent e;
        e.kind = k;
        e.control = c;
        e.value = static_cast<std::int16_t>(value);
        e.source = source;
        router.handle(e, now);
    }
    void press(Control c, int v = 100) { ev(Kind::Press, c, v); }
    void release(Control c) { ev(Kind::Release, c, 0); }
    void tap(Control c, int v = 100)
    {
        press(c, v);
        release(c);
    }
    // The On notes the engine applied in one block.
    std::vector<int> playedTracks()
    {
        runBlocks(*engine, 1);
        std::vector<int> out;
        for (const auto& n : engine->router().blockEvents())
            if (n.kind == engine::notes::NoteKind::On && n.source == engine::notes::NoteSource::Pad)
                out.push_back(n.track);
        return out;
    }
    const model::Track& track(int t) const { return bus.project().scenes[0].tracks[static_cast<std::size_t>(t)]; }
};
} // namespace

TEST_CASE("key chords: the first matching row in its context")
{
    using surface::ChordAction;
    using surface::ChordContext;
    const auto find = [](Control c, std::uint8_t held, PadMode m = PadMode::Play, std::uint32_t cap = 0) {
        ChordContext ctx;
        ctx.held = held;
        ctx.mode = m;
        ctx.captures = cap;
        const auto* ch = surface::findChord(c, ctx);
        return ch != nullptr ? static_cast<int>(ch->action) : -1;
    };
    CHECK(find(sp16::Control::Scene, surface::kHeldShift) == int(ChordAction::SceneManager));
    CHECK(find(sp16::Control::Scene, surface::kHeldNone) == -1);
    CHECK(find(sp16::Control::PadModeScale, surface::kHeldShift) == -1); // SHIFT + an unlit SCALE: the mode key
    CHECK(find(sp16::Control::PadModeScale, surface::kHeldShift, PadMode::Scale) == int(ChordAction::SetScale));
    CHECK(find(sp16::Control::PadModeSlice, surface::kHeldShift, PadMode::Slice) == int(ChordAction::SetSlice));
    CHECK(find(sp16::Control::PadModeTrack, surface::kHeldShift) == int(ChordAction::LiveSampling));
    CHECK(find(sp16::Control::Rec, surface::kHeldShift) == int(ChordAction::UndoRecordingPass));
    CHECK(find(sp16::Control::Rec, surface::kHeldShift, PadMode::Play, surface::kCaptureRec) == -1);
    CHECK(find(sp16::Control::Pad3, surface::kHeldShift) == int(ChordAction::PauseTrack));
    CHECK(find(sp16::Control::Pad3, surface::kHeldShift, PadMode::Mute) == int(ChordAction::MuteOthers));
    CHECK(find(sp16::Control::Pad3, surface::kHeldMute) == int(ChordAction::Solo));
    CHECK(find(sp16::Control::Pad3, surface::kHeldMute | surface::kHeldShift) == int(ChordAction::MuteOthers));
    CHECK(find(sp16::Control::Pad3, surface::kHeldPattern) == int(ChordAction::ClearTriggers));
    CHECK(find(sp16::Control::Pad3, surface::kHeldNone) == -1);
    CHECK(find(sp16::Control::Pattern, surface::kHeldShift) == int(ChordAction::PatternLength));
    CHECK(find(sp16::Control::Home, surface::kHeldShift) == int(ChordAction::Shell));
    CHECK(find(sp16::Control::UsbStop, surface::kHeldNone) == int(ChordAction::SafeEject));
    for (const auto& ch : surface::kChords)
        CHECK_FALSE(ch.source.empty()); // every row names its source
}

TEST_CASE("PLAY mode: a pad plays and selects its track; releases always reach the engine")
{
    Rig r;
    r.press(sp16::Control::Pad5, 90);
    CHECK(r.shell.selected == 4);
    CHECK(r.playedTracks() == std::vector<int> {4});
    CHECK(r.shell.hits == std::vector<int> {4});
    r.release(sp16::Control::Pad5);
    CHECK(r.bridge.dropped() == 0);
    CHECK(r.shell.forwarded.empty()); // the pads are the surface's
    runBlocks(*r.engine, 1);
    CHECK(r.engine->router().padState().selected == 4);
}

TEST_CASE("TRACK mode selects and plays; MUTE mode toggles mutes; the lit key turns its mode off (UI-104)")
{
    Rig r;
    r.tap(sp16::Control::PadModeTrack);
    CHECK(r.router.pads().mode() == PadMode::Track);
    r.press(sp16::Control::Pad3);
    CHECK(r.shell.selected == 2);
    CHECK(r.playedTracks() == std::vector<int> {2}); // a fill across the tracks with the strip's REPEAT
    r.release(sp16::Control::Pad3);
    r.tap(sp16::Control::PadModeMute);
    CHECK(r.router.pads().mode() == PadMode::Mute);
    r.tap(sp16::Control::Pad7);
    CHECK(r.track(6).mute);
    r.tap(sp16::Control::Pad7);
    CHECK_FALSE(r.track(6).mute);
    r.press(sp16::Control::Shift);
    r.tap(sp16::Control::Pad2); // SHIFT + pad in MUTE mode: the others
    r.release(sp16::Control::Shift);
    CHECK_FALSE(r.track(1).mute);
    CHECK(r.track(0).mute);
    CHECK(r.track(15).mute);
    r.tap(sp16::Control::PadModeMute);
    CHECK(r.router.pads().mode() == PadMode::Play);
    runBlocks(*r.engine, 1);
    CHECK(r.engine->router().padState().mode == engine::notes::PadMode::Play);
}

TEST_CASE("MUTE held: the pads toggle solos and the release restores the mode the press found")
{
    Rig r;
    r.tap(sp16::Control::PadModeTrack);
    r.press(sp16::Control::PadModeMute);
    CHECK(r.router.pads().muteHeld());
    r.tap(sp16::Control::Pad4);
    CHECK(r.track(3).solo);
    CHECK(r.playedTracks().empty());
    r.release(sp16::Control::PadModeMute);
    CHECK(r.router.pads().mode() == PadMode::Track);
    // MUTE pressed and released alone: a mode key press
    r.tap(sp16::Control::PadModeMute);
    CHECK(r.router.pads().mode() == PadMode::Mute);
}

TEST_CASE("SLICE is refused on a MIDI track and ends when one becomes selected (manual p.49)")
{
    Rig r;
    r.bus.execute(std::make_unique<edit::SetParam>(params::ParamId::TrackType,
                                                   core::Scope::ofTrack(core::SceneIndex {0}, core::TrackIndex {2}), 2.0));
    r.shell.selected = 2;
    r.tap(sp16::Control::PadModeSlice);
    CHECK(r.router.pads().mode() == PadMode::Play);
    r.shell.selected = 0;
    r.tap(sp16::Control::PadModeSlice);
    CHECK(r.router.pads().mode() == PadMode::Slice);
    // The bridge drains live notes before messages: the pad state reaches the engine a block before the pad (the
    // frame tick posts the selection made on the screen long before a hit in practice).
    r.router.frame(r.now);
    runBlocks(*r.engine, 1);
    r.press(sp16::Control::Pad9); // SLICE: the pad plays the selected track, the selection stays
    CHECK(r.shell.selected == 0);
    CHECK(r.playedTracks() == std::vector<int> {0});
    r.release(sp16::Control::Pad9);
    r.shell.selected = 2; // selected on the screen
    r.router.frame(r.now);
    CHECK(r.router.pads().mode() == PadMode::Play);
}

TEST_CASE("PAD MODE SELECT RESPONSE OVER 1sec: a mode key must be held (PAD-007)")
{
    Rig r;
    surface::SurfaceOptions o;
    o.modeHoldMs = 1000;
    r.router.setOptions(o);
    r.press(sp16::Control::PadModeTrack);
    r.now += 500;
    r.router.frame(r.now);
    CHECK(r.router.pads().mode() == PadMode::Play);
    r.release(sp16::Control::PadModeTrack); // too short: nothing
    r.now += 1000;
    r.router.frame(r.now);
    CHECK(r.router.pads().mode() == PadMode::Play);
    r.press(sp16::Control::PadModeTrack);
    r.now += 1000;
    r.router.frame(r.now);
    CHECK(r.router.pads().mode() == PadMode::Track);
    r.release(sp16::Control::PadModeTrack);
}

TEST_CASE("transport keys drive the performer; a screen that takes REC gets it")
{
    Rig r;
    r.tap(sp16::Control::Play);
    CHECK(r.perf.transport() == domain::TransportState::Playing);
    r.tap(sp16::Control::Stop);
    CHECK(r.perf.transport() == domain::TransportState::Stopped);
    r.tap(sp16::Control::Rec);
    CHECK(r.perf.recArmed());
    r.shell.capture = surface::kCaptureRec;
    r.tap(sp16::Control::Rec);
    CHECK(r.perf.recArmed());
    CHECK(r.shell.forwardedControl(sp16::Control::Rec));
    CHECK_FALSE(r.shell.forwardedControl(sp16::Control::Play));
}

TEST_CASE("SHIFT chords open screens; SHIFT + SCENE again closes SCENE MANAGER")
{
    Rig r;
    r.press(sp16::Control::Shift);
    CHECK(r.shell.forwardedControl(sp16::Control::Shift)); // the shell's FINE
    r.tap(sp16::Control::Scene);
    REQUIRE(r.shell.opened.size() == 1);
    CHECK(r.shell.opened[0] == Destination::SceneManager);
    r.tap(sp16::Control::Scene);
    CHECK(r.shell.backs == 1);
    r.tap(sp16::Control::PadModeTrack);
    CHECK(r.shell.opened.back() == Destination::LiveSampling);
    CHECK(r.router.pads().mode() == PadMode::Play); // the chord is not a mode key press
    r.tap(sp16::Control::Home);
    CHECK(r.shell.forwardedControl(sp16::Control::Home)); // SHIFT + HOME: the shell's UTILITY
    r.release(sp16::Control::Shift);
    r.tap(sp16::Control::PadModeScale);
    r.press(sp16::Control::Shift);
    r.tap(sp16::Control::PadModeScale); // SHIFT + lit SCALE
    CHECK(r.shell.opened.back() == Destination::SetScale);
    CHECK(r.router.pads().mode() == PadMode::Scale);
    r.release(sp16::Control::Shift);
    CHECK_FALSE(r.engine->router().padState().shift);
}

TEST_CASE("SHIFT + pad pauses that track: the note goes to the engine with SHIFT held, nothing is selected")
{
    Rig r;
    r.press(sp16::Control::Shift);
    runBlocks(*r.engine, 1);
    CHECK(r.engine->router().padState().shift);
    r.press(sp16::Control::Pad6);
    CHECK(r.shell.selected == 0);
    r.release(sp16::Control::Pad6);
    r.release(sp16::Control::Shift);
}

TEST_CASE("PATTERN mode selects patterns; PATTERN + pad clears a track and keeps the mode (A p.23)")
{
    Rig r;
    r.tap(sp16::Control::Pattern);
    CHECK(r.router.steps().mode() == surface::KeyMode::Pattern);
    r.tap(sp16::Control::Step4);
    runBlocks(*r.engine, 2);
    const auto f = r.engine->uiFeed();
    r.perf.observe(f.playing, f.scene, f.pattern, f.blocks);
    CHECK(r.perf.currentPattern() == 3);
    CHECK(r.shell.forwarded.empty()); // the step keys were PATTERN mode's
    r.tap(sp16::Control::Pattern);
    CHECK(r.router.steps().mode() == surface::KeyMode::Off);

    r.perf.setStepTrigger(0, 3, 5, 0, true);
    REQUIRE(r.perf.stepTrig(0, 3, 5, 0) == 1);
    r.press(sp16::Control::Pattern);
    r.tap(sp16::Control::Pad6);
    r.release(sp16::Control::Pattern);
    CHECK(r.perf.stepTrig(0, 3, 5, 0) == 0);
    CHECK(r.router.steps().mode() == surface::KeyMode::Off); // a clear gesture, not a mode change
    CHECK(r.playedTracks().empty());
}

TEST_CASE("SCENE mode: a scene key shows its patterns, a pattern key commits (SCN-027)")
{
    Rig r;
    r.tap(sp16::Control::Scene);
    CHECK(r.router.steps().mode() == surface::KeyMode::Scene);
    r.tap(sp16::Control::Step3);
    CHECK(r.router.steps().mode() == surface::KeyMode::ScenePatterns);
    CHECK(r.router.steps().shownScene() == 2);
    r.tap(sp16::Control::Step2);
    CHECK(r.perf.pendingScene() == 2);
    CHECK(r.perf.pendingPattern() == 1);
    r.tap(sp16::Control::Scene);
    CHECK(r.router.steps().mode() == surface::KeyMode::Off);
}

TEST_CASE("SHIFT + PATTERN: pattern-length mode on the step and BAR keys (SCN-011)")
{
    Rig r;
    r.press(sp16::Control::Shift);
    r.tap(sp16::Control::Pattern);
    r.release(sp16::Control::Shift);
    CHECK(r.router.steps().mode() == surface::KeyMode::Length);
    r.tap(sp16::Control::Bar2);
    CHECK(r.perf.patternLength(0, 0) == 32);
    r.tap(sp16::Control::Step4); // the last bar of 2: 16 + 4
    CHECK(r.perf.patternLength(0, 0) == 20);
    r.tap(sp16::Control::Pattern);
    CHECK(r.router.steps().mode() == surface::KeyMode::Off);
}

TEST_CASE("bar groups: SHIFT + BAR n chooses bars 1–4 / 5–8, in length mode and in step entry (freesp16)")
{
    Rig r;
    r.press(sp16::Control::Shift);
    r.tap(sp16::Control::Pattern);
    r.tap(sp16::Control::Bar2); // SHIFT + BAR 2: group 2, no length change
    r.release(sp16::Control::Shift);
    CHECK(r.perf.patternLength(0, 0) == 16);
    r.tap(sp16::Control::Bar4); // bar 8
    CHECK(r.perf.patternLength(0, 0) == 128);
    r.tap(sp16::Control::Pattern); // leave
    r.press(sp16::Control::Shift);
    r.tap(sp16::Control::Pattern); // length mode again: group 1
    r.release(sp16::Control::Shift);
    r.tap(sp16::Control::Bar1);
    r.tap(sp16::Control::Step4); // bars 1 + 4 steps: the last bar's steps
    CHECK(r.perf.patternLength(0, 0) == 4);
    r.press(sp16::Control::Shift);
    r.tap(sp16::Control::Bar2);
    r.release(sp16::Control::Shift);
    r.tap(sp16::Control::Bar2); // bar 6
    CHECK(r.perf.patternLength(0, 0) == 96);
    r.tap(sp16::Control::Pattern);
    // Step entry: SHIFT + BAR 2 shows bar 5, BAR 3 then bar 7; a step key toggles there.
    r.press(sp16::Control::Shift);
    r.tap(sp16::Control::Bar2);
    r.release(sp16::Control::Shift);
    CHECK(r.router.steps().shownBar() == 5);
    r.tap(sp16::Control::Bar3);
    CHECK(r.router.steps().shownBar() == 5); // bar 7 is past the 6-bar pattern: unchanged
    r.tap(sp16::Control::Bar2);
    CHECK(r.router.steps().shownBar() == 6);
    r.tap(sp16::Control::Step3);
    CHECK(r.perf.stepTrig(0, 0, 0, 5 * 16 + 2) != 0);
    r.press(sp16::Control::Shift);
    r.tap(sp16::Control::Bar1);
    r.release(sp16::Control::Shift);
    CHECK(r.router.steps().shownBar() == 1);
}

TEST_CASE("length mode with a pad held sets that track's length, 1–64 (TRACK LENGTH)")
{
    Rig r;
    r.press(sp16::Control::Shift);
    r.tap(sp16::Control::Pattern);
    r.release(sp16::Control::Shift);
    REQUIRE(r.router.steps().mode() == surface::KeyMode::Length);
    r.press(sp16::Control::Pad3);
    r.tap(sp16::Control::Bar4);
    CHECK(r.perf.trackSteps(0, 0, 2) == 64);
    CHECK(r.perf.patternLength(0, 0) == 16); // the pattern keeps its length
    r.tap(sp16::Control::Bar1);
    r.tap(sp16::Control::Step3); // the last bar of 1: step 3
    CHECK(r.perf.trackSteps(0, 0, 2) == 3);
    r.release(sp16::Control::Pad3);
    r.tap(sp16::Control::Step8); // no pad: the pattern's length again
    CHECK(r.perf.patternLength(0, 0) == 8);
    CHECK(r.perf.trackSteps(0, 0, 2) == 3);
    CHECK(r.perf.trackSteps(0, 0, 0) == 8); // a track without its own follows the pattern
    r.tap(sp16::Control::Pattern);
    // Step entry on the 3-step track: only its bar, 3 steps.
    r.shell.selected = 2;
    r.tap(sp16::Control::Step2);
    CHECK(r.perf.stepTrig(0, 0, 2, 1) == 1);
}

TEST_CASE("step entry: a press sets an empty step, a release clears a set one unless hold + turn locked it")
{
    Rig r;
    r.shell.selected = 2;
    r.press(sp16::Control::Step5);
    CHECK(r.perf.stepTrig(0, 0, 2, 4) == 1); // on the press: it plays this pass
    r.release(sp16::Control::Step5);
    CHECK(r.perf.stepTrig(0, 0, 2, 4) == 1);
    CHECK(r.shell.forwardedControl(sp16::Control::Step5)); // the shell sees it too (UID-166)
    r.press(sp16::Control::Step5);
    r.ev(Kind::Turn, sp16::Control::Knob1, 1);
    r.release(sp16::Control::Step5);
    CHECK(r.perf.stepTrig(0, 0, 2, 4) == 1); // hold + turn: a lock, the trigger stays
    r.tap(sp16::Control::Step5);
    CHECK(r.perf.stepTrig(0, 0, 2, 4) == 0);
    r.shell.entry = 1; // TRIGGER TYPE HALF
    r.tap(sp16::Control::Step6);
    CHECK(r.perf.stepTrig(0, 0, 2, 5) == 2);
    r.shell.capture = surface::kCaptureSteps;
    r.tap(sp16::Control::Step7);
    CHECK(r.perf.stepTrig(0, 0, 2, 6) == 0);
    r.shell.capture = 0;
    r.tap(sp16::Control::Step16); // beyond the shown bar's length: nothing
    r.tap(sp16::Control::Bar2);   // the pattern has one bar: the shown bar stays 1
    CHECK(r.router.steps().shownBar() == 1);
}

TEST_CASE("step keys: PATTERN mode wins over a screen that takes them; the BAR keys set the shell's bar")
{
    Rig r;
    r.shell.capture = surface::kCaptureSteps | surface::kCaptureBars; // SEQUENCE
    r.perf.setStepTrigger(0, 4, 0, 0, true);
    r.tap(sp16::Control::Pattern);
    r.tap(sp16::Control::Step5);
    CHECK(r.perf.pendingPattern() == 4);
    CHECK_FALSE(r.shell.forwardedControl(sp16::Control::Step5));
    r.tap(sp16::Control::Pattern);
    r.tap(sp16::Control::Step6); // mode off: the screen's again
    CHECK(r.shell.forwardedControl(sp16::Control::Step6));
    r.shell.capture = 0;
    r.perf.setPatternLength(0, 0, 32);
    r.tap(sp16::Control::Bar2);
    CHECK(r.shell.bar == 1);
    r.tap(sp16::Control::Step3); // bar 2, step 3
    CHECK(r.perf.stepTrig(0, 0, 0, 18) == 1);
}

TEST_CASE("encoders: the panel's fast turns accelerate, capped by the column; other sources never")
{
    Rig r;
    r.shell.steps = 1000;
    int total = 0;
    for (int i = 0; i < 40; ++i)
    {
        hal::ControlEvent e;
        e.kind = Kind::Turn;
        e.control = sp16::Control::Knob2;
        e.value = 1;
        e.source = hal::kSourcePanel;
        e.timeNs = static_cast<std::int64_t>(i) * 10'000'000; // 10 ms per detent
        r.router.handle(e, r.now);
        total += r.shell.forwarded.back().value;
    }
    CHECK(total > 40);
    r.shell.forwarded.clear();
    for (int i = 0; i < 40; ++i)
        r.ev(Kind::Turn, sp16::Control::Knob2, 1, hal::kSourceKeyboard);
    for (const auto& e : r.shell.forwarded)
        CHECK(e.value == 1);
    r.shell.steps = 0; // an enum column
    r.shell.forwarded.clear();
    for (int i = 0; i < 40; ++i)
    {
        hal::ControlEvent e;
        e.kind = Kind::Turn;
        e.control = sp16::Control::Knob3;
        e.value = 1;
        e.source = hal::kSourcePanel;
        e.timeNs = static_cast<std::int64_t>(i) * 10'000'000;
        r.router.handle(e, r.now);
    }
    for (const auto& e : r.shell.forwarded)
        CHECK(e.value == 1);
}

TEST_CASE("USB STOP held 2 s asks for the safe eject once; the other keys go to the shell")
{
    Rig r;
    r.press(sp16::Control::UsbStop);
    r.now += 1000;
    r.router.frame(r.now);
    CHECK(r.shell.ejects == 0);
    r.now += 1000;
    r.router.frame(r.now);
    r.router.frame(r.now + 500);
    CHECK(r.shell.ejects == 1);
    r.release(sp16::Control::UsbStop);
    r.tap(sp16::Control::Back);
    r.tap(sp16::Control::SelectorPush);
    CHECK(r.shell.forwardedControl(sp16::Control::Back));
    CHECK(r.shell.forwardedControl(sp16::Control::SelectorPush));
}

TEST_CASE("ext keys: undo / redo, TAP, NUDGE")
{
    Rig r;
    r.perf.toggleMute(0, 0);
    r.tap(sp16::Control::ExtUndo);
    CHECK_FALSE(r.track(0).mute);
    r.tap(sp16::Control::ExtRedo);
    CHECK(r.track(0).mute);
    r.tap(sp16::Control::ExtTap);
    r.now += 600;
    r.tap(sp16::Control::ExtTap);
    CHECK(r.bus.project().settings.tempo == Catch::Approx(100.0));
    r.press(sp16::Control::ExtNudgeUp);
    CHECK(r.perf.nudging() == 1);
    r.release(sp16::Control::ExtNudgeUp);
    CHECK(r.perf.nudging() == 0);
}

TEST_CASE("direct pads: the fast path sounds the pad, the surface only selects; PATTERN held or a capturing screen "
          "silence the engine's pads")
{
    Rig r;
    domain::PadTriggers triggers(r.bridge);
    r.router.setDirectPads(true);
    // A panel pad: the reader thread's hit first, then the event through the UI loop.
    const auto pad = [&](int n, bool down) {
        if (down)
            triggers.padHit(n - 1, 100, 0);
        else
            triggers.padRelease(n - 1, 0);
        r.ev(down ? Kind::Press : Kind::Release, sp16::pad(n), down ? 100 : 0, hal::kSourcePanel);
    };
    pad(5, true);
    CHECK(r.playedTracks() == std::vector<int> {4}); // once: the surface posted nothing of its own
    CHECK(r.shell.selected == 4);
    CHECK(r.shell.hits == std::vector<int> {4}); // the HOME flash still comes from the surface
    pad(5, false);
    CHECK(r.playedTracks().empty());

    r.press(sp16::Control::Pattern);
    runBlocks(*r.engine, 1); // the silence reaches the engine before the next pad
    CHECK(r.perf.padsSilent());
    CHECK(r.perf.padMode() == PadMode::Play);
    pad(2, true);
    CHECK(r.playedTracks().empty());
    pad(2, false);
    r.release(sp16::Control::Pattern);
    CHECK_FALSE(r.perf.padsSilent());

    r.shell.capture = surface::kCapturePads;
    r.router.frame(r.now);
    runBlocks(*r.engine, 1);
    pad(3, true);
    CHECK(r.playedTracks().empty());
    CHECK(r.shell.forwardedControl(sp16::Control::Pad3)); // the screen's
    pad(3, false);
    r.shell.capture = 0;
    r.router.frame(r.now);
    runBlocks(*r.engine, 1);

    // A MIDI controller's pad never takes the fast path: the surface posts its note.
    r.ev(Kind::Press, sp16::Control::Pad7, 100, hal::kSourceMidi);
    CHECK(r.playedTracks() == std::vector<int> {6});
    r.ev(Kind::Release, sp16::Control::Pad7, 0, hal::kSourceMidi);

    r.router.setDirectPads(false);
    r.press(sp16::Control::Pad8);
    CHECK(r.playedTracks() == std::vector<int> {7});
    r.release(sp16::Control::Pad8);
}

TEST_CASE("touch strip: MODE cycles and cancels HOLD, the strip reaches the engine's ribbon, HOLD keeps the LEDs "
          "(RIB-001/005/006)")
{
    Rig r;
    const auto strip = [&](Kind k, int position) { r.ev(k, sp16::Control::Strip, position, hal::kSourceKeyboard); };
    strip(Kind::Touch, 100);
    runBlocks(*r.engine, 1);
    CHECK(r.engine->ribbon().contact());
    CHECK(r.engine->ribbon().position() == 100);
    CHECK(r.perf.stripLeds() == r.engine->ribbon().ledMask()); // the lamps and the engine agree
    CHECK(r.perf.stripLeds() == 0x7F);                          // PITCH: up to the touched segment
    strip(Kind::Value, 20);
    strip(Kind::Release, 0);
    runBlocks(*r.engine, 1);
    CHECK_FALSE(r.engine->ribbon().contact());
    CHECK(r.perf.stripPosition() == -1); // no HOLD: springs back, LEDs off
    CHECK(r.perf.stripLeds() == 0);

    r.tap(sp16::Control::StripHold);
    strip(Kind::Touch, 40);
    strip(Kind::Release, 0);
    runBlocks(*r.engine, 1);
    CHECK(r.engine->ribbon().hold());
    CHECK(r.perf.stripPosition() == 40); // HOLD keeps the value
    CHECK(r.perf.stripLeds() == r.engine->ribbon().ledMask());

    r.tap(sp16::Control::StripMode);
    runBlocks(*r.engine, 1);
    CHECK(r.perf.stripMode() == 1);
    CHECK(r.engine->ribbon().mode() == engine::mod::RibbonMode::Repeat);
    CHECK_FALSE(r.perf.stripHold()); // MODE cancels HOLD
    CHECK_FALSE(r.engine->ribbon().hold());
    for (int k = 0; k < 3; ++k)
        r.tap(sp16::Control::StripMode);
    CHECK(r.perf.stripMode() == 0); // USER2 → PITCH

    surface::LampFrame f {};
    strip(Kind::Touch, 127);
    r.router.lamps(f, surface::LampFeed {}, r.now);
    CHECK(f[sp16::Control::StripModePitch].mode == surface::LampMode::On);
    CHECK(f[sp16::Control::StripModeRepeat].mode == surface::LampMode::Off);
    CHECK(f[sp16::Control::StripLed8].mode == surface::LampMode::On);
    strip(Kind::Release, 0);
    CHECK(r.shell.forwarded.empty()); // the strip is the surface's

    r.ev(Kind::Value, sp16::Control::MainVolume, 700);
    r.ev(Kind::Value, sp16::Control::MainVolume, 2000); // clamped
    CHECK(r.bridge.dropped() == 0);
    CHECK_FALSE(r.shell.forwardedControl(sp16::Control::MainVolume));
}

TEST_CASE("analog filter: ACTIVE and the pots go to the app's handler, not the shell; the lamps follow the feed")
{
    Rig r;
    std::vector<hal::ControlEvent> seen;
    r.router.analogFilter = [&seen](const hal::ControlEvent& e) { seen.push_back(e); };
    r.tap(sp16::Control::AfsActive);
    r.ev(Kind::Value, sp16::Control::AfsDrive, 512);
    r.ev(Kind::Value, sp16::Control::AfsHpCutoff, 40);
    REQUIRE(seen.size() == 4); // ACTIVE press + release, DRIVE, HP CUTOFF
    CHECK(seen[0].control == sp16::Control::AfsActive);
    CHECK(seen[0].kind == Kind::Press);
    CHECK(seen[2].control == sp16::Control::AfsDrive);
    CHECK(seen[2].value == 512);
    CHECK_FALSE(r.shell.forwardedControl(sp16::Control::AfsActive));
    CHECK_FALSE(r.shell.forwardedControl(sp16::Control::AfsDrive));

    surface::LampFrame f {};
    r.router.lamps(f, surface::LampFeed {}, r.now);
    CHECK(f[sp16::Control::AfsActive].mode == surface::LampMode::Off);
    CHECK(f[sp16::Control::AfsOver].mode == surface::LampMode::Off);
    surface::LampFeed feed;
    feed.afsActive = true;
    feed.afsOver = true;
    r.router.lamps(f, feed, r.now);
    CHECK(f[sp16::Control::AfsActive].mode == surface::LampMode::On);
    CHECK(f[sp16::Control::AfsOver].mode == surface::LampMode::On);
}

TEST_CASE("mute latch: MUTE + TRACK picks pads without sound or solo; stopped, the release mutes at once", "[latch]")
{
    Rig r;
    r.press(sp16::Control::PadModeMute);
    r.press(sp16::Control::PadModeTrack);
    CHECK(r.router.pads().latching());
    CHECK(r.engine->router().padState().mode == engine::notes::PadMode::Play); // posted at the next drain
    r.tap(sp16::Control::Pad3);
    r.tap(sp16::Control::Pad5);
    r.tap(sp16::Control::Pad5); // a tap again drops the pad
    CHECK(r.router.pads().latchPicked() == (1u << 2));
    CHECK(r.playedTracks().empty());
    CHECK_FALSE(r.track(2).solo); // not the MUTE + pad solo chord
    CHECK_FALSE(r.track(2).mute);
    // Lamps: MUTE and TRACK blink fast, the picked pad blinks fast.
    surface::LampFrame f;
    r.router.lamps(f, {}, r.now);
    CHECK(f[sp16::Control::PadModeMute].mode == surface::LampMode::BlinkFast);
    CHECK(f[sp16::Control::PadModeTrack].mode == surface::LampMode::BlinkFast);
    CHECK(f[sp16::Control::Pad3].mode == surface::LampMode::BlinkFast);
    r.release(sp16::Control::PadModeTrack);
    CHECK(r.router.pads().latching()); // MUTE still held
    r.release(sp16::Control::PadModeMute);
    CHECK_FALSE(r.router.pads().latching());
    CHECK(r.track(2).mute); // stopped: at once
    CHECK(r.router.pads().mode() == PadMode::Play); // the gesture is no mode change
}

TEST_CASE("mute latch: MUTE released first ends the gesture with TRACK; playing, the picked tracks are armed",
          "[latch]")
{
    Rig r;
    r.perf.play();
    runBlocks(*r.engine, 20);
    r.press(sp16::Control::PadModeMute);
    r.press(sp16::Control::PadModeTrack);
    r.tap(sp16::Control::Pad8);
    r.release(sp16::Control::PadModeMute);
    CHECK(r.router.pads().latching());
    r.tap(sp16::Control::Pad9); // still picking while TRACK is held
    r.release(sp16::Control::PadModeTrack);
    CHECK_FALSE(r.router.pads().latching());
    CHECK(r.perf.armedToMute() == ((1u << 7) | (1u << 8)));
    CHECK_FALSE(r.track(7).mute); // waits for the pass end
    surface::LampFrame f;
    r.router.lamps(f, {}, r.now);
    CHECK(f[sp16::Control::Pad8].mode == surface::LampMode::BlinkSlow);
    CHECK(f[sp16::Control::Pad1].mode != surface::LampMode::BlinkSlow);
    // A new gesture starts from the armed set: tapping pad 8 drops it.
    r.press(sp16::Control::PadModeMute);
    r.press(sp16::Control::PadModeTrack);
    CHECK(r.router.pads().latchPicked() == ((1u << 7) | (1u << 8)));
    r.tap(sp16::Control::Pad8);
    r.release(sp16::Control::PadModeTrack);
    r.release(sp16::Control::PadModeMute);
    CHECK(r.perf.armedToMute() == (1u << 8));
}
