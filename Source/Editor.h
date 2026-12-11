#pragma once

#include "Processor.h"

class RedShiftEditor final : public juce::AudioProcessorEditor
{
public:
    explicit RedShiftEditor(RedShiftProcessor&);
    ~RedShiftEditor() override;

    void paint(juce::Graphics&) override;
    void resized() override;

private:
    class DialLook final : public juce::LookAndFeel_V4
    {
    public:
        void drawRotarySlider(juce::Graphics&, int, int, int, int,
                              float, float, float, juce::Slider&) override;
    };

    class CutControls final : public juce::Component
    {
    public:
        CutControls(RedShiftProcessor&, DialLook&, const char* name, const char* frequencyID,
                    const char* enabledID, float defaultHz);
        ~CutControls() override;
        void paint(juce::Graphics&) override;
        void resized() override;

    private:
        juce::String name;
        juce::Slider dial;
        juce::TextButton toggle;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> frequencyAttachment;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> toggleAttachment;
    };

    DialLook dialLook;
    juce::Slider pitchDial;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> pitchAttachment;
    CutControls lowCutControls;
    CutControls highCutControls;
};
