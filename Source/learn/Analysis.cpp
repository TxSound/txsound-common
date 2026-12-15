#include "Analysis.h"
#include "dsp/Biquad.h"
#include <algorithm>
#include <cmath>
#include <numeric>

namespace tx::learn
{
namespace
{
    constexpr double kPi = 3.14159265358979323846;

    template <typename T> T clampv (T v, T lo, T hi) { return std::min (hi, std::max (lo, v)); }

    // Butterworth de 4.o orden (dos biquads) aplicado sobre una copia
    std::vector<float> filter4 (const float* x, int n, double sr, double hpHz, double lpHz)
    {
        std::vector<float> y (x, x + n);
        auto run = [&] (const BiquadCoeffs& c)
        {
            Biquad b; b.setChannels (1); b.c = c;
            for (auto& v : y) v = b.process (0, v);
        };
        if (hpHz > 0.0 && hpHz < sr * 0.45)
        {
            run (BiquadCoeffs::highPass (sr, hpHz, 0.5412));
            run (BiquadCoeffs::highPass (sr, hpHz, 1.3066));
        }
        if (lpHz > 0.0 && lpHz < sr * 0.45)
        {
            run (BiquadCoeffs::lowPass (sr, lpHz, 0.5412));
            run (BiquadCoeffs::lowPass (sr, lpHz, 1.3066));
        }
        return y;
    }

    // Recta de minimos cuadrados: pendiente (por unidad de x), R^2 y error cuadratico (opcional)
    void linearFit (const float* y, int n, double dx, double& slope, double& r2, double* sse = nullptr)
    {
        double sx = 0, sy = 0, sxx = 0, sxy = 0, syy = 0;
        for (int i = 0; i < n; ++i)
        {
            const double xi = i * dx, yi = y[i];
            sx += xi; sy += yi; sxx += xi * xi; sxy += xi * yi; syy += yi * yi;
        }
        const double den = n * sxx - sx * sx;
        slope = den > 1.0e-12 ? (n * sxy - sx * sy) / den : 0.0;
        const double vy = n * syy - sy * sy;
        r2 = (den > 1.0e-12 && vy > 0.0) ? (n * sxy - sx * sy) * (n * sxy - sx * sy) / (den * vy) : 0.0;
        if (sse != nullptr)
            *sse = n > 0 ? std::max (0.0, (vy / n) * (1.0 - r2)) : 0.0;   // n * varianza residual
    }
}

float toDb (double a) { return a > 1.0e-10 ? (float) (20.0 * std::log10 (a)) : -200.0f; }

float percentile (std::vector<float> v, float pct)
{
    if (v.empty()) return -200.0f;
    const auto k = (size_t) clampv<long> (std::lround (pct / 100.0f * (float) (v.size() - 1)), 0L, (long) v.size() - 1);
    std::nth_element (v.begin(), v.begin() + (std::ptrdiff_t) k, v.end());
    return v[k];
}

//==============================================================================
std::vector<float> windowRmsDb (const float* x, int n, double sr, double windowMs, double hopMs)
{
    std::vector<float> out;
    const int w = std::max (1, (int) std::lround (sr * windowMs / 1000.0));
    const int hop = std::max (1, (int) std::lround (sr * hopMs / 1000.0));
    for (int s = 0; s + w <= n; s += hop)
    {
        double e = 0.0;
        for (int i = 0; i < w; ++i) e += (double) x[s + i] * x[s + i];
        out.push_back (toDb (std::sqrt (e / w)));
    }
    return out;
}

LevelStats levelStats (const float* x, int n, double sr, double windowMs)
{
    LevelStats r;
    r.seconds = n / sr;
    auto w = windowRmsDb (x, n, sr, windowMs, windowMs * 0.5);
    if (w.size() < 4) return r;

    float peak = 0.0f;
    for (int i = 0; i < n; ++i) peak = std::max (peak, std::abs (x[i]));
    r.peakDb = toDb (peak);
    r.noiseFloorDb = percentile (w, 5.0f);
    r.activeGateDb = std::max (r.noiseFloorDb + 10.0f, percentile (w, 95.0f) - 40.0f);

    std::vector<float> active;
    double e = 0.0;
    for (auto v : w)
        if (v > r.activeGateDb) { active.push_back (v); e += std::pow (10.0, v / 10.0); }
    if (active.empty()) return r;
    r.activeFraction = (float) active.size() / (float) w.size();
    r.activeRmsDb = (float) (10.0 * std::log10 (e / (double) active.size()));
    r.p10 = percentile (active, 10.0f);
    r.p50 = percentile (active, 50.0f);
    r.p90 = percentile (active, 90.0f);
    r.valid = true;
    return r;
}

//==============================================================================
TriggerLearn learnTrigger (const float* x, int n, double sr, double hpfHz, double lpfHz)
{
    TriggerLearn r;
    if (n < (int) (sr * 0.5)) return r;

    // Envolvente como la del detector: pico de |senal filtrada| en ~1,2 periodos del paso alto
    const auto f = filter4 (x, n, sr, hpfHz, lpfHz);
    const int hold = std::max ((int) (sr * 0.001), (int) (1.2 * sr / std::max (20.0, hpfHz)));
    const int frame = std::max (1, (int) std::lround (sr * 0.001));   // 1 ms
    const int frames = n / frame;
    std::vector<float> env ((size_t) frames, -200.0f);
    {
        std::vector<float> fm ((size_t) frames, 0.0f);   // maximo por trama de 1 ms
        for (int i = 0; i < frames * frame; ++i)
            fm[(size_t) (i / frame)] = std::max (fm[(size_t) (i / frame)], std::abs (f[(size_t) i]));
        const int holdFrames = std::max (1, hold / frame);
        for (int i = 0; i < frames; ++i)
        {
            float m = 0.0f;
            for (int k = std::max (0, i - holdFrames + 1); k <= i; ++k) m = std::max (m, fm[(size_t) k]);
            env[(size_t) i] = toDb (m);
        }
    }
    r.noiseFloorDb = percentile (env, 10.0f);

    // Picos con ataque: maximo local en +-15 ms y al menos 3 dB por encima del minimo de los
    // 50 ms anteriores (la cola del golpe previo, o el ruido): asi no cuentan las ondulaciones
    // de la cola ni el crecimiento lento de un bombo que se abre al bajar de tono
    struct Peak { int frame; float db; int onset; };
    std::vector<Peak> peaks;
    const int around = 15, riseWin = 50;
    for (int i = 1; i < frames; ++i)
    {
        const float v = env[(size_t) i];
        if (v < r.noiseFloorDb + 6.0f) continue;
        bool isMax = true;
        for (int k = std::max (0, i - around); k <= std::min (frames - 1, i + around) && isMax; ++k)
            if (k < i ? env[(size_t) k] >= v : env[(size_t) k] > v) isMax = false;   // meseta: cuenta la primera trama
        if (! isMax) continue;
        float lo = v;
        int loAt = i;
        for (int k = std::max (0, i - riseWin); k < i; ++k)
            if (env[(size_t) k] <= lo) { lo = env[(size_t) k]; loAt = k; }
        if (v - lo < 3.0f) continue;
        // Inicio: primera trama tras el minimo que recorre el 30 % de la subida (minimo 1,5 dB):
        // el maximo de un bombo puede llegar 20 ms despues, y las ondulaciones del ruido de
        // fondo no llegan a tanto
        const float onsetDb = lo + std::max (1.5f, 0.3f * (v - lo));
        int onset = loAt;
        while (onset < i && env[(size_t) onset] < onsetDb) ++onset;
        peaks.push_back ({ i, v, onset });
    }
    if (peaks.size() < 2) return r;

    // Dos grupos por nivel: golpes (arriba) y sangrado / ruido (abajo). Se busca desde los
    // golpes mas fuertes hacia abajo el primer hueco claro (8 dB o mas): un hueco mayor mas
    // abajo (entre el sangrado y el ruido) no debe meter el sangrado entre los golpes.
    std::vector<float> lv;
    for (auto& p : peaks) lv.push_back (p.db);
    std::sort (lv.begin(), lv.end());
    const size_t minHits = std::max<size_t> (2, (lv.size() + 4) / 5);   // al menos 2 y el 20 %
    size_t split = 0;                          // primer indice del grupo de golpes (0 = todos)
    for (size_t k = lv.size() - minHits; k >= 1; --k)
        if (lv[k] - lv[k - 1] >= 8.0f) { split = k; break; }
    r.weakestHitDb = lv[split];
    r.loudestHitDb = lv.back();
    r.strongestRejectedDb = split > 0 ? lv[split - 1] : -200.0f;
    const float below = split > 0 ? r.strongestRejectedDb : r.noiseFloorDb;
    r.separationDb = r.weakestHitDb - below;
    // Umbral a mitad del hueco (en dB), nunca a menos de 6 dB del ruido
    r.thresholdDb = split > 0 ? 0.5f * (r.weakestHitDb + r.strongestRejectedDb)
                              : std::max (r.noiseFloorDb + 6.0f, r.weakestHitDb - 6.0f);
    r.thresholdDb = std::max (r.thresholdDb, r.noiseFloorDb + 6.0f);

    std::vector<float> intervals;
    int64_t last = -1;
    for (auto& p : peaks)
    {
        if (p.db < r.thresholdDb) { ++r.rejected; continue; }
        const int64_t pos = (int64_t) p.onset * frame;
        if (last >= 0) intervals.push_back ((float) ((double) (pos - last) * 1000.0 / sr));
        r.hitPositions.push_back (pos);
        last = pos;
    }
    r.hits = (int) r.hitPositions.size();
    if (! intervals.empty())
    {
        r.minIntervalMs = *std::min_element (intervals.begin(), intervals.end());
        r.medianIntervalMs = percentile (intervals, 50.0f);
        // Redisparo: la mitad del golpe a golpe mas rapido de la toma (redobles y flams incluidos)
        r.retriggerMs = clampv (0.5f * r.minIntervalMs, 10.0f, 80.0f);
    }

    r.confidence = clampv ((r.separationDb - 3.0f) / 9.0f, 0.0f, 1.0f) * clampv ((float) r.hits / 8.0f, 0.0f, 1.0f);
    r.valid = r.hits >= 2;
    return r;
}

//==============================================================================
ReverbLearn learnReverb (const float* x, int n, double sr)
{
    ReverbLearn r;
    if (n < (int) (sr * 2.0)) return r;

    // Banda de voz y tramas de 10 ms cada 5 ms
    const auto f = filter4 (x, n, sr, 120.0, 6000.0);
    const double hopS = 0.005;
    const auto e = windowRmsDb (f.data(), n, sr, 10.0, hopS * 1000.0);
    const int m = (int) e.size();
    if (m < 50) return r;
    r.noiseFloorDb = percentile (e, 5.0f);

    // Caidas libres: desde un maximo local, bajada continua (se toleran 1,5 dB de rizado)
    // de al menos 20 dB y 80 ms, sin acercarse a menos de 8 dB del ruido
    std::vector<float> rts;
    const int fitLen = 12;                      // la cola se ajusta sobre 60 ms como minimo
    for (int i = 4; i + 20 < m; ++i)
    {
        const float top = e[(size_t) i];
        if (top < r.noiseFloorDb + 28.0f) continue;
        bool isMax = true;
        for (int k = i - 4; k <= i + 4 && isMax; ++k) if (e[(size_t) k] > top) isMax = false;
        if (! isMax) continue;

        int j = i;
        float runMin = top;
        while (j + 1 < m && e[(size_t) j + 1] <= runMin + 1.5f && e[(size_t) j + 1] > r.noiseFloorDb + 8.0f)
        {
            ++j;
            runMin = std::min (runMin, e[(size_t) j]);
        }
        const int len = j - i;
        if (len < 16 || top - runMin < 20.0f) { continue; }

        // Dos rectas: el escalon del sonido directo (de duracion variable: depende de D/R y de
        // como termina la fuente) y la cola de la sala. El codo es el que deja menos error; la
        // pendiente de la cola es la de la sala. Con ventanas cortas, el rizado del ruido sesgaria
        // la medida hacia caidas mas rapidas en salas largas.
        double bestErr = 1.0e30, tailSlope = 0.0, tailR2 = 0.0;
        for (int k = i + 1; k <= j + 1 - fitLen; ++k)
        {
            double s1, q1, e1 = 0.0, s2, q2, e2;
            if (k - i >= 2) linearFit (e.data() + i, k - i + 1, hopS, s1, q1, &e1);
            linearFit (e.data() + k, j + 1 - k, hopS, s2, q2, &e2);
            if (e1 + e2 < bestErr) { bestErr = e1 + e2; tailSlope = s2; tailR2 = q2; }
        }
        if (tailSlope < -5.0 && tailR2 > 0.8) rts.push_back ((float) (-60.0 / tailSlope));
        i = j;                                  // la siguiente caida empieza despues de esta
    }

    r.decays = (int) rts.size();
    if (r.decays < 2) return r;
    // Una caida no puede ser mas rapida que la de la sala, pero si mas lenta (la fuente
    // apagandose despacio): se toma la parte baja de la distribucion
    r.rtLow = percentile (rts, 10.0f);
    r.rtHigh = percentile (rts, 50.0f);
    r.rt60 = clampv (percentile (rts, 25.0f), 0.1f, 3.0f);
    const float spread = r.rtHigh / std::max (0.05f, r.rtLow);
    r.confidence = clampv ((float) r.decays / 8.0f, 0.0f, 1.0f) * clampv ((2.5f - spread) / 1.2f, 0.2f, 1.0f);
    r.valid = true;
    return r;
}

//==============================================================================
std::vector<float> trackPitch (const float* x, int n, double sr, double hopMs, float minHz, float maxHz)
{
    // Diezmado a ~24 kHz (las voces e instrumentos solistas no necesitan mas y YIN va 4 veces mas rapido)
    const int dec = std::max (1, (int) (sr / 20000.0));
    const double fs = sr / dec;
    std::vector<float> y;
    {
        const auto lp = dec > 1 ? filter4 (x, n, sr, 0.0, 0.4 * fs) : std::vector<float> (x, x + n);
        for (size_t i = 0; i < lp.size(); i += (size_t) dec) y.push_back (lp[i]);
    }
    const int ny = (int) y.size();
    const int minLag = std::max (2, (int) (fs / maxHz));
    const int maxLag = (int) std::ceil (fs / minHz);
    const int w = maxLag;
    const int hop = std::max (1, (int) std::lround (fs * hopMs / 1000.0));

    float peak = 0.0f;
    for (auto v : y) peak = std::max (peak, std::abs (v));
    const float gate = std::max (1.0e-3f, peak * 0.0056f);   // -45 dB del pico, y nunca por debajo de -60 dBFS

    std::vector<float> out;
    std::vector<double> d ((size_t) maxLag + 2), cm ((size_t) maxLag + 2);
    for (int s = 0; s + w + maxLag + 1 < ny; s += hop)
    {
        double e = 0.0;
        for (int i = 0; i < w; ++i) e += (double) y[(size_t) (s + i)] * y[(size_t) (s + i)];
        if (std::sqrt (e / w) < gate) { out.push_back (0.0f); continue; }

        d[0] = 0.0; cm[0] = 1.0;
        double run = 0.0;
        for (int tau = 1; tau <= maxLag + 1; ++tau)
        {
            double acc = 0.0;
            const float* a = y.data() + s;
            const float* b = a + tau;
            for (int i = 0; i < w; ++i) { const double df = a[i] - b[i]; acc += df * df; }
            d[(size_t) tau] = acc;
            run += acc;
            cm[(size_t) tau] = run > 0.0 ? acc * tau / run : 1.0;
        }
        int best = -1;
        for (int tau = minLag; tau <= maxLag; ++tau)
            if (cm[(size_t) tau] < 0.12)
            {
                while (tau + 1 <= maxLag && cm[(size_t) tau + 1] < cm[(size_t) tau]) ++tau;
                best = tau; break;
            }
        if (best < 0)
        {
            int g = minLag;
            for (int tau = minLag; tau <= maxLag; ++tau) if (cm[(size_t) tau] < cm[(size_t) g]) g = tau;
            if (cm[(size_t) g] < 0.25) best = g;
        }
        if (best < 0) { out.push_back (0.0f); continue; }

        // Interpolacion parabolica
        double t = best;
        if (best > 1 && best < maxLag)
        {
            const double a = cm[(size_t) best - 1], b = cm[(size_t) best], c = cm[(size_t) best + 1];
            const double den = a - 2 * b + c;
            if (den > 0.0) t += 0.5 * (a - c) / den;
        }
        out.push_back ((float) (fs / t));
    }
    return out;
}

KeyLearn learnKey (const float* x, int n, double sr)
{
    KeyLearn r;
    const double hopMs = 10.0;
    const auto f0 = trackPitch (x, n, sr, hopMs);

    // Notas en semitonos (MIDI fraccionario); peso 1 en notas estables, 0,3 en saltos y glissandos
    std::vector<float> midi, wts, hz;
    for (size_t i = 0; i < f0.size(); ++i)
    {
        if (f0[i] <= 0.0f) continue;
        const float mm = 69.0f + 12.0f * std::log2 (f0[i] / 440.0f);
        float wt = 0.3f;
        if (i > 0 && i + 1 < f0.size() && f0[i - 1] > 0.0f && f0[i + 1] > 0.0f)
        {
            const float a = 1200.0f * std::abs (std::log2 (f0[i] / f0[i - 1]));
            const float b = 1200.0f * std::abs (std::log2 (f0[i + 1] / f0[i]));
            if (a < 30.0f && b < 30.0f) wt = 1.0f;
        }
        midi.push_back (mm); wts.push_back (wt); hz.push_back (f0[i]);
    }
    r.voicedSeconds = (float) ((double) midi.size() * hopMs / 1000.0);
    if (midi.size() < 50) return r;           // menos de medio segundo con tono

    // Afinacion: media circular de la desviacion respecto a la rejilla de La 440 (el vibrato se anula)
    double cs = 0.0, sn = 0.0;
    for (size_t i = 0; i < midi.size(); ++i)
    {
        const double ang = 2.0 * kPi * (midi[i] - std::round (midi[i]));
        cs += wts[i] * std::cos (ang); sn += wts[i] * std::sin (ang);
    }
    r.tuningCents = (float) (std::atan2 (sn, cs) / (2.0 * kPi) * 100.0);
    r.referenceHz = 440.0f * std::pow (2.0f, r.tuningCents / 1200.0f);

    double total = 0.0;
    for (size_t i = 0; i < midi.size(); ++i)
    {
        const int note = (int) std::lround (midi[i] - r.tuningCents / 100.0f);
        r.chroma[(size_t) (((note % 12) + 12) % 12)] += wts[i];
        total += wts[i];
    }
    for (auto& c : r.chroma) c = (float) (c / total);

    r.f0Median = percentile (hz, 50.0f);
    r.f0Low = percentile (hz, 5.0f);
    r.f0High = percentile (hz, 95.0f);

    // Krumhansl-Kessler: correlacion con los perfiles mayor y menor en las 12 tonicas
    static const float major[12] { 6.35f, 2.23f, 3.48f, 2.33f, 4.38f, 4.09f, 2.52f, 5.19f, 2.39f, 3.66f, 2.29f, 2.88f };
    static const float minor[12] { 6.33f, 2.68f, 3.52f, 5.38f, 2.60f, 3.53f, 2.54f, 4.75f, 3.98f, 2.69f, 3.34f, 3.17f };
    auto corr = [&] (const float* prof, int root)
    {
        double mx = 0, mp = 0;
        for (int k = 0; k < 12; ++k) { mx += r.chroma[(size_t) k]; mp += prof[(k - root + 12) % 12]; }
        mx /= 12; mp /= 12;
        double sxy = 0, sxx = 0, syy = 0;
        for (int k = 0; k < 12; ++k)
        {
            const double a = r.chroma[(size_t) k] - mx, b = prof[(k - root + 12) % 12] - mp;
            sxy += a * b; sxx += a * a; syy += b * b;
        }
        return sxx > 0 && syy > 0 ? sxy / std::sqrt (sxx * syy) : 0.0;
    };
    double best = -2, second = -2;
    for (int mode = 0; mode < 2; ++mode)
        for (int root = 0; root < 12; ++root)
        {
            const double c = corr (mode ? minor : major, root);
            if (c > best)
            {
                second = best; r.secondRoot = r.root; r.secondMinor = r.minor;
                best = c; r.root = root; r.minor = mode == 1;
            }
            else if (c > second) { second = c; r.secondRoot = root; r.secondMinor = mode == 1; }
        }
    r.confidence = clampv ((float) (best - second) / 0.15f, 0.0f, 1.0f) * clampv (r.voicedSeconds / 6.0f, 0.0f, 1.0f);
    r.valid = best > 0.5;
    return r;
}

std::vector<float> scaleFit (const std::array<float, 12>& chroma, const std::vector<uint16_t>& masks)
{
    std::vector<float> out;
    for (auto m : masks)
    {
        float s = 0.0f;
        for (int k = 0; k < 12; ++k) if (m & (1u << k)) s += chroma[(size_t) k];
        out.push_back (s);
    }
    return out;
}

} // namespace tx::learn
