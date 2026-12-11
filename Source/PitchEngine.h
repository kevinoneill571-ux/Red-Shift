#pragma once

#include <signalsmith-stretch/signalsmith-stretch.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace redShift
{
inline constexpr int minimumPitch = -24;
inline constexpr int maximumPitch = 24;
inline constexpr float formantRange = 12.0f;

// Formant correction. Off: the voice's formants move with the pitch (the classic shift).
// On: they stay where the original voice had them, then move by `shift` semitones on their own.
struct Formant
{
    bool on = false;
    float shift = 0.0f;
};

class PitchEngine
{
public:
    void prepare(double sampleRate, int channelCount, float pitch, Formant formant = {})
    {
        channels = channelCount;
        // A 100 ms analysis window resolves bass while the 12.5 ms hop
        // updates the spectrum frequently enough for transient material.
        stretch.configure(channels, static_cast<int>(sampleRate * 0.1),
                          static_cast<int>(sampleRate * 0.0125), true);
        latency = stretch.inputLatency() + stretch.outputLatency();
        // Formant analysis smooths the spectrum at the scale of a low voice's harmonics. Signalsmith's
        // automatic estimate tracks the input poorly once the pitch moves, so the formant knob lost
        // most of its effect at large shifts.
        stretch.setFormantBase(static_cast<float>(100.0 / sampleRate));
        delay.assign(static_cast<size_t>(latency * channels), 0.0f);
        // Update pitch independently of the host's callback size.
        pitchStep = static_cast<float>(48.0 * chunkSize / (sampleRate * 0.045));
        mixStep = static_cast<float>(1.0 / (sampleRate * 0.025));
        reset(pitch, formant);
    }

    void reset(float pitch, Formant formant = {})
    {
        stretch.reset();
        setShift(pitch, formant.on ? formant.shift : pitch);
        firstBlock = true;
        std::fill(delay.begin(), delay.end(), 0.0f);
        delayPosition = 0;
        chunkPosition = 0;
    }

    int latencySamples() const noexcept { return latency; }

    void process(float* const* buffer, int frames, float pitch, bool bypassed = false, Formant formant = {})
    {
        if (latency == 0 || frames == 0)
            return;

        // With no pitch change and the formants held at their original place, the output is the input.
        const bool unchanged = pitch == 0.0f && (!formant.on || formant.shift == 0.0f);
        const float wetTarget = bypassed || unchanged ? 0.0f : 1.0f;
        if (firstBlock)
        {
            wet = wetTarget;
            setShift(pitch, formant.on ? formant.shift : pitch);
            firstBlock = false;
        }
        for (int offset = 0; offset < frames;)
        {
            if (chunkPosition == 0)
            {
                // Formants glide at the pitch rate. When off they follow the pitch, so turning
                // correction on or off sweeps the formants instead of jumping.
                const float nextPitch = approach(currentPitch, pitch, pitchStep);
                setShift(nextPitch, approach(currentFormant, formant.on ? formant.shift : nextPitch, pitchStep));
            }

            const int count = std::min(frames - offset, chunkSize - chunkPosition);
            std::array<const float*, 2> input{};
            std::array<float*, 2> output{};
            for (int channel = 0; channel < channels; ++channel)
            {
                input[channel] = buffer[channel] + offset;
                output[channel] = shifted[channel].data();
            }
            stretch.process(input, count, output, count);

            for (int frame = 0; frame < count; ++frame)
            {
                wet = approach(wet, wetTarget, mixStep);
                for (int channel = 0; channel < channels; ++channel)
                {
                    auto& slot = delay[channel * latency + delayPosition];
                    auto& sample = buffer[channel][offset + frame];
                    const float dry = slot;
                    slot = sample;
                    sample = wet == 0.0f ? dry : std::lerp(dry, shifted[channel][frame], wet);
                }
                if (++delayPosition == latency)
                    delayPosition = 0;
            }

            offset += count;
            chunkPosition = (chunkPosition + count) % chunkSize;
        }
    }

private:
    static constexpr int chunkSize = 64;

    static float approach(float value, float target, float step) noexcept
    {
        return std::abs(target - value) <= step ? target : value + std::clamp(target - value, -step, step);
    }

    // `formant` is where the formants sit, in semitones from the original voice.
    void setShift(float pitch, float formant)
    {
        currentPitch = pitch;
        currentFormant = formant;
        stretch.setTransposeSemitones(pitch);
        if (formant == pitch)
            stretch.setFormantFactor(1.0f, false); // formants ride the pitch: no formant processing
        else
            stretch.setFormantSemitones(formant, true);
    }

    signalsmith::stretch::SignalsmithStretch<float> stretch{0x424c53};
    std::array<std::array<float, chunkSize>, 2> shifted{};
    std::vector<float> delay;
    int channels = 0;
    int latency = 0;
    int delayPosition = 0;
    int chunkPosition = 0;
    float currentPitch = 0.0f;
    float currentFormant = 0.0f;
    float wet = 0.0f;
    bool firstBlock = true;
    float pitchStep = 1.0f;
    float mixStep = 1.0f;
};
}
