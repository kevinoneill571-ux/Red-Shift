#include "Editor.h"

#include <cmath>

namespace
{
constexpr auto highlight = 0xfffff7f7;
constexpr auto pale = 0xfff9eeee;
constexpr auto muted = 0xffc7afb3;

juce::Font font(float height, bool bold = false)
{
    return juce::Font(juce::FontOptions(height, bold ? juce::Font::bold : juce::Font::plain));
}

void text(juce::Graphics& graphics, const juce::String& value, juce::Rectangle<int> bounds,
          float height, juce::uint32 colour, juce::Justification alignment, bool bold = false)
{
    graphics.setColour(juce::Colour(colour));
    graphics.setFont(font(height, bold));
    graphics.drawText(value, bounds, alignment);
}

juce::Point<float> polar(juce::Point<float> centre, float radius, float angle)
{
    return centre + juce::Point<float>{std::sin(angle), -std::cos(angle)} * radius;
}

void arc(juce::Graphics& graphics, juce::Point<float> centre, float radius,
         float from, float to, float thickness, juce::Colour colour)
{
    if (to - from < 0.001f)
        return;

    juce::Path path;
    path.addCentredArc(centre.x, centre.y, radius, radius, 0.0f, from, to, true);
    graphics.setColour(colour);
    graphics.strokePath(path, {thickness, juce::PathStrokeType::curved, juce::PathStrokeType::rounded});
}
void styleDial(juce::Slider& dial, juce::LookAndFeel& look, int textWidth, int textHeight)
{
    dial.setLookAndFeel(&look);
    dial.setSliderStyle(juce::Slider::RotaryVerticalDrag);
    dial.setRotaryParameters(juce::MathConstants<float>::pi * 1.25f,
                             juce::MathConstants<float>::pi * 2.75f, true);
    dial.setTextBoxStyle(juce::Slider::TextBoxBelow, false, textWidth, textHeight);
    dial.setColour(juce::Slider::textBoxTextColourId, juce::Colour(highlight));
    dial.setColour(juce::Slider::textBoxBackgroundColourId, juce::Colour(0xff13090b));
    dial.setColour(juce::Slider::textBoxOutlineColourId, juce::Colour(0xff763942));
    dial.setColour(juce::Slider::textBoxHighlightColourId, juce::Colour(0xff85323c));
    dial.setMouseDragSensitivity(220);
    dial.setScrollWheelEnabled(false);
}
}

RedShiftEditor::CutControls::CutControls(RedShiftProcessor& processor, DialLook& look,
                                        const char* filterName, const char* frequencyID,
                                        const char* enabledID, float defaultHz)
    : name(filterName)
{
    dial.setName(name);
    dial.setTitle(name + " frequency");
    styleDial(dial, look, 90, 23);
    dial.setDoubleClickReturnValue(true, defaultHz);
    addAndMakeVisible(dial);

    toggle.setClickingTogglesState(true);
    toggle.setColour(juce::TextButton::buttonColourId, juce::Colour(0xff37171d));
    toggle.setColour(juce::TextButton::buttonOnColourId, juce::Colour(0xff9d3746));
    toggle.setColour(juce::TextButton::textColourOffId, juce::Colour(muted));
    toggle.setColour(juce::TextButton::textColourOnId, juce::Colour(highlight));
    toggle.setTitle("Enable " + name);
    addAndMakeVisible(toggle);

    frequencyAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        processor.parameters, frequencyID, dial);
    toggleAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        processor.parameters, enabledID, toggle);
    auto refresh = [this]
    {
        const bool engaged = toggle.getToggleState();
        toggle.setButtonText(engaged ? "ON" : "OFF");
        dial.setAlpha(engaged ? 1.0f : 0.68f);
    };
    toggle.onStateChange = refresh;
    refresh();
}

RedShiftEditor::CutControls::~CutControls()
{
    dial.setLookAndFeel(nullptr);
}

void RedShiftEditor::CutControls::paint(juce::Graphics& g)
{
    const auto card = getLocalBounds().toFloat().reduced(0.5f);
    g.setColour(juce::Colour(0xff160c0f));
    g.fillRoundedRectangle(card, 10.0f);
    g.setColour(juce::Colour(0xff62313a));
    g.drawRoundedRectangle(card, 10.0f, 1.0f);
    text(g, name, {12, 10, 96, 25}, 14.0f, pale, juce::Justification::centredLeft, true);
}

void RedShiftEditor::CutControls::resized()
{
    toggle.setBounds(getWidth() - 55, 11, 43, 22);
    dial.setBounds(13, 35, getWidth() - 26, getHeight() - 43);
}

RedShiftEditor::RedShiftEditor(RedShiftProcessor& processor)
    : AudioProcessorEditor(processor),
      lowCutControls(processor, dialLook, "Low Cut", RedShiftProcessor::lowCutID,
                     RedShiftProcessor::lowCutEnabledID, redShift::lowCutDefault),
      highCutControls(processor, dialLook, "High Cut", RedShiftProcessor::highCutID,
                      RedShiftProcessor::highCutEnabledID, redShift::highCutDefault)
{
    pitchDial.setName("Pitch");
    pitchDial.setTitle("Pitch in semitones");
    styleDial(pitchDial, dialLook, 90, 28);
    pitchDial.setDoubleClickReturnValue(true, 0.0);
    pitchDial.setTooltip("Drag vertically or click the value to enter semitones. Double-click the dial to reset.");
    addAndMakeVisible(pitchDial);

    pitchAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        processor.parameters, RedShiftProcessor::pitchID, pitchDial);
    addAndMakeVisible(lowCutControls);
    addAndMakeVisible(highCutControls);
    setSize(396, 560);
}

RedShiftEditor::~RedShiftEditor()
{
    pitchDial.setLookAndFeel(nullptr);
}

void RedShiftEditor::resized()
{
    pitchDial.setBounds(72, 126, 252, 202);
    lowCutControls.setBounds(30, 355, 162, 153);
    highCutControls.setBounds(204, 355, 162, 153);
}

void RedShiftEditor::paint(juce::Graphics& g)
{
    g.fillAll(juce::Colour(0xff090608));
    const auto panel = getLocalBounds().toFloat().reduced(10.0f);
    juce::ColourGradient body(juce::Colour(0xff46141d), 198.0f, 12.0f,
                              juce::Colour(0xff110b0d), 198.0f, panel.getBottom(), false);
    body.addColour(0.55, juce::Colour(0xff251015));
    g.setGradientFill(body);
    g.fillRoundedRectangle(panel, 17.0f);
    g.setColour(juce::Colour(0xff62313a));
    g.drawRoundedRectangle(panel, 17.0f, 1.0f);

    g.setColour(juce::Colour(highlight));
    g.fillRoundedRectangle(30.0f, 32.0f, 22.0f, 3.0f, 1.5f);
    text(g, "Red-Shift", {29, 42, 290, 39}, 34.0f, pale, juce::Justification::centredLeft, true);
    text(g, "Tempo-preserving pitch shifter", {31, 82, 300, 21},
         14.0f, muted, juce::Justification::centredLeft);

    g.setColour(juce::Colour(0xff62313a));
    g.drawHorizontalLine(117, 30.0f, 366.0f);
    g.drawHorizontalLine(342, 30.0f, 366.0f);
    text(g, juce::String::fromUTF8("−24"), {80, 262, 42, 20},
         12.0f, muted, juce::Justification::centred);
    text(g, "+24", {274, 262, 42, 20}, 12.0f, muted, juce::Justification::centred);
    text(g, "Double-click a dial to reset", {30, 517, 336, 20},
         12.0f, muted, juce::Justification::centred);
}

void RedShiftEditor::DialLook::drawRotarySlider(juce::Graphics& g, int x, int y, int width, int height,
                                                float position, float startAngle, float endAngle,
                                                juce::Slider& slider)
{
    const juce::Point<float> centre{x + width * 0.5f, y + height * 0.5f};
    const float radius = std::min(width, height) * 0.395f;
    const bool isPitch = slider.getName() == "Pitch";
    const float neutralAngle = isPitch ? (startAngle + endAngle) * 0.5f : startAngle;
    const float angle = juce::jmap(position, startAngle, endAngle);

    arc(g, centre, radius, startAngle, endAngle, 4.0f, juce::Colour(0xff9c3948));
    arc(g, centre, radius, std::min(neutralAngle, angle), std::max(neutralAngle, angle), 4.0f, juce::Colour(highlight));

    const int tickCount = isPitch ? 16 : 8;
    for (int index = 0; index <= tickCount; ++index)
    {
        const float tick = juce::jmap(static_cast<float>(index) / tickCount, startAngle, endAngle);
        const bool major = index % 4 == 0;
        const bool unity = isPitch && index == tickCount / 2;
        const float tickLength = isPitch && major ? 13.0f : 10.0f;
        g.setColour(juce::Colour(unity ? highlight : major ? 0xffe0aeb6 : 0xffa05b64));
        g.drawLine({polar(centre, radius + 7.0f, tick), polar(centre, radius + tickLength, tick)},
                   major ? 1.4f : 1.0f);
    }

    const auto knob = juce::Rectangle<float>(2.0f * (radius - 13.0f), 2.0f * (radius - 13.0f))
                          .withCentre(centre);
    g.setColour(juce::Colours::black.withAlpha(0.55f));
    g.fillEllipse(knob.expanded(3.0f).translated(0, 4.0f));
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xff863341), centre.x, knob.getY(),
                                           juce::Colour(0xff21080e), centre.x, knob.getBottom(), false));
    g.fillEllipse(knob);
    g.setColour(juce::Colour(slider.hasKeyboardFocus(false) ? highlight : 0xffb85a66));
    g.drawEllipse(knob, 1.0f);
    g.setColour(juce::Colour(0xff60202c));
    g.drawEllipse(knob.reduced(5.0f), 1.0f);

    const auto pointer = polar(centre, radius - (isPitch ? 26.0f : 20.0f), angle);
    g.setColour(juce::Colour(highlight));
    g.fillEllipse(juce::Rectangle<float>(6.0f, 6.0f).withCentre(pointer));
    if (isPitch)
        text(g, "PITCH", knob.toNearestInt(), 12.0f, pale, juce::Justification::centred, true);
}
