// SEQUENCE against v1's frame (tests/snapshot/v1/track_sequence.dl): track 1, an empty 16-step pattern (no "sequence"
// view: the screen's empty state), BAR1 shown, TRIGGER TYPE FULL focused, the SEQUENCE strip.
#include "snapshot/Screens.h"

#include "gui/screens/sequence/SequenceView.h"

#include <algorithm>
#include <string>
#include <vector>

TEST_CASE("snapshot.track_sequence: SEQUENCE is v1's frame pixel for pixel", "[snapshot]")
{
    snapshot::ShellFixture fx;
    snapshot::checkScreen(fx, "track.sequence", "track_sequence");
}

// TRACK LENGTH (freesp16): a 3-step track in a 32-step pattern shows its own length, one bar, steps 4–16 off; a tap
// on LENGTH edits it, the right third steps it up (seq.trackLength).
TEST_CASE("snapshot.track_sequence: LENGTH shows and steps the track's own length (freesp16)", "[snapshot]")
{
    snapshot::ShellFixture fx;
    static gui::screens::SequenceView view;
    view = {};
    view.length = 3;
    view.patternLength = 32;
    view.trackLength = 3;
    fx.views["sequence"] = &view;
    std::vector<gui::UiCommand> sent;
    fx.onCommand = [&](const gui::UiCommand& c) {
        sent.push_back(c);
        return true;
    };
    REQUIRE(fx.shell->open("track.sequence"));
    const auto texts = [&] {
        std::vector<std::string> out;
        const auto& dl = fx.settle();
        for (const auto& c : dl.commands())
            if (c.op == gui::DrawCmd::Op::Text)
                out.emplace_back(dl.textOf(c));
        return out;
    };
    auto t = texts();
    CHECK(std::count(t.begin(), t.end(), "LENGTH") == 1);
    CHECK(std::count(t.begin(), t.end(), "3") >= 1);
    view.trackLength = 0; // following the pattern: "32 PTN"
    view.length = 32;
    t = texts();
    CHECK(std::count(t.begin(), t.end(), "32 PTN") == 1);
    const auto tap = [&](float x, float y) {
        fx.touch(gui::touch::kDown, x, y);
        fx.touch(gui::touch::kUp, x, y);
    };
    tap(436, 580); // LENGTH: edit
    tap(470, 580); // its right third: + 1
    REQUIRE(! sent.empty());
    CHECK(sent.back().id == "seq.trackLength");
    CHECK(sent.back().b == 33);
}
