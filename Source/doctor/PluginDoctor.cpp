#include "PluginDoctor.h"
#include <algorithm>
#include <cmath>
#include <complex>

namespace tx::doctor
{

namespace
{
    constexpr double kPi = 3.14159265358979323846;
    using cd = std::complex<double>;

    int nextPow2 (int n) { int p = 1; while (p < n) p <<= 1; return p; }
    double dbToGain (double db) { return std::pow (10.0, db / 20.0); }
    float toDb (double g) { return (float) (20.0 * std::log10 (std::max (g, 1e-12))); }

    // Pasa la senal por el dispositivo (desde cero) en bloques de 256
    juce::AudioBuffer<float> run (Device& d, const juce::AudioBuffer<float>& in, const ExitFn& exit, double sr)
    {
        juce::AudioBuffer<float> buf (in);
        d.reset();
        const int n = buf.getNumSamples(), ch = buf.getNumChannels();
        float* ptrs[8] {};
        // Medio segundo de silencio antes de la señal: los suavizados de ganancia y de bypass de
        // una copia recien creada terminan sus rampas y no deforman el principio de la medida
        {
            juce::AudioBuffer<float> silence (ch, 256);
            for (int s = 0; s < (int) (0.5 * sr); s += 256)
            {
                silence.clear();
                d.process (silence);
            }
        }
        for (int s = 0; s < n; s += 256)
        {
            if (exit && (s & 0xffff) == 0 && exit()) break;
            const int len = std::min (256, n - s);
            for (int c = 0; c < ch; ++c) ptrs[c] = buf.getWritePointer (c) + s;
            juce::AudioBuffer<float> block (ptrs, ch, len);
            d.process (block);
        }
        return buf;
    }

    juce::AudioBuffer<float> sine (double sr, int channels, int n, double f, double amp, double startPhase = 0.0)
    {
        juce::AudioBuffer<float> b (channels, n);
        for (int i = 0; i < n; ++i)
        {
            const float v = (float) (amp * std::sin (startPhase + 2.0 * kPi * f * i / sr));
            for (int c = 0; c < channels; ++c) b.setSample (c, i, v);
        }
        return b;
    }

    // Amplitud de pico de una componente (DFT de un solo bin con ventana de Hann)
    double toneAmp (const float* x, int n, double f, double sr)
    {
        double re = 0.0, im = 0.0, wsum = 0.0;
        for (int i = 0; i < n; ++i)
        {
            const double w = 0.5 - 0.5 * std::cos (2.0 * kPi * i / (n - 1));
            const double ph = 2.0 * kPi * f * i / sr;
            re += w * x[i] * std::cos (ph);
            im += w * x[i] * std::sin (ph);
            wsum += w;
        }
        return 2.0 * std::sqrt (re * re + im * im) / wsum;
    }
}

void fft (std::vector<cd>& x, bool inverse)
{
    const size_t n = x.size();
    for (size_t i = 1, j = 0; i < n; ++i)
    {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap (x[i], x[j]);
    }
    for (size_t len = 2; len <= n; len <<= 1)
    {
        const double ang = 2.0 * kPi / (double) len * (inverse ? 1.0 : -1.0);
        const cd wl (std::cos (ang), std::sin (ang));
        for (size_t i = 0; i < n; i += len)
        {
            cd w (1.0, 0.0);
            for (size_t k = 0; k < len / 2; ++k)
            {
                const cd u = x[i + k], v = x[i + k + len / 2] * w;
                x[i + k] = u + v;
                x[i + k + len / 2] = u - v;
                w *= wl;
            }
        }
    }
    if (inverse)
        for (auto& v : x) v /= (double) n;
}

// ---------------------------------------------------------------------------
// Respuesta en frecuencia: barrido exponencial + division espectral regularizada; la respuesta
// al impulso se recorta alrededor de la latencia del dispositivo, asi la distorsion armonica
// (que el barrido exponencial deja antes del impulso principal) no contamina la medida.
Response measureResponse (Device& d, double sr, int channels, float levelDb, const ExitFn& exit)
{
    d.prepare (sr, channels);   // antes de leer la latencia: depende de la frecuencia de muestreo
    Response r;
    r.levelDb = levelDb;
    const double f1 = 10.0, f2 = std::min (22000.0, 0.48 * sr), T = 1.5;
    const int ns = (int) (T * sr), lat = std::max (0, d.latencySamples());
    const int tail = (int) (1.2 * sr);
    const int total = ns + tail + lat;
    const double amp = dbToGain (levelDb);
    const double L = T / std::log (f2 / f1);

    juce::AudioBuffer<float> in (channels, total);
    in.clear();
    const int fade = (int) (0.02 * sr);
    for (int i = 0; i < ns; ++i)
    {
        const double t = i / sr;
        double v = amp * std::sin (2.0 * kPi * f1 * L * (std::exp (t / L) - 1.0));
        if (i < fade) v *= 0.5 - 0.5 * std::cos (kPi * i / fade);
        if (i > ns - fade) v *= 0.5 - 0.5 * std::cos (kPi * (ns - i) / fade);
        for (int c = 0; c < channels; ++c) in.setSample (c, i, (float) v);
    }
    const auto out = run (d, in, exit, sr);
    if (exit && exit()) return r;

    const int N = nextPow2 (total);
    std::vector<cd> X ((size_t) N), Y ((size_t) N);
    for (int i = 0; i < total; ++i) { X[(size_t) i] = in.getSample (0, i); Y[(size_t) i] = out.getSample (0, i); }
    fft (X, false);
    fft (Y, false);
    double maxX = 0.0;
    for (auto& v : X) maxX = std::max (maxX, std::norm (v));
    const double eps = maxX * 1e-6;
    for (size_t k = 0; k < (size_t) N; ++k)
        Y[k] = Y[k] * std::conj (X[k]) / (std::norm (X[k]) + eps);
    fft (Y, true);   // respuesta al impulso

    // Ventana: 5 ms antes de la latencia y 1 s despues (con caidas suaves): cabe la cola de
    // realces de graves con polos muy bajos y la de reverbs cortas
    const int pre = (int) (0.005 * sr), post = (int) (1.0 * sr);
    const int M = nextPow2 (pre + post);
    std::vector<cd> h ((size_t) M);
    for (int i = 0; i < pre + post; ++i)
    {
        const int src = ((lat - pre + i) % N + N) % N;
        double w = 1.0;
        if (i < pre / 2) w = 0.5 - 0.5 * std::cos (kPi * i / (pre / 2));
        if (i > pre + post - post / 4) w = 0.5 + 0.5 * std::cos (kPi * (i - (pre + post - post / 4)) / (post / 4));
        h[(size_t) i] = Y[(size_t) src].real() * w;
    }
    fft (h, false);

    // Rejilla de 1/48 oct. con promedio en 1/24 oct.; la fase, sin el retardo de la ventana
    const double binHz = sr / M;
    for (double f = 20.0; f <= std::min (20000.0, 0.45 * sr); f *= std::pow (2.0, 1.0 / 48.0))
    {
        const double lo = f * std::pow (2.0, -1.0 / 48.0), hi = f * std::pow (2.0, 1.0 / 48.0);
        int k0 = (int) std::floor (lo / binHz), k1 = (int) std::ceil (hi / binHz);
        k0 = std::max (1, k0); k1 = std::min (M / 2 - 1, std::max (k0, k1));
        double p = 0.0;
        cd acc (0.0, 0.0);
        for (int k = k0; k <= k1; ++k)
        {
            const double w = 2.0 * kPi * k / M;
            const cd v = h[(size_t) k] * std::polar (1.0, w * pre);
            p += std::norm (v);
            acc += v;
        }
        r.freqHz.push_back ((float) f);
        r.magDb.push_back (toDb (std::sqrt (p / (k1 - k0 + 1))));
        r.phaseDeg.push_back ((float) (std::arg (acc) * 180.0 / kPi));
    }
    return r;
}

// ---------------------------------------------------------------------------
Harmonics measureHarmonics (Device& d, double sr, int channels, float freqHz, float levelDb, const ExitFn& exit)
{
    d.prepare (sr, channels);   // antes de leer la latencia: depende de la frecuencia de muestreo
    Harmonics hr;
    hr.freqHz = freqHz;
    hr.levelDb = levelDb;
    const int N = sr > 60000.0 ? 65536 : 32768;
    const int lat = std::max (0, d.latencySamples());
    const int total = (int) (0.5 * sr) + N + lat;
    const double amp = dbToGain (levelDb);
    const auto out = run (d, sine (sr, channels, total, freqHz, amp), exit, sr);
    if (exit && exit()) return hr;

    // Ventana Blackman-Harris de 4 terminos (lobulos laterales a -92 dB)
    std::vector<cd> X ((size_t) N);
    double wsum = 0.0;
    for (int i = 0; i < N; ++i)
    {
        const double a = 2.0 * kPi * i / (N - 1);
        const double w = 0.35875 - 0.48829 * std::cos (a) + 0.14128 * std::cos (2 * a) - 0.01168 * std::cos (3 * a);
        X[(size_t) i] = out.getSample (0, total - N + i) * w;
        wsum += w;
    }
    fft (X, false);
    const double binHz = sr / N;
    std::vector<double> mag ((size_t) N / 2);
    for (int k = 0; k < N / 2; ++k) mag[(size_t) k] = 2.0 * std::abs (X[(size_t) k]) / wsum;
    auto peakAmp = [&] (double f)
    {
        const int c = (int) std::round (f / binHz);
        double p = 0.0;
        for (int k = std::max (1, c - 4); k <= std::min (N / 2 - 1, c + 4); ++k) p += mag[(size_t) k] * mag[(size_t) k];
        return std::sqrt (p / 1.9761);   // energia de la ventana en +-4 bins (BH4) respecto al pico
    };
    const double a1 = peakAmp (freqHz);
    hr.gainDb = toDb (a1 / amp);
    double hsum = 0.0;
    for (int k = 2; k <= 10; ++k)
    {
        if (k * freqHz > 0.47 * sr) { hr.harmonicsDb.push_back (-150.0f); continue; }
        const double ak = peakAmp (k * freqHz);
        hr.harmonicsDb.push_back (toDb (ak / std::max (a1, 1e-12)));
        hsum += ak * ak;
    }
    hr.thdPercent = (float) (100.0 * std::sqrt (hsum) / std::max (a1, 1e-12));

    // Espectro para dibujar: maximo por punto de una rejilla logaritmica de 1/24 oct.
    for (double f = 20.0; f <= std::min (20000.0, 0.47 * sr); f *= std::pow (2.0, 1.0 / 24.0))
    {
        const int k0 = std::max (1, (int) (f * std::pow (2.0, -1.0 / 48.0) / binHz));
        const int k1 = std::min (N / 2 - 1, std::max (k0, (int) (f * std::pow (2.0, 1.0 / 48.0) / binHz)));
        double m = 0.0;
        for (int k = k0; k <= k1; ++k) m = std::max (m, mag[(size_t) k]);
        hr.spectrumFreq.push_back ((float) f);
        hr.spectrumDb.push_back (std::max (-150.0f, toDb (m)));
    }
    return hr;
}

// ---------------------------------------------------------------------------
// Curva de transferencia: senoidal continua que sube de -60 a +6 dBFS en pasos de 2 dB (250 ms cada uno)
Transfer measureTransfer (Device& d, double sr, int channels, float freqHz, const ExitFn& exit)
{
    d.prepare (sr, channels);   // antes de leer la latencia: depende de la frecuencia de muestreo
    Transfer t;
    t.freqHz = freqHz;
    const int step = (int) (0.25 * sr), meas = (int) (0.1 * sr), lat = std::max (0, d.latencySamples());
    std::vector<float> levels;
    for (float l = -60.0f; l <= 6.01f; l += 2.0f) levels.push_back (l);
    const int total = (int) levels.size() * step + lat;
    juce::AudioBuffer<float> in (channels, total);
    in.clear();
    double ph = 0.0;
    for (size_t s = 0; s < levels.size(); ++s)
    {
        const double a = dbToGain (levels[s]);
        for (int i = 0; i < step; ++i)
        {
            const float v = (float) (a * std::sin (ph));
            ph += 2.0 * kPi * freqHz / sr;
            for (int c = 0; c < channels; ++c) in.setSample (c, (int) s * step + i, v);
        }
    }
    const auto out = run (d, in, exit, sr);
    if (exit && exit()) return t;
    for (size_t s = 0; s < levels.size(); ++s)
    {
        const int start = (int) (s + 1) * step - meas + lat;
        const float* y = out.getReadPointer (0) + start;
        const double a1 = toneAmp (y, meas, freqHz, sr);
        double hs = 0.0;
        for (int k = 2; k <= 7; ++k)
            if (k * freqHz < 0.47 * sr) { const double ak = toneAmp (y, meas, k * freqHz, sr); hs += ak * ak; }
        t.inDb.push_back (levels[s]);
        t.outDb.push_back (toDb (a1));
        t.thdPercent.push_back ((float) (100.0 * std::sqrt (hs) / std::max (a1, 1e-12)));
    }
    return t;
}

// ---------------------------------------------------------------------------
// Respuesta dinamica: 0,6 s a nivel bajo, 1 s a nivel alto, 1,2 s a nivel bajo
Dynamics measureDynamics (Device& d, double sr, int channels, float freqHz, float lowDb, float highDb, const ExitFn& exit)
{
    d.prepare (sr, channels);   // antes de leer la latencia: depende de la frecuencia de muestreo
    Dynamics r;
    r.lowDb = lowDb;
    r.highDb = highDb;
    const int nLow1 = (int) (0.6 * sr), nHigh = (int) (1.0 * sr), nLow2 = (int) (1.2 * sr), lat = std::max (0, d.latencySamples());
    const int total = nLow1 + nHigh + nLow2 + lat;
    juce::AudioBuffer<float> in (channels, total);
    in.clear();
    const double aL = dbToGain (lowDb), aH = dbToGain (highDb);
    for (int i = 0; i < nLow1 + nHigh + nLow2; ++i)
    {
        const double a = (i >= nLow1 && i < nLow1 + nHigh) ? aH : aL;
        const float v = (float) (a * std::sin (2.0 * kPi * freqHz * i / sr));
        for (int c = 0; c < channels; ++c) in.setSample (c, i, v);
    }
    const auto out = run (d, in, exit, sr);
    if (exit && exit()) return r;

    // Envolventes en ventanas de 2 ms (nivel de pico equivalente de la senoidal = RMS + 3 dB)
    const int w = std::max (8, (int) (0.002 * sr));
    std::vector<float> gain;
    for (int s = 0; s + w <= nLow1 + nHigh + nLow2; s += w)
    {
        double ei = 0.0, eo = 0.0;
        for (int i = 0; i < w; ++i)
        {
            const double x = in.getSample (0, s + i), y = out.getSample (0, s + i + lat);
            ei += x * x; eo += y * y;
        }
        const float di = toDb (std::sqrt (2.0 * ei / w)), dout = toDb (std::sqrt (2.0 * eo / w));
        r.timeMs.push_back ((float) (1000.0 * s / sr));
        r.inDb.push_back (di);
        r.outDb.push_back (dout);
        gain.push_back (dout - di);
    }
    auto meanGain = [&] (double fromS, double toS)
    {
        double acc = 0.0; int k = 0;
        for (size_t i = 0; i < gain.size(); ++i)
            if (r.timeMs[i] >= fromS * 1000.0 && r.timeMs[i] < toS * 1000.0) { acc += gain[i]; ++k; }
        return k > 0 ? (float) (acc / k) : 0.0f;
    };
    const double tUp = nLow1 / sr, tDown = (nLow1 + nHigh) / sr, tEnd = (nLow1 + nHigh + nLow2) / sr;
    r.gainLowDb = meanGain (tUp - 0.1, tUp);
    r.gainHighDb = meanGain (tDown - 0.1, tDown);
    const float gainLow2 = meanGain (tEnd - 0.1, tEnd);
    const float delta = r.gainHighDb - r.gainLowDb;
    if (std::abs (delta) > 1.0f)
    {
        // Ataque: tiempo hasta recorrer el 90 % del cambio de ganancia tras el salto
        for (size_t i = 0; i < gain.size(); ++i)
            if (r.timeMs[i] >= tUp * 1000.0 && std::abs (gain[i] - r.gainLowDb) >= 0.9f * std::abs (delta))
            { r.attackMs = (float) (r.timeMs[i] - tUp * 1000.0); break; }
        const float back = gainLow2 - r.gainHighDb;
        for (size_t i = 0; i < gain.size(); ++i)
            if (r.timeMs[i] >= tDown * 1000.0 && std::abs (gain[i] - r.gainHighDb) >= 0.9f * std::abs (back))
            { r.releaseMs = (float) (r.timeMs[i] - tDown * 1000.0); break; }
    }
    return r;
}

} // namespace tx::doctor
