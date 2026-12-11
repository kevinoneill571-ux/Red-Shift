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

    class FormantControls final : public juce::Component, private juce::Timer
    {
    public:
        FormantControls(RedShiftProcessor&, DialLook&);
        ~FormantControls() override;
        void paint(juce::Graphics&) override;
        void resized() override;

    private:
        void timerCallback() override;
        float formantPosition() const; // where the formants sit, in semitones from the original

        std::atomic<float>* const pitch;
        juce::Slider dial;
        juce::TextButton toggle;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> shiftAttachment;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> toggleAttachment;
        float shownPitch = 0.0f, shownShift = 0.0f;
        bool shownOn = false;
    };

    DialLook dialLook;
    juce::Slider pitchDial;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> pitchAttachment;
    CutControls lowCutControls;
    CutControls highCutControls;
    FormantControls formantControls;
};
