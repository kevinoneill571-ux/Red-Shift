#include "CutFilter.h"

#include <cstdlib>
#include <iostream>
#include <numeric>
#include <string_view>
#include <vector>

namespace
{
using redShift::CutFilter;

void check(bool condition, std::string_view message)
{
    if (!condition)
    {
        std::cerr << message << '\n';
        std::exit(1);
    }
}

std::vector<float> tone(int rate, float frequency, float phase = 0.0f)
{
    std::vector<float> audio(rate / 4);
    for (int i = 0; i < static_cast<int>(audio.size()); ++i)
        audio[i] = static_cast<float>(0.5 * std::sin(2.0 * std::numbers::pi * i * frequency / rate + phase));
    return audio;
}

double gain(CutFilter::Mode mode, int rate, float cutoff, float frequency)
{
    CutFilter filter(mode);
    filter.prepare(rate);
    auto left = tone(rate, frequency);
    auto right = tone(rate, frequency, 0.4f);
    const auto input = left;
    float* audio[] = {left.data(), right.data()};
    filter.process(audio, static_cast<int>(left.size()), 2, cutoff, true);
    const auto power = [](const auto& samples)
    {
        const auto start = samples.begin() + samples.size() / 2;
        return std::inner_product(start, samples.end(), start, 0.0);
    };
    const auto leftGain = std::sqrt(power(left) / power(input));
    const auto rightGain = std::sqrt(power(right) / power(tone(rate, frequency, 0.4f)));
    check(std::abs(leftGain - rightGain) < 0.002, "Filter response differs by channel");
    return leftGain;
}

void checkBypass(CutFilter::Mode mode, int rate, float cutoff, bool enabled)
{
    CutFilter filter(mode);
    filter.prepare(rate);
    const auto source = tone(rate, 1500);
    auto samples = source;
    float* audio[] = {samples.data()};
    filter.process(audio, static_cast<int>(samples.size()), 1, cutoff, enabled);
    check(samples == source, "Disabled or neutral filter changed the input");
}

void checkTransitions(CutFilter::Mode mode, int rate, float high, float low)
{
    CutFilter filter(mode);
    filter.prepare(rate);
    const auto source = tone(rate, 1500);
    auto audio = source;
    for (int start = 0, block = 0; start < static_cast<int>(audio.size()); ++block)
    {
        const int count = std::min(73, static_cast<int>(audio.size()) - start);
        float* samples[] = {audio.data() + start};
        filter.process(samples, count, 1, block % 2 == 0 ? high : low, block % 3 == 0);
        start += count;
    }
    check(std::all_of(audio.begin(), audio.end(), [](float sample)
          { return std::isfinite(sample) && std::abs(sample) < 1.0f; }),
          "Filter automation produced non-finite output or a level spike");

    audio = source;
    float* samples[] = {audio.data()};
    filter.process(samples, static_cast<int>(audio.size()), 1, low, false);
    check(std::equal(audio.begin() + rate / 20, audio.end(), source.begin() + rate / 20),
          "Filter did not settle back to bit-exact bypass");
}
}

int main()
{
    for (const int rate : {44100, 48000, 96000})
    {
        checkBypass(CutFilter::Mode::lowCut, rate, 1000, false);
        checkBypass(CutFilter::Mode::lowCut, rate, 0, true);
        checkBypass(CutFilter::Mode::highCut, rate, 1000, false);
        if (rate <= 50000)
            checkBypass(CutFilter::Mode::highCut, rate, 25000, true);

        check(gain(CutFilter::Mode::lowCut, rate, 1000, 100) < 0.015, "Low Cut passed too much bass");
        check(gain(CutFilter::Mode::lowCut, rate, 1000, 5000) > 0.98, "Low Cut attenuated its pass band");
        check(gain(CutFilter::Mode::highCut, rate, 1000, 5000) < 0.05, "High Cut passed too much treble");
        check(gain(CutFilter::Mode::highCut, rate, 1000, 100) > 0.98, "High Cut attenuated its pass band");
        for (const auto mode : {CutFilter::Mode::lowCut, CutFilter::Mode::highCut})
        {
            check(std::abs(gain(mode, rate, 1000, 1000) - std::numbers::sqrt2 / 2.0) < 0.01,
                  "Measured cutoff was outside tolerance");
            const bool isHighCut = mode == CutFilter::Mode::highCut;
            checkTransitions(mode, rate, isHighCut ? 25000.0f : 1000.0f, isHighCut ? 1000.0f : 0.0f);
        }

        std::cout << rate << " Hz: passed cutoff, pass band, bypass, and automation checks\n";
    }
    check(gain(CutFilter::Mode::highCut, 96000, 25000, 35000) < 0.32,
          "25 kHz Low-Pass cutoff was ineffective at 96 kHz");
}
