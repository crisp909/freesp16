// XY FX's own effects (freesp16): the transition effects XY FX plays without an effect library processor.
//
//   NOISE SWEEP  white or pink noise through a resonant high- or band-pass: X = FREQ (100 Hz … 12 kHz), Y = LEVEL,
//                RESONANCE on a third knob. It sounds over a silent master too (a generator).
//   SWEEP        a riser / downlifter in time with the tempo: noise (and / or a tone) whose filter, pitch and level
//                travel over LENGTH (1 / 2 / 4 / 8 bars, counted on the transport while it plays); X = LENGTH,
//                Y = DIRECTION (the lower half falls, the upper half rises), LEVEL on a third knob.
//   BEAT REPEAT  (XyFx: the master's ring) repeats a slice from the nearest beat: X = DIVISION 1/4 … 1/64, Y = DECAY
//                (each repeat quieter).
//   GATE         a trance gate on the transport's grid: X = DIVISION 1/4 … 1/64, Y = DEPTH.
//   TAPE STOP    (XyFx: the ring) the master slows to a stop, as a turntable switched off: X = TIME 0.1 … 3 s,
//                Y = CURVE (linear … late and sudden).
//   ECHO OUT     the master goes into an echo for one echo's time, then only the echoes remain and fade:
//                X = TIME (1/8 … 1 beat), Y = FEEDBACK.
//   SPIRAL       an echo whose repeats run through a high-pass, each thinner than the one before, the feedback up to
//                just past 1 (held by a soft clip): X = TIME, Y = FEEDBACK, TONE (the high-pass) on a third knob.
//   PING-PONG    an echo bouncing left and right: X = TIME, Y = FEEDBACK, TONE (a low-pass in the loop) third.
//
// XyOwnFx runs NOISE SWEEP, SWEEP, GATE, ECHO OUT, SPIRAL and PING-PONG; the knob values (0–1) come from XyFx (an
// axis on that knob, else its default). Real-time: prepare() allocates the echo buffers, nothing else does.
#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

namespace engine::fxbank
{
enum class XyOwn : std::uint8_t
{
    None,
    Looper,
    NoiseSweep,
    Sweep,
    Repeat,
    Gate,
    TapeStop,
    EchoOut,
    Spiral,
    PingPong
};

// The steps the X knobs walk (note values in beats: 1 = a quarter note).
inline constexpr double kRepeatBeats[] = {1.0, 0.5, 0.25, 0.125, 0.0625};
inline constexpr std::string_view kRepeatLabels[] = {"1/4", "1/8", "1/16", "1/32", "1/64"};
inline constexpr double kEchoBeats[] = {0.125, 0.25, 0.5, 0.75, 1.0};
inline constexpr std::string_view kEchoLabels[] = {"1/8 BEAT", "1/4 BEAT", "1/2 BEAT", "3/4 BEAT", "1 BEAT"};
inline constexpr int kSweepBars[] = {1, 2, 4, 8};
inline constexpr std::string_view kSweepLabels[] = {"1 BAR", "2 BARS", "4 BARS", "8 BARS"};
template <std::size_t N> constexpr int stepOf(float v) noexcept
{
    const int i = static_cast<int>(v * static_cast<float>(N));
    return i < 0 ? 0 : (i >= static_cast<int>(N) ? static_cast<int>(N) - 1 : i);
}
inline constexpr float kTapeMinSeconds = 0.1f, kTapeMaxSeconds = 3.0f;
float tapeStopSeconds(float v) noexcept; // TIME: 0.1 … 3 s exponentially
float noiseSweepHz(float v) noexcept;    // FREQ: 100 Hz … 12 kHz exponentially

// The options (XyField::Option, which 0–1) and the knobs' captions and defaults of an own effect.
inline constexpr std::string_view kNoiseTypes[] = {"HPF", "BPF"};
inline constexpr std::string_view kNoiseColors[] = {"WHITE", "PINK"};
inline constexpr std::string_view kSweepSources[] = {"NOISE", "TONE", "BOTH"};
struct XyOwnOption
{
    std::string_view label;
    std::span<const std::string_view> values;
    int def = 0;
};
struct XyOwnSpec
{
    XyOwn kind;
    std::string_view name;
    std::array<std::string_view, 3> knobs;
    std::array<float, 3> defaults;
    std::array<XyOwnOption, 2> options {};
    int optionCount = 0;
};
inline constexpr XyOwnSpec kXyOwnSpecs[] = {
    {XyOwn::NoiseSweep, "NOISE SWEEP", {"FREQ", "LEVEL", "RESONANCE"}, {0.5f, 0.7f, 0.4f},
     {{{"TYPE", kNoiseTypes, 0}, {"COLOR", kNoiseColors, 0}}}, 2},
    {XyOwn::Sweep, "SWEEP", {"LENGTH", "DIRECTION", "LEVEL"}, {0.3f, 0.75f, 0.8f}, {{{"SOURCE", kSweepSources, 0}}},
     1},
    {XyOwn::Repeat, "BEAT REPEAT", {"DIVISION", "DECAY", ""}, {0.5f, 0.0f, 0.0f}},
    {XyOwn::Gate, "GATE", {"DIVISION", "DEPTH", ""}, {0.5f, 1.0f, 0.0f}},
    {XyOwn::TapeStop, "TAPE STOP", {"TIME", "CURVE", ""}, {0.5f, 0.3f, 0.0f}},
    {XyOwn::EchoOut, "ECHO OUT", {"TIME", "FEEDBACK", ""}, {0.5f, 0.6f, 0.0f}},
    {XyOwn::Spiral, "SPIRAL", {"TIME", "FEEDBACK", "TONE"}, {0.5f, 0.7f, 0.4f}},
    {XyOwn::PingPong, "PING-PONG", {"TIME", "FEEDBACK", "TONE"}, {0.5f, 0.5f, 0.7f}},
};
constexpr const XyOwnSpec* ownSpec(XyOwn kind) noexcept
{
    for (const auto& s : kXyOwnSpecs)
        if (s.kind == kind)
            return &s;
    return nullptr;
}

// What an own effect's block needs from XyFx.
struct XyOwnBlock
{
    float knob[3] {};
    int option[2] {};
    double sampleRate = 48000.0; // lint-ok: overwritten by XyFx
    double bpm = 120.0;          // lint-ok: the stopped tempo
    bool playing = false;
    double ppqStart = 0.0, ppqEnd = 0.0;
};

class XyOwnFx
{
public:
    void prepare(double sampleRate);         // message thread: the echo buffers
    void start(XyOwn kind) noexcept;         // a new play: every state from silence
    void process(XyOwn kind, float* l, float* r, const XyOwnBlock& b) noexcept; // 64 frames in place: the wet signal

    // Inspection (tests).
    double sweepProgress() const noexcept { return sweep_; }
    float gateGain() const noexcept { return gate_; }

private:
    struct Svf
    {
        float ic1 = 0, ic2 = 0;
    };
    float noise() noexcept; // white, −1 … 1
    float pink(int ch, float w) noexcept;
    float readDelay(const std::vector<float>& buf, double back) const noexcept;
    void echoBlock(XyOwn kind, float* l, float* r, const XyOwnBlock& b) noexcept;

    double sampleRate_ = 48000.0; // lint-ok: until prepare
    std::uint32_t seed_ = 0x9E3779B9u;
    std::array<std::array<float, 7>, 2> pink_ {};
    Svf svf_[2] {};
    double sweep_ = 0.0, tonePhase_ = 0.0, gatePhase_ = 0.0;
    float gate_ = 1.0f;
    // ECHO OUT / SPIRAL / PING-PONG: one stereo delay line.
    std::vector<float> delayL_, delayR_; // rt-ok: sized in prepare()
    std::size_t write_ = 0;
    double lenNow_ = 0.0;
    std::int64_t elapsed_ = 0;
    float hp_[2] {}, hpIn_[2] {}, lp_[2] {};
};
} // namespace engine::fxbank
