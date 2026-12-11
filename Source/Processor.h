#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PitchEngine.h"
#include "CutFilter.h"

class RedShiftProcessor final : public juce::AudioProcessor
{
public:
    RedShiftProcessor();

    void prepareToPlay(double rate, int maximumBlockSize) override;
    void releaseResources() override {}
    void reset() override;
    bool isBusesLayoutSupported(const BusesLayout&) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Red-Shift"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return tailSeconds; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock&) override;
    void setStateInformation(const void*, int) override;

    static constexpr auto pitchID = "pitch";
    static constexpr auto lowCutID = "lowCut";
    static constexpr auto highCutID = "highCut";
    static constexpr auto lowCutEnabledID = "lowCutEnabled";
    static constexpr auto highCutEnabledID = "highCutEnabled";
    static constexpr auto formantID = "formant";
    static constexpr auto formantEnabledID = "formantEnabled";
    static juce::String frequencyText(float hz);
    juce::AudioProcessorValueTreeState parameters;

private:
    void render(juce::AudioBuffer<float>&, bool bypassed);
    std::atomic<float>* const pitch;
    std::atomic<float>* const lowCut;
    std::atomic<float>* const highCut;
    std::atomic<float>* const lowCutEnabled;
    std::atomic<float>* const highCutEnabled;
    std::atomic<float>* const formant;
    std::atomic<float>* const formantEnabled;
    redShift::Formant currentFormant() const;
    redShift::PitchEngine engine;
    kobdsp::CutFilter lowCutFilter = redShift::makeCutFilter(kobdsp::CutFilter::Type::lowCut);
    kobdsp::CutFilter highCutFilter = redShift::makeCutFilter(kobdsp::CutFilter::Type::highCut);
    bool cutsStarted = false; // the first block starts the cuts at their settings, without a glide
    double tailSeconds = 0.0;
};
