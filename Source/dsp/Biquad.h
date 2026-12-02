#pragma once

#include <cmath>
#include <complex>
#include <vector>

namespace tx
{

/** Coeficientes de un biquad normalizados (a0 = 1). Formulas del "Audio EQ Cookbook" (R. Bristow-Johnson). */
struct BiquadCoeffs
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;

    static constexpr double pi = 3.14159265358979323846;

    static BiquadCoeffs peak (double sr, double f, double q, double gainDb)
    {
        const double A = std::pow (10.0, gainDb / 40.0), w = 2 * pi * f / sr, al = std::sin (w) / (2 * q), c = std::cos (w);
        return norm (1 + al * A, -2 * c, 1 - al * A, 1 + al / A, -2 * c, 1 - al / A);
    }

    static BiquadCoeffs lowShelf (double sr, double f, double gainDb)
    {
        const double A = std::pow (10.0, gainDb / 40.0), w = 2 * pi * f / sr, c = std::cos (w);
        const double al = std::sin (w) / 2 * std::sqrt (2.0), sA = 2 * std::sqrt (A) * al;
        return norm (A * ((A + 1) - (A - 1) * c + sA), 2 * A * ((A - 1) - (A + 1) * c), A * ((A + 1) - (A - 1) * c - sA),
                     (A + 1) + (A - 1) * c + sA, -2 * ((A - 1) + (A + 1) * c), (A + 1) + (A - 1) * c - sA);
    }

    static BiquadCoeffs highShelf (double sr, double f, double gainDb)
    {
        const double A = std::pow (10.0, gainDb / 40.0), w = 2 * pi * f / sr, c = std::cos (w);
        const double al = std::sin (w) / 2 * std::sqrt (2.0), sA = 2 * std::sqrt (A) * al;
        return norm (A * ((A + 1) + (A - 1) * c + sA), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - sA),
                     (A + 1) - (A - 1) * c + sA, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - sA);
    }

    static BiquadCoeffs highPass (double sr, double f, double q)
    {
        const double w = 2 * pi * f / sr, al = std::sin (w) / (2 * q), c = std::cos (w);
        return norm ((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + al, -2 * c, 1 - al);
    }

    static BiquadCoeffs lowPass (double sr, double f, double q)
    {
        const double w = 2 * pi * f / sr, al = std::sin (w) / (2 * q), c = std::cos (w);
        return norm ((1 - c) / 2, 1 - c, (1 - c) / 2, 1 + al, -2 * c, 1 - al);
    }

    // Paso banda con 0 dB en el pico (para detectores)
    static BiquadCoeffs bandPass (double sr, double f, double q)
    {
        const double w = 2 * pi * f / sr, al = std::sin (w) / (2 * q), c = std::cos (w);
        return norm (al, 0, -al, 1 + al, -2 * c, 1 - al);
    }

    // Respuesta en magnitud (dB) a la frecuencia f
    double magnitudeDb (double sr, double f) const
    {
        const std::complex<double> z = std::polar (1.0, -2 * pi * f / sr);
        const auto h = (b0 + b1 * z + b2 * z * z) / (1.0 + a1 * z + a2 * z * z);
        return 20.0 * std::log10 (std::max (1e-12, std::abs (h)));
    }

private:
    static BiquadCoeffs norm (double b0, double b1, double b2, double a0, double a1, double a2)
    {
        return { b0 / a0, b1 / a0, b2 / a0, a1 / a0, a2 / a0 };
    }
};

/** Biquad en forma directa transpuesta II, estado en doble precision, varios canales. */
class Biquad
{
public:
    void setChannels (int n) { s1.assign ((size_t) n, 0.0); s2.assign ((size_t) n, 0.0); }
    void reset() { std::fill (s1.begin(), s1.end(), 0.0); std::fill (s2.begin(), s2.end(), 0.0); }

    BiquadCoeffs c;
    bool active = true;

    inline float process (int ch, float xf)
    {
        const double x = xf;
        double& z1 = s1[(size_t) ch];
        double& z2 = s2[(size_t) ch];
        const double y = c.b0 * x + z1;
        z1 = c.b1 * x - c.a1 * y + z2;
        z2 = c.b2 * x - c.a2 * y;
        return (float) y;
    }

private:
    std::vector<double> s1, s2;
};

} // namespace tx
