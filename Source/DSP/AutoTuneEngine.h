#pragma once
// Tuneforge engine: pitch detection -> note targeting -> humanizer/vibrato -> PSOLA.
// Pure C++ (no JUCE), so it can be tested on its own.
#include "PitchDetector.h"
#include "PsolaShifter.h"
#include <atomic>
#include <array>
#include <cstdint>

class AutoTuneEngine
{
public:
    struct Settings
    {
        int   key = 0;             // 0 = C
        int   scaleMask = 0xFFF;   // bit i = (key + i) allowed
        int   midiMask = 0;        // pitch classes held on MIDI (bit 0 = C)
        bool  midiMode = false;
        float retuneMs = 20.f;     // 0 = hard tune
        float amount = 1.f;        // 0..1 how much correction
        float flex = 0.f;          // 0..1 only fix notes that are already close
        float humanize = 0.f;      // 0..1 relaxed sustains, natural drift, vibrato variation
        float vibratoCents = 0.f;  // added vibrato depth
        float vibratoRate = 5.5f;  // Hz
        float formant = 0.f;       // semitones (+/- 4)
        float transpose = 0.f;     // semitones
    };

    void prepare (double sampleRate)
    {
        sr    = sampleRate;
        decim = std::max (1, (int) (sr / 20000.0));      // analyse at ~22-24 kHz
        detector.prepare (sr / decim, kMinHz, kMaxHz);
        for (auto& s : shifters) s.prepare (sr, kMinHz);
        frameLen = detector.frameSize();
        ring.assign ((size_t) frameLen, 0.f);
        frame.assign ((size_t) frameLen, 0.f);
        ringPos = decimCount = hopCount = 0;
        decimAcc = 0.f;
        hop = std::max (64, (int) std::lround (sr * 0.005));  // re-analyse every 5 ms

        // Delay pitch decisions so they line up with the audio the shifter is playing
        const double lag = shifters[0].latency() - 0.5 * frameLen * decim - 0.5 * sr / kMinHz;
        alignHops = std::clamp ((int) std::lround (lag / hop), 0, (int) ratioRing.size() - 1);
        ratioRing.fill (1.f);
        ratioPos = 0;

        correction = lastExtra = 0.f; curRatio = 1.f; ratioInc = 0.f; period = 0.f;
        lastTarget = kNone; heldTime = 0.f; unvoicedTime = 1.f; voicedRun = 0; vibPhase = 0.f;
        hist.fill (0.f);
        for (auto& h : keyHist) h = 0.f;
        displayIn = displayOut = -1.f;
    }

    int latencySamples() const { return shifters[0].latency(); }

    void process (float* const* ch, int numCh, int n, const Settings& s)
    {
        numCh = std::min (numCh, 2);
        const float fs = std::pow (2.f, std::clamp (s.formant, -PsolaShifter::kMaxFormantShift,
                                                     PsolaShifter::kMaxFormantShift) / 12.f);
        for (int i = 0; i < n; ++i)
        {
            float mono = 0.f;
            for (int c = 0; c < numCh; ++c) mono += ch[c][i];
            decimAcc += mono / (float) std::max (1, numCh);
            if (++decimCount == decim)
            {
                ring[(size_t) ringPos] = decimAcc / (float) decim;
                if (++ringPos == frameLen) ringPos = 0;
                decimAcc = 0.f; decimCount = 0;
            }
            if (++hopCount >= hop) { hopCount = 0; analyse (s); }

            curRatio += ratioInc;
            for (int c = 0; c < numCh; ++c)
                ch[c][i] = shifters[(size_t) c].process (ch[c][i], curRatio, period, fs);
        }
    }

    // Read by the UI
    std::atomic<float> displayIn { -1.f }, displayOut { -1.f };   // MIDI note numbers, -1 = none
    std::array<std::atomic<float>, 12> keyHist {};                 // seconds sung per pitch class
    std::atomic<bool> keyResetRequested { false };

private:
    static constexpr float kMinHz = 80.f, kMaxHz = 1000.f, kNone = -1000.f;

    struct Wander   // smoothed random value in -1..1
    {
        float value = 0.f, target = 0.f, timer = 0.f;
        void step (float dt, float interval, float smooth, uint32_t& seed)
        {
            if ((timer -= dt) <= 0.f)
            {
                timer = interval;
                seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5;
                target = (float) (seed & 0xFFFFFF) / (float) 0xFFFFFF * 2.f - 1.f;
            }
            value += (target - value) * (1.f - std::exp (-dt / smooth));
        }
    };

    static int pitchClass (int n) { return ((n % 12) + 12) % 12; }
    static bool allowed (int mask, int note) { return (mask >> pitchClass (note)) & 1; }
    static float median3 (float a, float b, float c) { return std::max (std::min (a, b), std::min (std::max (a, b), c)); }

    static int rotate (int scaleMask, int key)
    {
        int out = 0;
        for (int i = 0; i < 12; ++i) if ((scaleMask >> i) & 1) out |= 1 << ((i + key) % 12);
        return out;
    }

    float quantise (float m, int mask) const
    {
        float best = m, bestDist = 1e9f;
        const int base = (int) std::floor (m);
        for (int k = base - 6; k <= base + 7; ++k)
            if (allowed (mask, k) && std::abs ((float) k - m) < bestDist) { bestDist = std::abs ((float) k - m); best = (float) k; }

        // Hysteresis: hold the current note until the voice is clearly past the midpoint
        if (lastTarget != kNone && best != lastTarget && allowed (mask, (int) lastTarget)
            && std::abs (lastTarget - m) < bestDist + 0.3f)
            return lastTarget;
        return best;
    }

    static float flexWeight (float devCents, float flex)
    {
        if (flex <= 0.f) return 1.f;
        const float window = 5.f + 45.f * (1.f - flex);
        return std::clamp (1.f - (devCents - window) / 20.f, 0.f, 1.f);
    }

    void analyse (const Settings& s)
    {
        if (keyResetRequested.exchange (false)) hist.fill (0.f);

        std::copy (ring.begin() + ringPos, ring.end(), frame.begin());
        std::copy (ring.begin(), ring.begin() + ringPos, frame.begin() + (frameLen - ringPos));
        const auto r   = detector.analyse (frame.data());
        const float dt = (float) hop / (float) sr;
        const int mask = s.midiMode ? s.midiMask : rotate (s.scaleMask, s.key);

        drift.step (dt, 0.35f, 0.25f, seed);
        rateWobble.step (dt, 0.8f, 0.5f, seed);
        depthWobble.step (dt, 0.6f, 0.4f, seed);
        const float decay = std::exp (-dt / 120.f);   // key memory ~2 minutes
        for (auto& h : hist) h *= decay;

        float desired = s.transpose, speedMs = 30.f, extra = 0.f;
        bool update = true;

        if (r.voiced)
        {
            unvoicedTime = 0.f;
            float m = 69.f + 12.f * std::log2 (r.hz / 440.f);
            mHist[2] = mHist[1]; mHist[1] = mHist[0]; mHist[0] = m;
            if (++voicedRun >= 3) m = median3 (mHist[0], mHist[1], mHist[2]);   // kills octave glitches
            period = (float) (sr / (440.0 * std::pow (2.0, (m - 69.0) / 12.0)));

            const int note = (int) std::lround (m);
            hist[(size_t) pitchClass (note)] += dt * r.clarity * std::max (0.f, 1.f - 2.f * std::abs (m - (float) note));

            if (mask != 0)
            {
                const float target = quantise (m, mask);
                if (target != lastTarget) { lastTarget = target; heldTime = 0.f; vibPhase = 0.f; }
                else heldTime += dt;

                const float dev = target - m;
                desired += s.amount * dev * flexWeight (std::abs (dev) * 100.f, s.flex);

                // Humanizer part 1: long notes get a gentler retune
                const float sustain = std::clamp ((heldTime - 0.15f) / 0.5f, 0.f, 1.f);
                speedMs = s.retuneMs + s.humanize * 300.f * sustain;
                // Humanizer part 2: slow, subtle pitch drift on long notes (up to ~7 cents)
                extra += s.humanize * 0.07f * sustain * drift.value;

                // Vibrato that fades in once the note settles; humanize varies its rate/depth
                if (s.vibratoCents > 0.f)
                {
                    const float onset = std::clamp ((heldTime - 0.2f) / 0.4f, 0.f, 1.f);
                    const float rate  = s.vibratoRate * (1.f + 0.12f * s.humanize * rateWobble.value);
                    vibPhase = std::fmod (vibPhase + 6.2831853f * rate * dt, 6.2831853f);
                    const float depth = s.vibratoCents * 0.01f * (1.f + 0.3f * s.humanize * depthWobble.value);
                    extra += onset * depth * std::sin (vibPhase);
                }
            }
            else lastTarget = kNone;
            displayIn = m;
        }
        else
        {
            voicedRun = 0;
            unvoicedTime += dt;
            if (unvoicedTime < 0.06f) { update = false; extra = lastExtra; }   // ride out dropouts
            else { period = 0.f; lastTarget = kNone; heldTime = 0.f; displayIn = -1.f; }
        }

        if (update)
        {
            const float a = speedMs < 0.5f ? 1.f : 1.f - std::exp (-dt * 1000.f / speedMs);
            correction += (desired - correction) * a;
        }
        lastExtra = extra;
        const float total = correction + extra;
        const float in = displayIn.load();
        displayOut = in < 0.f ? -1.f : in + total;

        const int rs = (int) ratioRing.size();
        ratioRing[(size_t) ratioPos] = std::pow (2.f, total / 12.f);
        const float targetRatio = ratioRing[(size_t) ((ratioPos - alignHops + rs) % rs)];
        ratioPos = (ratioPos + 1) % rs;
        ratioInc = (targetRatio - curRatio) / (float) hop;

        for (size_t i = 0; i < 12; ++i) keyHist[i].store (hist[i]);
    }

    double sr = 44100.0;
    PitchDetector detector;
    std::array<PsolaShifter, 2> shifters;
    std::vector<float> ring, frame;
    std::array<float, 8> ratioRing {};
    std::array<float, 12> hist {};
    std::array<float, 3> mHist {};
    Wander drift, rateWobble, depthWobble;
    uint32_t seed = 0x9E3779B9u;
    int frameLen = 0, ringPos = 0, decim = 1, decimCount = 0, hop = 256, hopCount = 0;
    int alignHops = 0, ratioPos = 0, voicedRun = 0;
    float decimAcc = 0.f, correction = 0.f, lastExtra = 0.f, curRatio = 1.f, ratioInc = 0.f, period = 0.f;
    float lastTarget = kNone, heldTime = 0.f, unvoicedTime = 1.f, vibPhase = 0.f;
};
