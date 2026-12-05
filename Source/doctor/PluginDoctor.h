#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <complex>
#include <functional>
#include <memory>
#include <vector>

namespace tx::doctor
{

/**
    Analizador interno de comportamiento (tipo «Plugin Doctor»): mide el propio plugin con
    señales de prueba, sin cargar ningún archivo.

    Cada plugin entrega un Device: una copia de su DSP con los ajustes actuales, sin interfaz
    ni host. Se crea en el hilo de mensajes y se mide en un hilo aparte.
*/
struct Device
{
    virtual ~Device() = default;
    virtual void prepare (double sampleRate, int numChannels) = 0;
    virtual void reset() = 0;
    virtual void process (juce::AudioBuffer<float>& buffer) = 0;   // en su sitio; bloques de hasta 256 muestras
    virtual int latencySamples() const = 0;
};

/** Lo que el plugin ofrece al analizador: qué se puede medir y cómo crear la copia. */
struct Host
{
    virtual ~Host() = default;
    virtual juce::StringArray targets() const = 0;                       // p. ej. "Cadena completa", "Compresor"...
    virtual std::unique_ptr<Device> createDevice (int target) = 0;     // hilo de mensajes: copia los ajustes actuales
    virtual double sampleRate() const = 0;
    virtual int numChannels() const { return 2; }
    /** Cambia cuando cambia cualquier ajuste del plugin (para volver a medir en vivo). 0 = no se sabe. */
    virtual juce::uint64 stateVersion() const { return 0; }
};

struct Response
{
    std::vector<float> freqHz, magDb, phaseDeg;   // rejilla logaritmica de 20 Hz a 20 kHz
    float levelDb = -18.0f;
};

struct Harmonics
{
    float freqHz = 1000.0f, levelDb = -18.0f;
    float gainDb = 0.0f, thdPercent = 0.0f;
    std::vector<float> harmonicsDb;               // 2o..10o respecto al fundamental (dB)
    std::vector<float> spectrumFreq, spectrumDb;  // espectro de salida (dBFS) para dibujar
};

struct Transfer
{
    std::vector<float> inDb, outDb, thdPercent;   // senoidal estable a cada nivel
    float freqHz = 1000.0f;
};

struct Dynamics
{
    std::vector<float> timeMs, inDb, outDb;       // envolventes (ventanas de 2 ms)
    float lowDb = -30.0f, highDb = -10.0f;
    float attackMs = -1.0f, releaseMs = -1.0f;    // -1: no hay cambio de ganancia apreciable
    float gainLowDb = 0.0f, gainHighDb = 0.0f;
};

// Medidas (bloqueantes: llamarlas desde un hilo aparte). shouldExit permite cancelarlas.
using ExitFn = std::function<bool()>;
Response measureResponse (Device&, double sr, int channels, float levelDb, const ExitFn& shouldExit = nullptr);
Harmonics measureHarmonics (Device&, double sr, int channels, float freqHz, float levelDb, const ExitFn& shouldExit = nullptr);
Transfer measureTransfer (Device&, double sr, int channels, float freqHz, const ExitFn& shouldExit = nullptr);
Dynamics measureDynamics (Device&, double sr, int channels, float freqHz, float lowDb, float highDb, const ExitFn& shouldExit = nullptr);

/** FFT compleja radix-2 en sitio (n potencia de 2). Propia para no depender de juce_dsp. */
void fft (std::vector<std::complex<double>>& x, bool inverse);

} // namespace tx::doctor
