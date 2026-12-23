#pragma once

#include <atomic>
#include <juce_audio_processors/juce_audio_processors.h>

namespace tx
{
/** Sabe si el transporte del DAW esta en marcha, para no ensenar carteles mientras suena.
    update() en processBlock; isPlaying() desde la interfaz. */
class TransportWatch
{
public:
    void update (juce::AudioPlayHead* head) noexcept
    {
        bool p = false;
        if (head != nullptr)
            if (const auto pos = head->getPosition())
                p = pos->getIsPlaying() || pos->getIsRecording();
        playing.store (p, std::memory_order_relaxed);
        stamp.store (juce::Time::getMillisecondCounter(), std::memory_order_relaxed);
    }

    /** Si el DAW deja de llamar al plugin (parado), a los 0,5 s cuenta como parado. */
    bool isPlaying() const noexcept
    {
        return playing.load (std::memory_order_relaxed)
            && juce::Time::getMillisecondCounter() - stamp.load (std::memory_order_relaxed) < 500;
    }

private:
    std::atomic<bool> playing { false };
    std::atomic<juce::uint32> stamp { 0 };
};
} // namespace tx
