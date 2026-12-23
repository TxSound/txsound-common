#include "assistant/AssistCore.h"
#include "dsp/KWeighting.h"
#include <algorithm>
#include <cstdio>

namespace tx::assist
{
std::string num (double v, int decimals)
{
    char b[64];
    std::snprintf (b, sizeof b, "%.*f", decimals, std::abs (v));
    std::string s (b);
    for (auto& c : s) if (c == '.') c = ',';
    const bool zero = s.find_first_of ("123456789") == std::string::npos;
    return v < 0.0 && ! zero ? "\xe2\x88\x92" + s : s;
}

std::string signedNum (double v, int decimals)
{
    const auto s = num (v, decimals);
    return v > 0.0 && s.find_first_of ("123456789") != std::string::npos ? "+" + s : s;
}

std::string hz (double f)
{
    return f >= 1000.0 ? num (f / 1000.0, std::abs (f / 1000.0 - std::round (f / 1000.0)) < 0.05 ? 0 : 1) + " kHz" : num (f, 0) + " Hz";
}

Take excerpt (const Take& t, double seconds)
{
    const int n = t.samples(), want = (int) (seconds * t.sampleRate);
    if (want <= 0 || n <= want) return t;

    // Por pasos de medio segundo, el tramo con mas energia
    const int hop = std::max (1, (int) (t.sampleRate * 0.5));
    std::vector<double> sum (1, 0.0);
    for (int a = 0; a < n; a += hop)
    {
        double e = 0.0;
        for (auto& c : t.main) for (int i = a; i < std::min (n, a + hop); ++i) e += (double) c[(size_t) i] * c[(size_t) i];
        for (auto& c : t.key)  for (int i = a; i < std::min (n, a + hop) && i < (int) c.size(); ++i) e += (double) c[(size_t) i] * c[(size_t) i];
        sum.push_back (sum.back() + e);
    }
    const size_t span = (size_t) std::max (1, want / hop);
    size_t best = 0;
    double most = -1.0;
    for (size_t i = 0; i + span < sum.size(); ++i)
        if (const double e = sum[i + span] - sum[i]; e > most * (1.0 + 1.0e-9)) { most = e; best = i; }

    const int from = std::min ((int) best * hop, n - want);
    Take out;
    out.sampleRate = t.sampleRate;
    out.origin = t.origin;
    out.fromFile = t.fromFile;
    for (auto& c : t.main) out.main.emplace_back (c.begin() + from, c.begin() + from + want);
    for (auto& c : t.key)  if ((int) c.size() >= from + want) out.key.emplace_back (c.begin() + from, c.begin() + from + want);
    return out;
}

float peakDb (const Audio& a)
{
    float p = 0.0f;
    for (auto& c : a) for (float x : c) p = std::max (p, std::abs (x));
    return gainToDb (p);
}

float rmsDb (const Audio& a)
{
    double s = 0.0;
    size_t n = 0;
    for (auto& c : a) { for (float x : c) s += (double) x * x; n += c.size(); }
    return n == 0 ? -200.0f : gainToDb ((float) std::sqrt (s / (double) n));
}

std::vector<float> frameLevels (const Audio& a, double sampleRate, double frameSeconds)
{
    std::vector<float> out;
    if (a.empty()) return out;
    const int n = (int) a[0].size(), frame = std::max (1, (int) std::lround (sampleRate * frameSeconds));
    for (int at = 0; at + frame <= n; at += frame)
    {
        double s = 0.0;
        for (auto& c : a) for (int i = at; i < at + frame; ++i) s += (double) c[(size_t) i] * c[(size_t) i];
        out.push_back (gainToDb ((float) std::sqrt (s / (double) (frame * a.size()))));
    }
    return out;
}

float percentile (std::vector<float> v, float p)
{
    if (v.empty()) return -200.0f;
    const auto k = (size_t) std::clamp ((int) std::lround (p * (float) (v.size() - 1)), 0, (int) v.size() - 1);
    std::nth_element (v.begin(), v.begin() + (std::ptrdiff_t) k, v.end());
    return v[k];
}

std::vector<double> weightedPower (const Audio& a, double sr, double frameSeconds, int delay)
{
    if (a.empty()) return {};
    const int n = (int) a[0].size(), frame = std::max (1, (int) std::lround (sr * frameSeconds));
    std::vector<double> out ((size_t) std::max (0, (n - delay) / frame), 0.0);
    for (auto& c : a)
    {
        tx::Biquad s, h;
        s.setChannels (1);
        h.setChannels (1);
        s.c = tx::kweight::shelf (sr);
        h.c = tx::kweight::highPass (sr);
        for (int i = 0; i < n; ++i)
        {
            const double y = h.process (0, s.process (0, c[(size_t) i]));
            if (const int f = i - delay; f >= 0 && f / frame < (int) out.size()) out[(size_t) (f / frame)] += y * y / frame;
        }
    }
    return out;
}
} // namespace tx::assist
