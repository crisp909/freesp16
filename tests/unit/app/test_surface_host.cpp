// The physical UI in the application: GuiHost::control → app::SurfaceHost → surface::InputRouter, with the real GUI
// shell and its screens. The chords open the real screens (with their breadcrumb parent), the capture masks hand the
// screens their keys, and the status row follows REC and the MUTE key.
#include "app/GuiHost.h"
#include "app/SurfaceHost.h"

#include "deck/boards/sp16/Controls.h"
#include "edit/CommandBus.h"
#include "gui/core/Shell.h"
#include "model/Project.h"

#include <catch_amalgamated.hpp>

using hal::Control;
using Kind = hal::ControlEvent::Kind;

namespace
{
struct Rig
{
    edit::CommandBus bus;
    app::GuiHost gui {bus, nullptr, ""};
    double now = 1000.0;
    void ev(Kind k, Control c, int v = 100)
    {
        hal::ControlEvent e;
        e.kind = k;
        e.control = c;
        e.value = static_cast<std::int16_t>(v);
        e.source = hal::kSourceKeyboard;
        gui.control(e, now);
        now += 10;
    }
    void tap(Control c)
    {
        ev(Kind::Press, c);
        ev(Kind::Release, c, 0);
    }
    void shiftTap(Control c)
    {
        ev(Kind::Press, sp16::Control::Shift);
        tap(c);
        ev(Kind::Release, sp16::Control::Shift, 0);
    }
    std::string_view screen() { return gui.shell().current().id; }
    bool frame() { return gui.surface().frame(now, nullptr); }
};
} // namespace

TEST_CASE("surface in the app: chords open the screens, BACK returns to their parent")
{
    Rig r;
    r.frame();
    CHECK(r.screen() == "home");
    r.shiftTap(sp16::Control::Scene);
    CHECK(r.screen() == "sceneManager");
    r.shiftTap(sp16::Control::Scene);
    CHECK(r.screen() == "home");
    r.shiftTap(sp16::Control::PadModeTrack);
    CHECK(r.screen() == "sampling.live");
    r.tap(sp16::Control::Back);
    CHECK(r.screen() == "track.menu");
    r.tap(sp16::Control::Home);
    r.tap(sp16::Control::PadModeScale);
    r.shiftTap(sp16::Control::PadModeScale);
    CHECK(r.screen() == "track.playback.setScale");
    r.tap(sp16::Control::Back);
    CHECK(r.screen() == "track.playback");
}

TEST_CASE("surface in the app: pads select and mute, REC and the MUTE key reach the status row")
{
    Rig r;
    r.tap(sp16::Control::Pad4);
    CHECK(r.gui.shell().state().selectedTrack == 4);
    r.tap(sp16::Control::PadModeMute);
    r.tap(sp16::Control::Pad2);
    CHECK(r.bus.project().scenes[0].tracks[1].mute);
    CHECK(r.frame()); // input since the last frame: GuiHost draws
    CHECK_FALSE(r.frame());
    CHECK(r.gui.shell().state().padMuteView == gui::UiState::PadMuteView::Mute);
    r.tap(sp16::Control::Rec);
    r.frame();
    CHECK(r.gui.shell().state().recArmed);
}

TEST_CASE("surface in the app: UTILITY's MUTE LED BRIGHTNESS lights a muted pad at its level")
{
    Rig r;
    r.tap(sp16::Control::PadModeMute);
    r.tap(sp16::Control::Pad2); // mute track 2
    r.frame();
    const auto pad2 = [&r] {
        surface::LampFrame f;
        r.gui.surface().router().lamps(f, {}, r.now);
        return f[sp16::Control::Pad2];
    };
    CHECK(r.gui.surface().router().options().mutedPadLevel == 0); // OFF by default: the muted pad is dark
    CHECK(pad2().mode == surface::LampMode::Off);
    auto& values = r.gui.shell().values();
    REQUIRE(values.spec("lamps.mutedBrightness") != nullptr);
    values.set("lamps.mutedBrightness", 0, 3); // MEDIUM
    r.now += 1000;                             // the settings are read every 250 ms
    r.frame();
    CHECK(r.gui.surface().router().options().mutedPadLevel == surface::mutedPadLevel(3));
    CHECK(pad2().mode == surface::LampMode::Level);
    CHECK(pad2().level == surface::mutedPadLevel(3));
    values.set("lamps.mutedBrightness", 0, 0);
    r.now += 1000;
    r.frame();
    CHECK(pad2().mode == surface::LampMode::Off);
}

TEST_CASE("surface in the app: SEQUENCE takes the step keys; HOME's step keys enter triggers")
{
    Rig r;
    r.tap(sp16::Control::Step3); // HOME: step entry on the selected track 1
    CHECK(r.bus.project().scenes[0].patterns[0].cells[0][2].trig == model::Trig::Full);
    r.gui.shell().open("track.sequence");
    CHECK(r.screen() == "track.sequence");
    r.tap(sp16::Control::Step3); // the screen's step editor, not the surface's
    CHECK(r.bus.project().scenes[0].patterns[0].cells[0][2].trig == model::Trig::Full);
}

TEST_CASE("surface in the app: the mute latch's MUTE + TRACK gesture shows MUTE LATCH in the status row")
{
    Rig r;
    using View = gui::UiState::PadMuteView;
    r.ev(Kind::Press, sp16::Control::PadModeMute);
    r.ev(Kind::Press, sp16::Control::PadModeTrack);
    r.frame();
    CHECK(r.gui.shell().state().padMuteView == View::Latch);
    r.tap(sp16::Control::Pad6);
    r.ev(Kind::Release, sp16::Control::PadModeTrack, 0);
    r.ev(Kind::Release, sp16::Control::PadModeMute, 0);
    r.frame();
    CHECK(r.bus.project().scenes[0].tracks[5].mute); // no engine: at once
    CHECK(r.gui.shell().state().padMuteView == View::None);
}
