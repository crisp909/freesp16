// TRACK MENU against v1's frame (tests/snapshot/v1/track_menu.dl): opened from HOME on track 1 (SAMPLE, Kick_01),
// default data — the SAMPLE chain with FX1 / FX2 NONE, no sample overview, no motion, BROWSE focused.
#include "snapshot/Fixture.h"

#include <catch_amalgamated.hpp>

TEST_CASE("snapshot.track_menu: TRACK MENU is v1's frame pixel for pixel", "[snapshot]")
{
    snapshot::ShellFixture fx;
    REQUIRE(fx.shell->open("track.menu"));
    const auto d = fx.against("track_menu");
    INFO("differing " << d.differing << " in [" << d.x0 << "," << d.y0 << " – " << d.x1 << "," << d.y1 << "]");
    CHECK(d.same());
}

#include "gui/core/Touch.h"
#include "gui/screens/trackmenu/TrackNameView.h"
#include "gui/widgets/Dialog.h"

#include <cmath>
#include <string>

namespace
{
void tapAt(snapshot::ShellFixture& fx, float x, float y)
{
    hal::ControlEvent e;
    e.kind = hal::ControlEvent::Kind::Touch;
    e.control = sp16::Control::Screen;
    e.x = static_cast<std::int16_t>(std::lround(x / gui::touch::kToCanvas));
    e.y = static_cast<std::int16_t>(std::lround(y / gui::touch::kToCanvas));
    e.value = gui::touch::kDown;
    fx.shell->dispatch(e, fx.now);
    e.value = gui::touch::kUp;
    fx.shell->dispatch(e, fx.now);
    fx.settle();
}
} // namespace

TEST_CASE("snapshot.track_menu: a tap on the name row opens TRACK NAME; OK renames the track (freesp16)", "[snapshot]")
{
    snapshot::ShellFixture fx;
    int renamedScene = -1, renamedTrack = -1;
    std::string renamed = "-";
    gui::screens::TrackNameView view;
    view.setName = [&](int s, int t, std::string_view n) {
        renamedScene = s;
        renamedTrack = t;
        renamed = std::string(n);
    };
    fx.views[std::string(gui::screens::kTrackNameView)] = &view;
    fx.shell->selectTrack(3);
    REQUIRE(fx.shell->open("track.menu"));
    fx.settle();
    tapAt(fx, 200, 224); // the name row: the dialog on the first tap
    auto* d = dynamic_cast<gui::Dialog*>(fx.shell->topPopup());
    REQUIRE(d != nullptr);
    CHECK(d->valid()); // an empty field may be confirmed: the sample's name again
    d->text("HIHAT");
    d->finish(1);
    CHECK(renamedScene == 0);
    CHECK(renamedTrack == 2);
    CHECK(renamed == "HIHAT");
}

TEST_CASE("snapshot.track_menu: an own name with its sample's name after it, and the pencil (freesp16)", "[snapshot]")
{
    snapshot::ShellFixture fx;
    auto& t = fx.shell->state().tracks[0];
    t.ownName = "KICK";
    t.sampleName = t.name;
    t.name = "KICK";
    REQUIRE(fx.shell->open("track.menu"));
    const auto& dl = fx.settle();
    bool own = false, sample = false;
    for (const auto& c : dl.commands())
        if (c.op == gui::DrawCmd::Op::Text)
        {
            own |= dl.textOf(c) == "KICK";
            sample |= dl.textOf(c) == "Kick_01";
        }
    CHECK(own);
    CHECK(sample);
}
