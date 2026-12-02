#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

/**
    VU de aguja con escala clasica de -20 a +3 VU.
    La posicion de la aguja es proporcional a la tension (no a los dB),
    como en un VU real; por eso la zona de 0 VU ocupa la mayor parte del arco.
    El valor ya llega integrado (unos 300 ms) desde el procesador.
*/
class NeedleVu : public juce::Component
{
public:
    explicit NeedleVu (juce::String channelLabel = {}) : label (std::move (channelLabel)) {}
    void setValueVu (float vu);
    void paint (juce::Graphics&) override;

private:
    static float position (float vu);   // 0..1 a lo largo del arco
    float display = -20.0f;
    float velocity = 0.0f;
    juce::String label;
};
