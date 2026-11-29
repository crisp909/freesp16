// ChannelStrip (07-ui-design/screens/mixer.md "ChannelStrip"; UI-270…274, UID-550…563): one track's strip on MIXER /
// OUTPUT SETTING, 58 wide on a 62 pitch at x = 168 + 62·(n−1), y 152–632 (the content box). Compact so the meter gets
// the height (requested: finer fader resolution): OUT ASSIGN text on a 16 lpx row at y 152 (a 20 lpx badge in the
// output variant), SEND and PAN MiniBars on two 16 lpx rows at y 168 / 184 (caption letter + 4 lpx bar in the track
// colour), compact MUTE / SOLO toggles 58 × 28 at y 204 / 236 (LED accent / warn; requested "very compact": below
// size.hit-min, so kept full width and stacked — side by side they would be 29 wide), a two-bar meter centred in the
// strip over y 272–608 with the fader marker drawn across the bars (hardware feedback: wider strips — the rail and the
// bus pair are compacted for them — meters aligned under the toggles and chip), and the track chip 50 × 20 (Caption
// number) at y 612 (the meter and chip follow the content bottom). States: selected (one 1.6 lpx track-colour outline
// inside the strip), muted (bars, meter, chip 40 %, ✕ glyph on the chip), soloed, dimmed by another strip's solo, empty
// (chip dim), MIDI (no send bar).
// freesp16, MIXER: a peak readout row 268–288 between SOLO and the meter; the meter then starts at 292.
#pragma once

#include "gui/core/Layout.h"
#include "gui/core/Widget.h"

#include <cstdint>
#include <string_view>

namespace gui
{
struct ChannelStripModel
{
    enum class Variant : std::uint8_t
    {
        Mixer,
        Output
    };
    int track = 1;
    float levelDb[2] = {-120.0f, -120.0f}, peakDb[2] = {-120.0f, -120.0f};
    float faderDb = 0; // track volume in dB (fader marker)
    float pan = 0;     // −1 … +1
    float send01 = 0;  // 0 … 1
    bool mute = false, solo = false, selected = false;
    bool hasContent = true, otherSolo = false, midi = false;
    std::uint32_t colour = 0; // pad colour (0xAARRGGBB)
    std::uint32_t colourDim = 0;
    std::string_view outAssign = "--";
    bool showHold = false; // the peak readout above the meter (freesp16, MIXER): holdDb
    float holdDb = -120.0f;
    Variant variant = Variant::Mixer;
};

class ChannelStrip
{
public:
    static constexpr float kX0 = 168, kPitch = 62, kW = 58;
    static constexpr float kBarsW = 18; // two 8 lpx bars on a 10 lpx pitch, centred in the strip
    // Rows top to bottom (every edge on the 4 lpx grid): OUT ASSIGN, SEND, PAN (16 each), MUTE, SOLO (28 each), the
    // meter, the chip.
    static constexpr float kOutY = 152, kSendY = 168, kPanY = 184, kRowH = 16;
    static constexpr float kMuteY = 204, kSoloY = 236, kToggleH = 28;
    static constexpr float kChipH = 20, kChipY = layout::contentBottom - kChipH;
    static constexpr float kMeterTop = 272, kMeterBottom = kChipY - 4;
    static constexpr float kReadoutY = 268, kReadoutH = 20; // the peak readout row (freesp16, MIXER)
    static constexpr float kMeterTopHold = kReadoutY + kReadoutH + 4; // the meter's top under it
    // The strip meter's top: the fader's full travel, volume 127 = ×2 (+6.02 dB), so every 0–127 step has its own y.
    static constexpr float kMeterTopDb = 6.0206f;
    static constexpr RectF rect(int track1Based) noexcept
    {
        return {kX0 + kPitch * static_cast<float>(track1Based - 1), layout::contentTop, kW, layout::contentH};
    }
    static constexpr RectF muteRect(int t) noexcept { return {rect(t).x, kMuteY, kW, kToggleH}; }
    static constexpr RectF soloRect(int t) noexcept { return {rect(t).x, kSoloY, kW, kToggleH}; }
    static constexpr RectF meterRect(int t, bool hold = false) noexcept
    {
        const float top = hold ? kMeterTopHold : kMeterTop;
        return {rect(t).x, top, kW, kMeterBottom - top};
    }
    // The peak readout row between SOLO and the meter (freesp16).
    static constexpr RectF readoutRect(int t) noexcept { return {rect(t).x, kReadoutY, kW, kReadoutH}; }

    static void draw(DrawList&, const UiContext&, const ChannelStripModel&);
    // Read-only value bar (MiniBar) on a kRowH row of the strip at x centred on cy: the caption letter at x + 8, a
    // 4 lpx surface-3 bar from x + 16 to the strip's right − 4 filled in the track colour from the left (bipolar:
    // from a centre tick, with a 2 lpx thumb at the value so a centred pan still shows).
    static void miniBar(DrawList&, const UiContext&, float x, float cy, float value01, bool bipolar,
                        std::uint32_t colour, std::string_view letter, bool dim);
};
} // namespace gui
