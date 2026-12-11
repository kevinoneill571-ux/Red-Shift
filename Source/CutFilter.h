#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace redShift
{
inline constexpr float lowCutDefault = 80.0f;
inline constexpr float highCutDefault = 12000.0f;

// Two-pole Butterworth response using a topology-preserving state-variable filter.
class CutFilter
{
public:
    enum class Mode { lowCut, highCut };

    explicit CutFilter(Mode response) : mode(response) {}

    void prepare(double rate)
    {
        sampleRate = rate;
        transitionSamples = std::max(1, static_cast<int>(0.015 * rate));
        mixStep = 1.0 / transitionSamples;
        reset();
    }

    void reset()
    {
        states = {};
        cutoffSamplesLeft = 0;
        firstBlock = true;
    }

    void process(float* const* audio, int frames, int channels, float frequency, bool enabled)
    {
        if (frames == 0)
            return;

        const double nyquist = sampleRate * 0.5;
        const bool hasEffect = mode == Mode::lowCut ? frequency > 0.0f : frequency < nyquist;
        const double targetMix = enabled && hasEffect ? 1.0 : 0.0;
        const double targetCutoff = std::clamp<double>(frequency, 1.0, nyquist * 0.998);

        if (firstBlock)
        {
            cutoff = targetCutoff;
            previousTarget = targetCutoff;
            updateCoefficients();
            mix = targetMix;
            firstBlock = false;
        }
        if (targetCutoff != previousTarget)
        {
            cutoffSamplesLeft = transitionSamples;
            cutoffIncrement = (targetCutoff - cutoff) / cutoffSamplesLeft;
            previousTarget = targetCutoff;
        }

        constexpr auto damping = std::numbers::sqrt2;
        for (int i = 0; i < frames; ++i)
        {
            if (cutoffSamplesLeft > 0)
            {
                cutoff = --cutoffSamplesLeft == 0 ? targetCutoff : cutoff + cutoffIncrement;
                updateCoefficients();
            }
            mix += std::clamp(targetMix - mix, -mixStep, mixStep);
            for (int channel = 0; channel < channels; ++channel)
            {
                auto& state = states[channel];
                auto& sample = audio[channel][i];
                const double dry = sample;
                const double difference = dry - state.second;
                const double band = a1 * state.first + a2 * difference;
                const double low = state.second + a2 * state.first + a3 * difference;
                state.first = 2.0 * band - state.first;
                state.second = 2.0 * low - state.second;

                // Keep the filter warm while off, and leave the signal bit-exact.
                if (mix != 0.0)
                {
                    const double filtered = mode == Mode::lowCut ? dry - damping * band - low : low;
                    sample = static_cast<float>(std::lerp(dry, filtered, mix));
                }
            }
        }
    }

private:
    void updateCoefficients()
    {
        const double g = std::tan(std::numbers::pi * cutoff / sampleRate);
        a1 = 1.0 / (1.0 + g * (g + std::numbers::sqrt2));
        a2 = g * a1;
        a3 = g * a2;
    }

    struct State { double first = 0.0, second = 0.0; };

    const Mode mode;
    std::array<State, 2> states{};
    double sampleRate = 48000.0;
    double mixStep = 1.0;
    int transitionSamples = 720;
    int cutoffSamplesLeft = 0;
    double mix = 0.0;
    double cutoff = 0.0;
    double previousTarget = 0.0;
    double cutoffIncrement = 0.0;
    double a1 = 0.0, a2 = 0.0, a3 = 0.0;
    bool firstBlock = true;
};
}
