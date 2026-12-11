#pragma once
// YIN pitch detector (de Cheveigné & Kawahara, 2002). Pure C++, no JUCE needed.
#include <vector>
#include <cmath>
#include <algorithm>

class PitchDetector
{
public:
    struct Result { float hz = 0.f; bool voiced = false; float clarity = 0.f; };

    void prepare (double sampleRate, float minHz, float maxHz)
    {
        sr     = sampleRate;
        tauMin = std::max (2, (int) (sr / maxHz));
        tauMax = (int) std::ceil (sr / minHz);
        window = (int) std::lround (sr * 0.021);   // ~21 ms integration window
        diff.assign ((size_t) tauMax + 2, 0.f);
    }

    int frameSize() const { return window + tauMax + 2; }

    // x must hold frameSize() samples, oldest first.
    Result analyse (const float* x)
    {
        // Silence gate (~ -50 dBFS) on the newest window
        double energy = 0.0;
        for (int j = frameSize() - window; j < frameSize(); ++j) energy += (double) x[j] * x[j];
        if (std::sqrt (energy / window) < 0.003) return {};

        // Difference function
        for (int tau = 1; tau <= tauMax + 1; ++tau)
        {
            const float* b = x + tau;
            float s0 = 0, s1 = 0, s2 = 0, s3 = 0;   // split accumulators = faster
            int j = 0;
            for (; j + 3 < window; j += 4)
            {
                const float d0 = x[j] - b[j],     d1 = x[j+1] - b[j+1];
                const float d2 = x[j+2] - b[j+2], d3 = x[j+3] - b[j+3];
                s0 += d0*d0; s1 += d1*d1; s2 += d2*d2; s3 += d3*d3;
            }
            for (; j < window; ++j) { const float d = x[j] - b[j]; s0 += d*d; }
            diff[(size_t) tau] = s0 + s1 + s2 + s3;
        }

        // Cumulative mean normalised difference
        float running = 0.f;
        diff[0] = 1.f;
        for (int tau = 1; tau <= tauMax + 1; ++tau)
        {
            running += diff[(size_t) tau];
            diff[(size_t) tau] = running > 0.f ? diff[(size_t) tau] * (float) tau / running : 1.f;
        }

        // First dip under threshold, then walk to its bottom
        int best = -1;
        for (int tau = tauMin; tau <= tauMax; ++tau)
        {
            if (diff[(size_t) tau] < threshold)
            {
                while (tau + 1 <= tauMax && diff[(size_t) tau + 1] < diff[(size_t) tau]) ++tau;
                best = tau;
                break;
            }
        }
        if (best < 0) return {};

        // Parabolic interpolation for sub-sample accuracy
        const float a = diff[(size_t) best - 1], b = diff[(size_t) best], c = diff[(size_t) best + 1];
        const float denom = a + c - 2.f * b;
        const float shift = std::abs (denom) > 1e-9f ? std::clamp (0.5f * (a - c) / denom, -0.5f, 0.5f) : 0.f;
        return { (float) (sr / (best + shift)), true, 1.f - std::min (1.f, b) };
    }

private:
    double sr = 44100.0;
    int tauMin = 2, tauMax = 600, window = 1000;
    float threshold = 0.15f;
    std::vector<float> diff;
};
