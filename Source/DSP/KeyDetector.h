#pragma once
// Krumhansl-Kessler key finding on a pitch-class histogram of sung notes.
#include <cmath>

struct KeyEstimate { int root = 0; bool minor = false; float confidence = 0.f; float seconds = 0.f; };

inline KeyEstimate estimateKey (const float* hist)
{
    static const float major[12] = { 6.35f, 2.23f, 3.48f, 2.33f, 4.38f, 4.09f, 2.52f, 5.19f, 2.39f, 3.66f, 2.29f, 2.88f };
    static const float minor[12] = { 6.33f, 2.68f, 3.52f, 5.38f, 2.60f, 3.53f, 2.54f, 4.75f, 3.98f, 2.69f, 3.34f, 3.17f };
    KeyEstimate e;
    float mean = 0.f;
    for (int i = 0; i < 12; ++i) { e.seconds += hist[i]; }
    if (e.seconds <= 0.f) return e;
    mean = e.seconds / 12.f;

    float best = -2.f;
    for (int mode = 0; mode < 2; ++mode)
    {
        const float* prof = mode ? minor : major;
        float pm = 0.f;
        for (int i = 0; i < 12; ++i) pm += prof[i] / 12.f;
        for (int root = 0; root < 12; ++root)
        {
            float sxy = 0.f, sxx = 0.f, syy = 0.f;
            for (int i = 0; i < 12; ++i)
            {
                const float x = hist[(root + i) % 12] - mean, y = prof[i] - pm;
                sxy += x * y; sxx += x * x; syy += y * y;
            }
            const float r = sxy / std::sqrt (sxx * syy + 1e-12f);
            if (r > best) { best = r; e.root = root; e.minor = mode == 1; }
        }
    }
    e.confidence = best < 0.f ? 0.f : (best > 1.f ? 1.f : best);
    return e;
}
