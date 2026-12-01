#include "engine/fx/XyOwn.h"

#include "engine/Block.h"

#include <algorithm>
#include <cmath>

namespace engine::fxbank
{
namespace
{
constexpr double kPi = 3.14159265358979;
constexpr double kDelaySeconds = 4.0; // the echo line: a beat at 15 BPM, or 4 at 60
float clamp01(float v) noexcept
{
    return std::isfinite(v) ? std::clamp(v, 0.0f, 1.0f) : 0.0f;
}
// One sample of a TPT state-variable filter (Cytomic): band (normalised to unity at the peak) or high-pass.
struct SvfCoef
{
    float a1, a2, a3, k;
};
SvfCoef svfCoef(double hz, float q, double sr) noexcept
{
    const double g = std::tan(kPi * std::clamp(hz, 20.0, 0.45 * sr) / sr);
    const double k = 1.0 / static_cast<double>(std::max(0.5f, q));
    const double a1 = 1.0 / (1.0 + g * (g + k));
    return {static_cast<float>(a1), static_cast<float>(g * a1), static_cast<float>(g * g * a1), static_cast<float>(k)};
}
template <bool High> float svfTick(float& ic1, float& ic2, const SvfCoef& c, float v0) noexcept
{
    const float v3 = v0 - ic2;
    const float v1 = c.a1 * ic1 + c.a2 * v3;
    const float v2 = ic2 + c.a2 * ic1 + c.a3 * v3;
    ic1 = 2.0f * v1 - ic1;
    ic2 = 2.0f * v2 - ic2;
    if (std::fabs(ic1) < 1e-20f)
        ic1 = 0.0f; // no denormals
    if (std::fabs(ic2) < 1e-20f)
        ic2 = 0.0f;
    return High ? v0 - c.k * v1 - v2 : c.k * v1;
}
// The beats a block covers: the transport's quarters while it plays, else time at the tempo.
double blockBeats(const XyOwnBlock& b) noexcept
{
    if (b.playing && b.ppqEnd > b.ppqStart)
        return b.ppqEnd - b.ppqStart;
    return static_cast<double>(kBlockFrames) * (b.bpm > 0.0 ? b.bpm : 120.0) / (60.0 * b.sampleRate);
}
double beatFrames(const XyOwnBlock& b) noexcept
{
    return 60.0 / (b.bpm > 0.0 ? b.bpm : 120.0) * b.sampleRate;
}
} // namespace

float tapeStopSeconds(float v) noexcept
{
    return kTapeMinSeconds * std::pow(kTapeMaxSeconds / kTapeMinSeconds, clamp01(v));
}
float noiseSweepHz(float v) noexcept
{
    return 100.0f * std::pow(120.0f, clamp01(v));
}

void XyOwnFx::prepare(double sampleRate)
{
    sampleRate_ = sampleRate > 0.0 ? sampleRate : 48000.0; // lint-ok: a fallback rate
    const auto size = static_cast<std::size_t>(kDelaySeconds * sampleRate_);
    delayL_.assign(size, 0.0f);
    delayR_.assign(size, 0.0f);
    start(XyOwn::None);
}

void XyOwnFx::start(XyOwn) noexcept
{
    svf_[0] = svf_[1] = {};
    pink_ = {};
    sweep_ = tonePhase_ = gatePhase_ = 0.0;
    gate_ = 1.0f;
    write_ = 0; // the line is not cleared (megabytes, on the audio thread): reads past elapsed_ are silence

    lenNow_ = 0.0;
    elapsed_ = 0;
    hp_[0] = hp_[1] = hpIn_[0] = hpIn_[1] = lp_[0] = lp_[1] = 0.0f;
}

float XyOwnFx::noise() noexcept
{
    seed_ ^= seed_ << 13; // xorshift32
    seed_ ^= seed_ >> 17;
    seed_ ^= seed_ << 5;
    return static_cast<float>(static_cast<std::int32_t>(seed_)) * (1.0f / 2147483648.0f);
}

float XyOwnFx::pink(int ch, float w) noexcept // Paul Kellet's refined filter
{
    auto& b = pink_[static_cast<std::size_t>(ch)];
    b[0] = 0.99886f * b[0] + w * 0.0555179f;
    b[1] = 0.99332f * b[1] + w * 0.0750759f;
    b[2] = 0.96900f * b[2] + w * 0.1538520f;
    b[3] = 0.86650f * b[3] + w * 0.3104856f;
    b[4] = 0.55000f * b[4] + w * 0.5329522f;
    b[5] = -0.7616f * b[5] - w * 0.0168980f;
    const float out = b[0] + b[1] + b[2] + b[3] + b[4] + b[5] + b[6] + w * 0.5362f; // lint-ok: Kellet's seventh term
    b[6] = w * 0.115926f; // lint-ok: Kellet's seventh term
    return out * 0.11f; // about the white noise's level
}

float XyOwnFx::readDelay(const std::vector<float>& buf, double back) const noexcept
{
    if (back + 1.0 > static_cast<double>(elapsed_))
        return 0.0f; // before this play: silence (the line holds an earlier play's audio)
    const auto size = static_cast<double>(buf.size());
    double pos = static_cast<double>(write_) - back;
    while (pos < 0.0)
        pos += size;
    const auto i = static_cast<std::size_t>(pos);
    const float f = static_cast<float>(pos - static_cast<double>(i));
    const float a = buf[i % buf.size()], c = buf[(i + 1) % buf.size()];
    return a + (c - a) * f;
}

void XyOwnFx::process(XyOwn kind, float* l, float* r, const XyOwnBlock& b) noexcept
{
    switch (kind)
    {
    case XyOwn::NoiseSweep:
    {
        const auto c = svfCoef(noiseSweepHz(b.knob[0]), 0.7f + 7.3f * clamp01(b.knob[2]), b.sampleRate);
        const float level = 0.5f * clamp01(b.knob[1]) * clamp01(b.knob[1]);
        const bool high = b.option[0] == 0, pinkNoise = b.option[1] == 1;
        for (int n = 0; n < kBlockFrames; ++n)
        {
            float w[2] = {noise(), noise()};
            if (pinkNoise)
                for (int ch = 0; ch < 2; ++ch)
                    w[ch] = pink(ch, w[ch]);
            const float sl = high ? svfTick<true>(svf_[0].ic1, svf_[0].ic2, c, w[0])
                                  : svfTick<false>(svf_[0].ic1, svf_[0].ic2, c, w[0]);
            const float sr = high ? svfTick<true>(svf_[1].ic1, svf_[1].ic2, c, w[1])
                                  : svfTick<false>(svf_[1].ic1, svf_[1].ic2, c, w[1]);
            l[n] += level * sl;
            r[n] += level * sr;
        }
        break;
    }
    case XyOwn::Sweep:
    {
        const int bars = kSweepBars[stepOf<std::size(kSweepBars)>(b.knob[0])];
        sweep_ = std::min(1.0, sweep_ + blockBeats(b) / (4.0 * bars));
        const bool up = b.knob[1] >= 0.5f;
        const auto t = static_cast<float>(sweep_);
        const float shape = up ? t : 1.0f - t;
        const float level = 0.5f * clamp01(b.knob[2]) * (up ? t * t : (1.0f - t) * (1.0f - t));
        const auto c = svfCoef(200.0 * std::pow(50.0, static_cast<double>(shape)), 2.0f, b.sampleRate);
        const double toneHz = 80.0 * std::pow(25.0, static_cast<double>(shape));
        const double step = 2.0 * kPi * toneHz / b.sampleRate;
        const int source = b.option[0]; // NOISE, TONE, BOTH
        for (int n = 0; n < kBlockFrames; ++n)
        {
            float sl = 0.0f, sr = 0.0f;
            if (source != 1)
            {
                sl = svfTick<false>(svf_[0].ic1, svf_[0].ic2, c, noise());
                sr = svfTick<false>(svf_[1].ic1, svf_[1].ic2, c, noise());
            }
            if (source != 0)
            {
                const float tone = std::tanh(1.5f * static_cast<float>(std::sin(tonePhase_))) * 0.6f;
                tonePhase_ += step;
                if (tonePhase_ > 2.0 * kPi)
                    tonePhase_ -= 2.0 * kPi;
                sl += tone;
                sr += tone;
            }
            l[n] += level * sl;
            r[n] += level * sr;
        }
        break;
    }
    case XyOwn::Gate:
    {
        const double div = kRepeatBeats[stepOf<std::size(kRepeatBeats)>(b.knob[0])];
        const float depth = clamp01(b.knob[1]);
        const float a = std::exp(-1.0f / (0.002f * static_cast<float>(b.sampleRate))); // 2 ms edges
        // On the transport's grid while it plays (the gate opens on each division), else free from the touch.
        double phase = b.playing && b.ppqEnd > b.ppqStart ? std::fmod(b.ppqStart / div, 1.0) : gatePhase_;
        const double step = blockBeats(b) / div / kBlockFrames;
        for (int n = 0; n < kBlockFrames; ++n)
        {
            const float target = phase < 0.5 ? 1.0f : 1.0f - depth;
            gate_ = target + (gate_ - target) * a;
            l[n] *= gate_;
            r[n] *= gate_;
            phase += step;
            if (phase >= 1.0)
                phase -= 1.0;
        }
        gatePhase_ = phase;
        break;
    }
    case XyOwn::EchoOut:
    case XyOwn::Spiral:
    case XyOwn::PingPong: echoBlock(kind, l, r, b); break;
    default: break;
    }
}

void XyOwnFx::echoBlock(XyOwn kind, float* l, float* r, const XyOwnBlock& b) noexcept
{
    if (delayL_.empty())
        return;
    const double maxLen = static_cast<double>(delayL_.size()) - 2.0;
    const double beats = kEchoBeats[stepOf<std::size(kEchoBeats)>(b.knob[0])];
    const double target = std::clamp(beats * beatFrames(b), 64.0, maxLen);
    if (lenNow_ <= 0.0)
        lenNow_ = target; // a new play starts at its time (no glide from nothing)
    const float y = clamp01(b.knob[1]);
    const auto window = static_cast<std::int64_t>(target); // ECHO OUT: one echo's worth of the master goes in
    // SPIRAL's high-pass and PING-PONG's low-pass in the loop (one-pole), TONE on the third knob.
    const float hpA = std::exp(-2.0f * static_cast<float>(kPi) * 100.0f * std::pow(20.0f, clamp01(b.knob[2])) /
                               static_cast<float>(b.sampleRate));
    const float lpA = std::exp(-2.0f * static_cast<float>(kPi) * 1000.0f * std::pow(16.0f, clamp01(b.knob[2])) /
                               static_cast<float>(b.sampleRate));
    const auto size = delayL_.size();
    for (int n = 0; n < kBlockFrames; ++n)
    {
        lenNow_ += (target - lenNow_) * 0.0005; // a new TIME glides (a tape-like slur, no click)
        const float dl = readDelay(delayL_, lenNow_), dr = readDelay(delayR_, lenNow_);
        const float inL = l[n], inR = r[n];
        float wl = 0.0f, wr = 0.0f;
        switch (kind)
        {
        case XyOwn::EchoOut:
        {
            const float fb = 0.3f + 0.65f * y;
            const bool open = elapsed_ < window; // then the master is cut: only the echoes remain
            const float gl = open ? inL : 0.0f, gr = open ? inR : 0.0f;
            wl = gl + dl * fb;
            wr = gr + dr * fb;
            l[n] = gl + dl;
            r[n] = gr + dr;
            break;
        }
        case XyOwn::Spiral:
        {
            const float fb = 0.5f + 0.55f * y; // up to 1.05: the soft clip holds it
            float h[2] = {dl, dr};
            for (int ch = 0; ch < 2; ++ch) // one-pole high-pass: each repeat thinner
            {
                hp_[ch] = hpA * (hp_[ch] + h[ch] - hpIn_[ch]);
                hpIn_[ch] = h[ch];
                h[ch] = std::tanh(hp_[ch] * fb);
            }
            wl = inL + h[0];
            wr = inR + h[1];
            l[n] = inL + dl;
            r[n] = inR + dr;
            break;
        }
        case XyOwn::PingPong:
        {
            const float fb = 0.9f * y;
            lp_[0] = dl + (lp_[0] - dl) * lpA;
            lp_[1] = dr + (lp_[1] - dr) * lpA;
            wl = 0.5f * (inL + inR) + lp_[1] * fb; // the input into the left, the left's echo into the right …
            wr = lp_[0] * fb;                       // … and back
            l[n] = inL + dl;
            r[n] = inR + dr;
            break;
        }
        default: break;
        }
        delayL_[write_] = std::isfinite(wl) ? wl : 0.0f;
        delayR_[write_] = std::isfinite(wr) ? wr : 0.0f;
        write_ = (write_ + 1) % size;
        ++elapsed_;
    }
}
} // namespace engine::fxbank
