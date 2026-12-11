#pragma once
// Real-time TD-PSOLA pitch shifter with formant control.
// Pitch marks are locked to the waveform by cross-correlation; each grain spans the
// neighbouring marks with asymmetric Hann windows, so ratio 1 reconstructs perfectly.
// Re-spacing grains changes pitch while keeping formants; resampling grains moves formants.
#include <vector>
#include <array>
#include <cmath>
#include <cstdint>
#include <algorithm>

class PsolaShifter
{
public:
    static constexpr float kMaxFormantShift = 4.f;   // semitones either way

    void prepare (double sampleRate, float minHz)
    {
        maxPeriod = (int) std::ceil (sampleRate / minHz);
        unvoicedP = std::max (16, (int) (sampleRate * 0.005));
        const double fsMin = std::pow (2.0, -kMaxFormantShift / 12.0);
        delay = (int) std::ceil (maxPeriod / fsMin + 1.75 * maxPeriod) + 8;
        int size = 1;
        while (size < 2 * delay + 4 * maxPeriod) size <<= 1;
        in.assign ((size_t) size, 0.f);
        out.assign ((size_t) size, 0.f);
        mask = size - 1;
        writeIdx = 0;
        markCount = 0;
        pushMark (0, false);
        synthT = (double) delay;
    }

    int latency() const { return delay; }

    // ratio: pitch factor; period: input period in samples (<= 1 = unvoiced); formant: factor
    float process (float x, float ratio, float period, float formant)
    {
        const int64_t n = writeIdx;
        in[(size_t) (n & mask)] = x;
        ++writeIdx;
        updateMarks (period);

        for (;;)
        {
            const int64_t k = nearestMark (synthT - delay);
            if (synthT - halfLeft (k) / formant >= (double) n + 1.0) break;
            addGrain (k, ratio, formant, n);
        }

        const float y = out[(size_t) (n & mask)];
        out[(size_t) (n & mask)] = 0.f;
        return y;
    }

private:
    static constexpr int kMarks = 512;

    float at (int64_t i) const { return in[(size_t) (i & mask)]; }

    float read (double pos) const
    {
        const auto i = (int64_t) std::floor (pos);
        const float t = (float) (pos - (double) i);
        const float xm1 = at (i - 1), x0 = at (i), x1 = at (i + 1), x2 = at (i + 2);
        const float c1 = 0.5f * (x1 - xm1);
        const float c2 = xm1 - 2.5f * x0 + 2.f * x1 - 0.5f * x2;
        const float c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
        return ((c3 * t + c2) * t + c1) * t + x0;
    }

    int64_t markPos (int64_t k) const   { return marks[(size_t) (k & (kMarks - 1))]; }
    bool markVoiced (int64_t k) const   { return voicedFlags[(size_t) (k & (kMarks - 1))]; }
    int64_t oldestMark() const          { return std::max<int64_t> (0, markCount - kMarks + 1); }
    double clampP (int64_t d) const     { return (double) std::clamp<int64_t> (d, 8, maxPeriod); }
    double halfLeft (int64_t k) const   { return k > oldestMark() ? clampP (markPos (k) - markPos (k - 1)) : (double) unvoicedP; }
    double halfRight (int64_t k) const  { return k + 1 < markCount ? clampP (markPos (k + 1) - markPos (k)) : halfLeft (k); }

    void pushMark (int64_t pos, bool voiced)
    {
        marks[(size_t) (markCount & (kMarks - 1))] = pos;
        voicedFlags[(size_t) (markCount & (kMarks - 1))] = voiced;
        ++markCount;
    }

    void updateMarks (float period)
    {
        const bool voiced = period > 1.f;
        const int P = voiced ? std::clamp ((int) std::lround (period), 8, maxPeriod) : unvoicedP;
        for (;;)
        {
            const int64_t last = markPos (markCount - 1);
            const bool lastVoiced = markVoiced (markCount - 1);
            const int64_t expected = last + P;
            int R = 0, L = 0;
            if (voiced) { if (lastVoiced) { R = std::min (P / 8, 24); L = std::min (P / 2, 128); } else R = P / 4; }
            if (expected + R + L / 2 + 3 > writeIdx) break;
            int64_t pos = expected;
            if (voiced) pos = lastVoiced ? refine (last, expected, R, L) : peak (expected, R);
            pushMark (std::max (pos, last + 8), voiced);
        }
    }

    int64_t refine (int64_t last, int64_t expected, int R, int L) const
    {
        int64_t best = expected;
        float bestScore = -1e30f;
        for (int k = -R; k <= R; ++k)
        {
            const int64_t c = expected + k;
            float ab = 0.f, bb = 1e-9f;
            for (int j = -L / 2; j < L / 2; ++j) { const float a = at (last + j), b = at (c + j); ab += a * b; bb += b * b; }
            const float score = ab / std::sqrt (bb);
            if (score > bestScore) { bestScore = score; best = c; }
        }
        return best;
    }

    int64_t peak (int64_t expected, int R) const
    {
        int64_t best = expected;
        float bestVal = -1.f;
        for (int64_t i = expected - R; i <= expected + R; ++i)
            if (std::abs (at (i)) > bestVal) { bestVal = std::abs (at (i)); best = i; }
        return best;
    }

    int64_t nearestMark (double tau) const
    {
        int64_t k = markCount - 1;
        const int64_t oldest = oldestMark();
        while (k > oldest && (double) markPos (k) > tau) --k;
        if (k + 1 < markCount && std::abs ((double) markPos (k + 1) - tau) < std::abs ((double) markPos (k) - tau)) ++k;
        return k;
    }

    void addGrain (int64_t k, float ratio, float fs, int64_t n)
    {
        const double a = (double) markPos (k);
        const double L = halfLeft (k), R = halfRight (k);
        const double lo = L / fs, ro = R / fs;
        const float r = markVoiced (k) ? ratio : 1.f;       // don't pitch noise
        const float gain = std::clamp (fs / r, 0.25f, 4.f);
        const double maxSrc = (double) (writeIdx - 3);
        const int64_t jEnd = (int64_t) std::ceil (synthT + ro) - 1;
        for (int64_t j = std::max<int64_t> (n, (int64_t) std::floor (synthT - lo) + 1); j <= jEnd; ++j)
        {
            const double d = (double) j - synthT;
            const double u = d < 0.0 ? d / lo : d / ro;
            if (u <= -1.0 || u >= 1.0) continue;
            const float w = 0.5f + 0.5f * (float) std::cos (3.141592653589793 * u);
            out[(size_t) (j & mask)] += gain * w * read (std::min (a + d * fs, maxSrc));
        }
        synthT += R / r;
    }

    std::vector<float> in, out;
    std::array<int64_t, kMarks> marks {};
    std::array<bool, kMarks> voicedFlags {};
    int64_t mask = 0, writeIdx = 0, markCount = 0;
    double synthT = 0.0;
    int maxPeriod = 0, unvoicedP = 0, delay = 0;
};
