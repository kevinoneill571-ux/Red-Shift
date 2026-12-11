#include "Processor.h"
#include "Editor.h"

namespace
{
juce::String pitchText(int value)
{
    return (value > 0 ? "+" : "") + juce::String(value) + " st";
}

juce::AudioProcessorValueTreeState::ParameterLayout makeParameters()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    layout.add(std::make_unique<juce::AudioParameterInt>(
        juce::ParameterID{RedShiftProcessor::pitchID, 1}, "Pitch",
        redShift::minimumPitch, redShift::maximumPitch, 0,
        juce::AudioParameterIntAttributes{}.withLabel("st").withStringFromValueFunction(
            [](int value, int maximumLength)
            {
                auto text = pitchText(value);
                return maximumLength > 0 && text.length() > maximumLength
                    ? text.upToFirstOccurrenceOf(" ", false, false).substring(0, maximumLength) : text;
            })));
    auto frequencyAttributes = juce::AudioParameterFloatAttributes{}
        .withLabel("Hz")
        .withStringFromValueFunction([](float hz, int maximumLength)
        {
            auto text = RedShiftProcessor::frequencyText(hz);
            if (maximumLength > 0 && text.length() > maximumLength)
                return juce::String(juce::roundToInt(hz)).substring(0, maximumLength);
            return text;
        })
        .withValueFromStringFunction([](const juce::String& text)
        {
            return text.getFloatValue() * (text.containsIgnoreCase("k") ? 1000.0f : 1.0f);
        });
    juce::NormalisableRange<float> lowRange{0.0f, 1000.0f, 1.0f};
    juce::NormalisableRange<float> highRange{1000.0f, 25000.0f, 1.0f};
    lowRange.setSkewForCentre(150.0f);
    highRange.setSkewForCentre(6000.0f);
    layout.add(
        std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{RedShiftProcessor::lowCutID, 2},
            "Low Cut", lowRange, redShift::lowCutDefault, frequencyAttributes),
        std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{RedShiftProcessor::highCutID, 2},
            "High Cut", highRange, redShift::highCutDefault, frequencyAttributes),
        std::make_unique<juce::AudioParameterBool>(juce::ParameterID{RedShiftProcessor::lowCutEnabledID, 2},
            "Low Cut On", false),
        std::make_unique<juce::AudioParameterBool>(juce::ParameterID{RedShiftProcessor::highCutEnabledID, 2},
            "High Cut On", false));
    layout.add(
        std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{RedShiftProcessor::formantID, 3},
            "Formant", juce::NormalisableRange<float>{-redShift::formantRange, redShift::formantRange, 0.1f}, 0.0f,
            juce::AudioParameterFloatAttributes{}.withLabel("st")
                .withStringFromValueFunction([](float value, int maximumLength)
                {
                    const auto rounded = std::round(value * 10.0f) / 10.0f;
                    const auto text = rounded == 0.0f ? juce::String("0 st")
                        : (rounded > 0.0f ? "+" : "") + juce::String(rounded, 1) + " st";
                    return maximumLength > 0 && text.length() > maximumLength
                        ? text.upToFirstOccurrenceOf(" ", false, false).substring(0, maximumLength) : text;
                })
                .withValueFromStringFunction([](const juce::String& text)
                {
                    // Accept a typed Unicode minus as well as a hyphen.
                    return text.replace(juce::String::fromUTF8("\xe2\x88\x92"), "-")
                        .retainCharacters("+-.0123456789").getFloatValue();
                })),
        std::make_unique<juce::AudioParameterBool>(juce::ParameterID{RedShiftProcessor::formantEnabledID, 3},
            "Formant On", false));
    return layout;
}
}

juce::String RedShiftProcessor::frequencyText(float hz)
{
    if (hz < 1000.0f)
        return juce::String(juce::roundToInt(hz)) + " Hz";

    auto khz = juce::String(hz / 1000.0f, 3).trimCharactersAtEnd("0").trimCharactersAtEnd(".");
    return khz + " kHz";
}

RedShiftProcessor::RedShiftProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      parameters(*this, nullptr, "RedShiftState", makeParameters()),
      pitch(parameters.getRawParameterValue(pitchID)),
      lowCut(parameters.getRawParameterValue(lowCutID)),
      highCut(parameters.getRawParameterValue(highCutID)),
      lowCutEnabled(parameters.getRawParameterValue(lowCutEnabledID)),
      highCutEnabled(parameters.getRawParameterValue(highCutEnabledID)),
      formant(parameters.getRawParameterValue(formantID)),
      formantEnabled(parameters.getRawParameterValue(formantEnabledID))
{
}

redShift::Formant RedShiftProcessor::currentFormant() const
{
    return {formantEnabled->load(std::memory_order_relaxed) > 0.5f, formant->load(std::memory_order_relaxed)};
}

void RedShiftProcessor::prepareToPlay(double rate, int)
{
    engine.prepare(rate, getTotalNumOutputChannels(), pitch->load(std::memory_order_relaxed), currentFormant());
    lowCutFilter.prepare(rate, getTotalNumOutputChannels());
    highCutFilter.prepare(rate, getTotalNumOutputChannels());
    cutsStarted = false;
    setLatencySamples(engine.latencySamples());
    // Allow room for the synthesis window to ring out in an offline render.
    tailSeconds = 2.0 * engine.latencySamples() / rate;
}

void RedShiftProcessor::reset()
{
    engine.reset(pitch->load(std::memory_order_relaxed), currentFormant());
    cutsStarted = false;
}

bool RedShiftProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    const auto output = layouts.getMainOutputChannelSet();
    return layouts.getMainInputChannelSet() == output
        && (output == juce::AudioChannelSet::mono() || output == juce::AudioChannelSet::stereo());
}

void RedShiftProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    render(buffer, false);
}

void RedShiftProcessor::processBlockBypassed(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    render(buffer, true);
}

void RedShiftProcessor::render(juce::AudioBuffer<float>& buffer, bool bypassed)
{
    juce::ScopedNoDenormals noDenormals;
    const auto channels = getTotalNumOutputChannels();
    engine.process(buffer.getArrayOfWritePointers(), buffer.getNumSamples(),
                   pitch->load(std::memory_order_relaxed), bypassed, currentFormant());
    const bool lowOn = !bypassed && lowCutEnabled->load(std::memory_order_relaxed) > 0.5f;
    const bool highOn = !bypassed && highCutEnabled->load(std::memory_order_relaxed) > 0.5f;
    const double lowHz = lowCut->load(std::memory_order_relaxed);
    const double highHz = highCut->load(std::memory_order_relaxed);
    if (!cutsStarted)
    {
        lowCutFilter.reset(lowOn, lowHz);
        highCutFilter.reset(highOn, highHz);
        cutsStarted = true;
    }
    lowCutFilter.process(buffer.getArrayOfWritePointers(), channels, buffer.getNumSamples(), lowOn, lowHz);
    highCutFilter.process(buffer.getArrayOfWritePointers(), channels, buffer.getNumSamples(), highOn, highHz);
}

juce::AudioProcessorEditor* RedShiftProcessor::createEditor()
{
    return new RedShiftEditor(*this);
}

void RedShiftProcessor::getStateInformation(juce::MemoryBlock& data)
{
    if (auto xml = parameters.copyState().createXml())
        copyXmlToBinary(*xml, data);
}

void RedShiftProcessor::setStateInformation(const void* data, int size)
{
    if (auto xml = getXmlFromBinary(data, size); xml && xml->hasTagName(parameters.state.getType()))
    {
        auto state = juce::ValueTree::fromXml(*xml);
        // Older sessions lack the new parameters. An unset value recalls the parameter default.
        for (auto id : {lowCutID, highCutID, lowCutEnabledID, highCutEnabledID, formantID, formantEnabledID})
        {
            if (!state.getChildWithProperty("id", id).isValid())
                state.appendChild(juce::ValueTree{"PARAM", {{"id", id}}}, nullptr);
        }
        state.removeProperty("inputKeyOverride", nullptr);
        parameters.replaceState(state);
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new RedShiftProcessor();
}
