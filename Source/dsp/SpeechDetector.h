#pragma once

#include "Biquad.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace tx
{

/**
    Detector de voz (dialogo) para la medida de sonoridad con puerta de dialogo.

    No es el Dialogue Intelligence de Dolby: es un detector propio basado en tres rasgos
    clasicos de la voz hablada, medidos sobre la banda 150 Hz - 3,8 kHz diezmada a ~8 kHz:
      - Modulacion silabica: la envolvente de energia (tramas de 10 ms) tiene mucha energia
        entre 2 y 8 Hz (silabas) frente al resto del espectro de modulacion (1-25 Hz).
      - Sonoridad (voicing) intermitente: tramas periodicas (NSDF > 0,55 con f0 de 70-400 Hz)
        alternadas con tramas no periodicas (consonantes y pausas). La musica tonal sostenida
        es casi toda periodica; el ruido, casi nada.
      - Dinamica de corto plazo: diferencia p90 - p10 de la envolvente en 1 s.
    Decide cada 100 ms sobre el ultimo segundo, con retencion de 400 ms.
    Todo se reserva en prepare(); process() no reserva memoria.
*/
class SpeechDetector
{
public:
    void prepare (double sampleRate)
    {
        fs = sampleRate;
        decim = std::max (1, (int) std::lround (fs / 8000.0));
        fd = fs / decim;
        frameLen = std::max (16, (int) std::lround (fd * 0.01));
        win = std::max (64, (int) std::lround (fd * 0.032));
        minLag = std::max (2, (int) std::floor (fd / 400.0));
        maxLag = std::min (win - 8, (int) std::ceil (fd / 70.0));

        hp1.setChannels (1); hp1.c = BiquadCoeffs::highPass (fs, 150.0, 0.7071);
        lp1.setChannels (1); lp1.c = BiquadCoeffs::lowPass (fs, 3600.0, 0.5412);
        lp2.setChannels (1); lp2.c = BiquadCoeffs::lowPass (fs, 3600.0, 1.3065);
        ring.assign ((size_t) win * 2, 0.0f);
        reset();
    }

    void reset()
    {
        hp1.reset(); lp1.reset(); lp2.reset();
        std::fill (ring.begin(), ring.end(), 0.0f);
        ringPos = decimCount = frameCount = 0;
        frameEnergy = 0.0;
        env.fill (-100.0f);
        voiced.fill (false);
        frames = 0;
        hold = streak = 0;
        speech = false;
        lastScore = 0.0f;
    }

    /** Muestra mono (suma de canales). Devuelve true cuando se ha tomado una decision nueva (cada 100 ms). */
    inline bool processSample (float x)
    {
        const float y = lp2.process (0, lp1.process (0, hp1.process (0, x)));
        if (++decimCount < decim) return false;
        decimCount = 0;

        ring[(size_t) ringPos] = y;
        ring[(size_t) (ringPos + win)] = y;
        ringPos = (ringPos + 1) % win;
        frameEnergy += (double) y * y;
        if (++frameCount < frameLen) return false;

        finishFrame();
        return frames % 10 == 0;
    }

    bool isSpeech() const { return speech; }
    float getScore() const { return lastScore; }
    float getModulation() const { return lastMod; }
    float getVoicedFraction() const { return lastVoiced; }
    float getDynamics() const { return lastDyn; }
    float getSwitchRate() const { return lastSwitch; }

private:
    static constexpr int numFrames = 100;   // 1 s de tramas de 10 ms

    void finishFrame()
    {
        const float e = (float) (10.0 * std::log10 (frameEnergy / frameCount + 1e-12));
        frameCount = 0;
        frameEnergy = 0.0;

        const int idx = frames % numFrames;
        env[(size_t) idx] = e;
        voiced[(size_t) idx] = e > -60.0f && isPeriodic();
        ++frames;

        if (frames % 10 == 0 && frames >= numFrames / 2)
            decide();
    }

    bool isPeriodic() const
    {
        const float* w = ring.data() + ringPos;   // ventana contigua de 'win' muestras
        const int n = win - maxLag;
        float best = 0.0f;
        for (int lag = minLag; lag <= maxLag; ++lag)
        {
            double r = 0.0, m = 0.0;
            for (int i = 0; i < n; ++i)
            {
                const float a = w[i], b = w[i + lag];
                r += (double) a * b;
                m += (double) a * a + (double) b * b;
            }
            if (m > 1e-12) best = std::max (best, (float) (2.0 * r / m));
        }
        return best > 0.55f;
    }

    void decide()
    {
        const int count = std::min (frames, numFrames);
        std::array<float, numFrames> e {};
        float emax = -100.0f;
        for (int k = 0; k < count; ++k)
        {
            e[(size_t) k] = env[(size_t) ((frames - count + k) % numFrames)];
            emax = std::max (emax, e[(size_t) k]);
        }

        bool decision = false;
        lastScore = 0.0f;
        if (emax > -55.0f)
        {
            int active = 0, vo = 0;
            for (int k = 0; k < count; ++k)
            {
                const int i = (frames - count + k) % numFrames;
                e[(size_t) k] = std::max (e[(size_t) k], emax - 40.0f);
                if (e[(size_t) k] > emax - 30.0f) { ++active; if (voiced[(size_t) i]) ++vo; }
            }
            const float voicedFrac = active > 0 ? (float) vo / (float) active : 0.0f;

            // Alternancia sonora / sorda por segundo (silabas: consonante -> vocal -> ...)
            int changes = 0;
            for (int k = 1; k < count; ++k)
                changes += voiced[(size_t) ((frames - count + k) % numFrames)] != voiced[(size_t) ((frames - count + k - 1) % numFrames)];
            const float switchRate = (float) changes * (float) numFrames / (float) count;

            // Espectro de modulacion de la envolvente (resolucion 1 Hz con 1 s de tramas)
            float mean = 0.0f;
            for (int k = 0; k < count; ++k) mean += e[(size_t) k];
            mean /= (float) count;
            double syll = 0.0, total = 0.0;
            for (int m = 1; m <= 25; ++m)
            {
                double re = 0.0, im = 0.0;
                for (int k = 0; k < count; ++k)
                {
                    const double ph = 2.0 * 3.14159265358979323846 * m * k / count;
                    re += (e[(size_t) k] - mean) * std::cos (ph);
                    im -= (e[(size_t) k] - mean) * std::sin (ph);
                }
                const double p = re * re + im * im;
                total += p;
                if (m >= 2 && m <= 8) syll += p;
            }
            const float modRatio = total > 1e-9 ? (float) (syll / total) : 0.0f;

            std::array<float, numFrames> s = e;
            std::sort (s.begin(), s.begin() + count);
            const float dyn = s[(size_t) (count * 9 / 10)] - s[(size_t) (count / 10)];

            // Puntuacion 0..1 de cada rasgo
            auto ramp = [] (float x, float lo, float hi) { return std::clamp ((x - lo) / (hi - lo), 0.0f, 1.0f); };
            const float sMod = ramp (modRatio, 0.4f, 0.75f);
            const float sVoice = std::min (ramp (voicedFrac, 0.15f, 0.35f), 1.0f - ramp (voicedFrac, 0.85f, 0.97f));
            const float sDyn = ramp (dyn, 4.0f, 9.0f);
            lastMod = modRatio; lastVoiced = voicedFrac; lastDyn = dyn; lastSwitch = switchRate;
            lastScore = sMod * 0.45f + sDyn * 0.50f + sVoice * 0.05f;
            decision = lastScore > 0.5f && sVoice > 0.0f;
        }

        // Arranque con dos decisiones seguidas; retencion de 300 ms
        streak = decision ? streak + 1 : 0;
        if (streak >= 2 || (speech && decision)) { speech = true; hold = 3; }
        else if (hold > 0) --hold;
        else speech = false;
    }

    double fs = 48000.0, fd = 8000.0;
    int decim = 6, frameLen = 80, win = 256, minLag = 20, maxLag = 114;
    Biquad hp1, lp1, lp2;
    std::vector<float> ring;
    int ringPos = 0, decimCount = 0, frameCount = 0;
    double frameEnergy = 0.0;
    std::array<float, numFrames> env {};
    std::array<bool, numFrames> voiced {};
    int frames = 0, hold = 0, streak = 0;
    bool speech = false;
    float lastSwitch = 0.0f, lastScore = 0.0f, lastMod = 0.0f, lastVoiced = 0.0f, lastDyn = 0.0f;
};

} // namespace tx
