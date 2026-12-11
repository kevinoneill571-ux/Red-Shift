#include "PitchEngine.h"

#include <chrono>
#include <cstdlib>
#include <iostream>
#include <numbers>
#include <numeric>
#include <string_view>

namespace
{
using Audio = std::array<std::vector<float>, 2>;
constexpr double tau = 2.0 * std::numbers::pi;

void check(bool ok, std::string_view message)
{
    if (ok)
        return;
    std::cerr << message << '\n';
    std::exit(1);
}

void render(redShift::PitchEngine& engine, Audio& audio, float pitch, bool bypass = false)
{
    constexpr int blocks[] = {128, 257, 17, 480, 1024, 31, 511};
    const int size = static_cast<int>(audio[0].size());
    for (int offset = 0, block = 0; offset < size; ++block)
    {
        float* pointers[] = {audio[0].data() + offset, audio[1].data() + offset};
        const auto count = std::min(size - offset, blocks[block % std::size(blocks)]);
        engine.process(pointers, count, pitch, bypass);
        offset += count;
    }
    for (const auto& channel : audio)
        check(std::all_of(channel.begin(), channel.end(), [](auto x) { return std::isfinite(x); }),
              "Non-finite output");
}

double measurePitch(const std::vector<float>& audio, int rate, double expected)
{
    const int length = rate / 2;
    std::vector<double> windowed(length);
    for (int i = 0; i < length; ++i)
        windowed[i] = audio[rate / 2 + i] * (0.5 - 0.5 * std::cos(tau * i / length));

    // Measure the spectral peak around the target, independently of zero crossings
    // introduced by low-level sidebands.
    auto powerAt = [&](double frequency)
    {
        const double coefficient = 2.0 * std::cos(tau * frequency / rate);
        double previous = 0, beforePrevious = 0;
        for (const double sample : windowed)
        {
            const double next = sample + coefficient * previous - beforePrevious;
            beforePrevious = previous;
            previous = next;
        }
        return previous * previous + beforePrevious * beforePrevious - coefficient * previous * beforePrevious;
    };

    double peakFrequency = expected, peakPower = 0;
    for (double offset = -20.0; offset <= 20.0; offset += 0.5)
    {
        const double frequency = expected + offset;
        const double power = powerAt(frequency);
        if (power > peakPower)
        {
            peakPower = power;
            peakFrequency = frequency;
        }
    }
    const double total = std::inner_product(windowed.begin(), windowed.end(), windowed.begin(), 0.0);
    check(2.0 * peakPower / (length * total) > 0.50, "Target pitch did not dominate the output");
    return peakFrequency;
}

Audio tones(int rate)
{
    Audio audio{std::vector<float>(rate), std::vector<float>(rate)};
    for (int i = 0; i < rate; ++i)
    {
        audio[0][i] = static_cast<float>(0.4 * std::sin(tau * i * 440.0 / rate));
        audio[1][i] = static_cast<float>(0.3 * std::sin(tau * i * 523.25 / rate));
    }
    return audio;
}

void checkDry(int rate, int channels, bool bypass)
{
    auto input = tones(rate);
    auto output = input;
    redShift::PitchEngine engine;
    const float pitch = bypass ? 12.0f : 0.0f;
    engine.prepare(rate, channels, pitch);
    render(engine, output, pitch, bypass);
    const int latency = engine.latencySamples();
    for (int c = 0; c < channels; ++c)
    {
        check(std::all_of(output[c].begin(), output[c].begin() + latency, [](auto x) { return x == 0; }),
              "Expected initial delay");
        check(std::equal(output[c].begin() + latency, output[c].end(), input[c].begin()),
              "Dry path failed bit-exact latency alignment");
    }
}

void checkPulses(int rate, float pitch)
{
    redShift::PitchEngine engine;
    engine.prepare(rate, 1, pitch);
    Audio audio{std::vector<float>(3 * rate), std::vector<float>(3 * rate)};
    constexpr int beats = 4;
    // Four gated tones at 120 BPM, with a gap before the first beat.
    for (int beat = 0; beat < beats; ++beat)
        for (int i = 0; i < rate / 10; ++i)
            audio[0][(beat + 1) * rate / 2 + i] = static_cast<float>(
                0.4 * std::sin(tau * i * 440.0 / rate) * std::pow(std::sin(10.0 * std::numbers::pi * i / rate), 2));

    render(engine, audio, pitch);
    double previous = 0;
    for (int beat = 0; beat < beats; ++beat)
    {
        const int start = (beat + 1) * rate / 2 + engine.latencySamples();
        double power = 0, moment = 0;
        for (int i = start - rate / 6; i < start + rate / 4; ++i)
        {
            const double square = audio[0][i] * audio[0][i];
            power += square;
            moment += i * square;
        }
        check(power > 1.0, "A beat was lost");
        const double centre = moment / power;
        check(std::abs(centre - start - rate / 20.0) < rate * 0.025,
              "Beat moved more than 25 ms after latency compensation");
        if (beat > 0)
            check(std::abs(centre - previous - rate / 2.0) < rate * 0.008, "Beat spacing drifted");
        previous = centre;
    }
}
}

int main()
{
    const auto start = std::chrono::steady_clock::now();
    for (const int rate : {44100, 48000, 96000})
    {
        for (const int channels : {1, 2})
        {
            checkDry(rate, channels, false);
            checkDry(rate, channels, true);
            for (const float pitch : {-24.0f, -12.0f, -7.0f, 7.0f, 12.0f, 24.0f})
            {
                redShift::PitchEngine engine;
                engine.prepare(rate, channels, pitch);
                auto audio = tones(rate);
                render(engine, audio, pitch);
                const double factor = std::exp2(pitch / 12.0);
                const auto frequency = measurePitch(audio[0], rate, 440.0 * factor);
                check(std::abs(frequency / (440.0 * factor) - 1.0) < 0.006,
                      "Left pitch outside 0.6% tolerance");
                if (channels == 2)
                    check(std::abs(measurePitch(audio[1], rate, 523.25 * factor) / (523.25 * factor) - 1.0) < 0.006,
                          "Right pitch outside 0.6% tolerance");
            }
        }
        checkPulses(rate, -24.0f);
        checkPulses(rate, 24.0f);

        redShift::PitchEngine engine;
        engine.prepare(rate, 2, 0.0f);
        for (const float pitch : {-24.0f, 12.0f, 24.0f, -1.0f, 0.0f})
        {
            auto audio = tones(rate);
            render(engine, audio, pitch);
            check(std::all_of(audio[0].begin(), audio[0].end(), [](auto x) { return std::abs(x) < 1.0f; }),
                  "Automation caused an unexpected level spike");
        }
        engine.reset(24.0f);
        Audio silence{std::vector<float>(rate), std::vector<float>(rate)};
        render(engine, silence, 24.0f);
        check(std::accumulate(silence[0].begin(), silence[0].end(), 0.0,
                             [](double sum, float sample) { return sum + std::abs(sample); }) == 0.0,
              "Reset failed to clear the processing history");
        std::cout << rate << " Hz: passed pitch, dry/bypass, beat spacing, automation, and reset; "
                  << engine.latencySamples() << " samples of latency\n";
    }
    std::cout << "Completed in " << std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count()
              << " seconds\n";
}
