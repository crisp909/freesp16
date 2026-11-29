#include "gui/widgets/ChannelStrip.h"

#include "gui/theme/Draw.h"
#include "gui/theme/Glyphs.h"
#include "gui/widgets/Meter.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace gui
{
namespace
{
namespace tk = ::gui::tokens;
} // namespace

void ChannelStrip::miniBar(DrawList& dl, const UiContext& ctx, float x, float cy, float v, bool bipolar,
                           std::uint32_t colour, std::string_view letter, bool dim)
{
    const auto& p = ctx.palette;
    const auto c = dim ? theme::withOpacity(colour, 0.4f) : colour;
    dl.text(x + 8, cy + 1, Align::Centre, TextStyleId::Caption, dim ? p.text3 : p.text2, letter);
    constexpr float h = 4;
    const float x0 = x + 16, w = kW - 16 - 4, y = cy - h / 2;
    dl.fill({x0, y, w, h}, p.surface3, h / 2);
    const float vx = x0 + w * std::clamp(v, 0.0f, 1.0f);
    if (! bipolar)
    {
        if (vx - x0 > 0.5f)
            dl.fill({x0, y, vx - x0, h}, c, h / 2);
        return;
    }
    const float mid = x0 + w / 2;
    dl.fill({mid - 0.5f, y - 2, 1, h + 4}, p.text3); // the centre tick
    if (std::fabs(vx - mid) > 0.5f)
        dl.fill({std::min(mid, vx), y, std::fabs(vx - mid), h}, c);
    dl.fill({vx - 1, y - 2, 2, h + 4}, c, 1); // the thumb
}

void ChannelStrip::draw(DrawList& dl, const UiContext& ctx, const ChannelStripModel& m)
{
    const auto& p = ctx.palette;
    const auto r = rect(m.track);
    const float x = r.x, cx = x + kW / 2;
    const bool output = m.variant == ChannelStripModel::Variant::Output;
    const bool assigned = m.outAssign != "--" && ! m.outAssign.empty();
    if (output) // the badge runs 4 lpx into the empty SEND row
    {
        dl.fill({x, kOutY, kW, kRowH + 4}, p.surface2, tk::radiusXs);
        dl.text(cx, kOutY + 10, Align::Centre, TextStyleId::Caption, assigned ? p.text1 : p.text3, m.outAssign);
    }
    else
        dl.text(cx, kOutY + 8, Align::Centre, TextStyleId::Caption, assigned ? p.text2 : p.text3, m.outAssign);
    const bool dim = m.mute;
    if (! output && ! m.midi)
        miniBar(dl, ctx, x, kSendY + kRowH / 2, m.send01, false, m.colour, "S", dim);
    miniBar(dl, ctx, x, kPanY + kRowH / 2, 0.5f + 0.5f * std::clamp(m.pan, -1.0f, 1.0f), true, m.colour, "P", dim);
    if (! output)
    {
        const struct
        {
            std::string_view label;
            bool on;
            std::uint32_t c;
            float y;
        } toggles[] = {{"MUTE", m.mute, p.accent, kMuteY}, {"SOLO", m.solo, p.warn, kSoloY}};
        for (const auto& t : toggles)
        {
            dl.fill({x, t.y, kW, kToggleH}, p.surface2, tk::radiusS);
            dl.fill({x + 8, t.y + 4, kW - 16, 3}, t.on ? t.c : p.borderStrong, 1.5f); // the LED
            dl.text(cx, t.y + 18, Align::Centre, TextStyleId::Caption, t.on ? p.text1 : p.text2, t.label);
        }
    }
    MeterModel mm;
    for (int ch = 0; ch < 2; ++ch)
    {
        mm.db[ch] = m.mute ? -120.0f : m.levelDb[ch];
        mm.peakDb[ch] = m.mute ? -120.0f : m.peakDb[ch];
    }
    mm.faderDb = m.faderDb;
    mm.dim = dim || m.otherSolo;
    mm.markerOver = true;
    mm.topDb = kMeterTopDb;
    Meter::drawBars(dl, ctx, x + (kW - kBarsW) / 2, m.showHold ? kMeterTopHold : kMeterTop, kMeterBottom, 10, mm);
    if (m.showHold)
    {
        const auto rr = readoutRect(m.track);
        Meter::peakReadout(dl, ctx, cx, rr.y + rr.h / 2 - 1, kW - 12, m.holdDb, dim);
    }

    const auto chip = m.hasContent ? m.colour : m.colourDim;
    const float chipR = x + kW - 4;
    dl.fill({x + 4, kChipY, kW - 8, kChipH}, m.mute ? theme::withOpacity(chip, 0.45f) : chip, tk::radiusXs);
    char number[4];
    std::snprintf(number, sizeof number, "%d", m.track);
    dl.text(cx, kChipY + kChipH / 2 + 1, Align::Centre, TextStyleId::Caption, m.hasContent ? p.onAccent : p.text1,
            number);
    if (m.mute) // 8 lpx ✕ mute glyph on the chip's right
    {
        const float gy = kChipY + (kChipH - 8) / 2;
        glyph::line(dl, chipR - 10, gy, chipR - 2, gy + 8, 1.5f, p.text1);
        glyph::line(dl, chipR - 2, gy, chipR - 10, gy + 8, 1.5f, p.text1);
    }
    if (m.selected) // one thin outline inside the strip (1 device px at x0.625): no ring over the neighbours
        dl.stroke({x + 0.8f, r.y + 0.8f, kW - 1.6f, r.h - 1.6f}, m.colour, 1.6f, tk::radiusS);
}
} // namespace gui
