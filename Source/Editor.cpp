#include "Editor.h"

#include <cmath>

namespace
{
// Palette: deep black panels, saturated reds, white and hot-red highlights.
constexpr auto highlight = 0xfffff7f7; // white: values, pointers, titles
constexpr auto hot = 0xffff2440;       // bright red: active arcs, accents, engaged buttons
constexpr auto hotDeep = 0xffd0102c;
constexpr auto pale = 0xfff9eeee;
constexpr auto muted = 0xffb99aa0;
constexpr auto rule = 0xff4d0f19;
constexpr auto cardFill = 0xff080304;
constexpr auto cardLine = 0xff4a0e18;
constexpr auto readoutFill = 0xff040102;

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
    dial.setColour(juce::Slider::textBoxBackgroundColourId, juce::Colour(readoutFill));
    dial.setColour(juce::Slider::textBoxOutlineColourId, juce::Colour(0xff7a1222));
    dial.setColour(juce::Slider::textBoxHighlightColourId, juce::Colour(hotDeep));
    dial.setMouseDragSensitivity(220);
    dial.setScrollWheelEnabled(false);
}

void styleToggle(juce::TextButton& toggle)
{
    toggle.setClickingTogglesState(true);
    toggle.setColour(juce::TextButton::buttonColourId, juce::Colour(0xff1c060a));
    toggle.setColour(juce::TextButton::buttonOnColourId, juce::Colour(hot));
    toggle.setColour(juce::TextButton::textColourOffId, juce::Colour(muted));
    toggle.setColour(juce::TextButton::textColourOnId, juce::Colour(highlight));
}

void paintCard(juce::Graphics& g, juce::Rectangle<int> bounds, const juce::String& name)
{
    const auto card = bounds.toFloat().reduced(0.5f);
    g.setColour(juce::Colour(cardFill));
    g.fillRoundedRectangle(card, 10.0f);
    g.setColour(juce::Colour(cardLine));
    g.drawRoundedRectangle(card, 10.0f, 1.0f);
    text(g, name, {12, 10, 96, 25}, 14.0f, pale, juce::Justification::centredLeft, true);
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

    styleToggle(toggle);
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
        dial.setAlpha(engaged ? 1.0f : 0.6f);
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
    paintCard(g, getLocalBounds(), name);
}

void RedShiftEditor::CutControls::resized()
{
    toggle.setBounds(getWidth() - 55, 11, 43, 22);
    dial.setBounds(13, 35, getWidth() - 26, getHeight() - 43);
}

RedShiftEditor::FormantControls::FormantControls(RedShiftProcessor& processor, DialLook& look)
    : pitch(processor.parameters.getRawParameterValue(RedShiftProcessor::pitchID))
{
    dial.setName("Formant");
    dial.setTitle("Formant shift in semitones");
    dial.getProperties().set("bipolar", true);
    styleDial(dial, look, 90, 23);
    dial.setDoubleClickReturnValue(true, 0.0);
    dial.setTooltip("Moves the voice's formants on their own. 0 keeps the original voice.");
    addAndMakeVisible(dial);

    styleToggle(toggle);
    toggle.setTitle("Enable formant correction");
    toggle.setTooltip("On: the voice keeps its character as the pitch moves. Off: formants follow the pitch.");
    addAndMakeVisible(toggle);

    shiftAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        processor.parameters, RedShiftProcessor::formantID, dial);
    toggleAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        processor.parameters, RedShiftProcessor::formantEnabledID, toggle);
    toggle.onStateChange = [this] { timerCallback(); };
    timerCallback();
    startTimerHz(30);
}

RedShiftEditor::FormantControls::~FormantControls()
{
    dial.setLookAndFeel(nullptr);
}

float RedShiftEditor::FormantControls::formantPosition() const
{
    return shownOn ? shownShift : shownPitch;
}

void RedShiftEditor::FormantControls::timerCallback()
{
    const float newPitch = pitch->load(std::memory_order_relaxed);
    const float newShift = static_cast<float>(dial.getValue());
    const bool newOn = toggle.getToggleState();
    if (newPitch == shownPitch && newShift == shownShift && newOn == shownOn && toggle.getButtonText().isNotEmpty())
        return;

    shownPitch = newPitch;
    shownShift = newShift;
    shownOn = newOn;
    toggle.setButtonText(shownOn ? "ON" : "OFF");
    dial.setAlpha(shownOn ? 1.0f : 0.6f);
    repaint();
}

void RedShiftEditor::FormantControls::paint(juce::Graphics& g)
{
    paintCard(g, getLocalBounds(), "Formant");

    // A sketch of a voice's first three formant peaks, before (dashed) and after Red-Shift.
    const auto graph = juce::Rectangle<float>(160.0f, 42.0f, static_cast<float>(getWidth()) - 174.0f, 70.0f);
    g.setColour(juce::Colour(readoutFill));
    g.fillRoundedRectangle(graph, 5.0f);
    g.setColour(juce::Colour(0xff3a0a12));
    g.drawRoundedRectangle(graph, 5.0f, 1.0f);

    auto envelope = [&](float semitones)
    {
        constexpr float peaks[] = {500.0f, 1500.0f, 2600.0f};
        constexpr float heights[] = {1.0f, 0.75f, 0.5f};
        const float ratio = std::exp2(semitones / 12.0f);
        juce::Path path;
        for (float x = 0.0f; x <= graph.getWidth(); x += 1.5f)
        {
            const float frequency = 100.0f * std::pow(60.0f, x / graph.getWidth()); // 100 Hz to 6 kHz
            float level = 0.0f;
            for (int i = 0; i < 3; ++i)
            {
                const float distance = std::log2(frequency / (peaks[i] * ratio));
                level += heights[i] * std::exp(-distance * distance / 0.06f);
            }
            const juce::Point<float> point{graph.getX() + x,
                                           graph.getBottom() - 8.0f - std::min(level, 1.0f) * (graph.getHeight() - 16.0f)};
            if (x == 0.0f)
                path.startNewSubPath(point);
            else
                path.lineTo(point);
        }
        return path;
    };

    juce::Path original;
    const float dashes[] = {3.0f, 3.0f};
    juce::PathStrokeType(1.0f).createDashedStroke(original, envelope(0.0f), dashes, 2);
    g.setColour(juce::Colour(0xff8a1a2a));
    g.fillPath(original);

    const auto shifted = envelope(formantPosition());
    auto fill = shifted;
    fill.lineTo(graph.getRight(), graph.getBottom() - 8.0f);
    fill.lineTo(graph.getX(), graph.getBottom() - 8.0f);
    fill.closeSubPath();
    g.setGradientFill(juce::ColourGradient(juce::Colour(hot).withAlpha(0.35f), 0.0f, graph.getY(),
                                           juce::Colour(hot).withAlpha(0.0f), 0.0f, graph.getBottom(), false));
    g.fillPath(fill);
    g.setColour(juce::Colour(hot));
    g.strokePath(shifted, juce::PathStrokeType(1.6f));

    g.setFont(font(8.0f));
    g.setColour(juce::Colour(0xff8a1a2a));
    const auto labels = graph.toNearestInt().reduced(5, 1).removeFromBottom(10);
    g.drawText("100 Hz", labels, juce::Justification::bottomLeft);
    g.drawText("6 kHz", labels, juce::Justification::bottomRight);

    const float position = formantPosition();
    const juce::String character = std::abs(position) < 0.25f ? "Natural voice"
                                 : position > 0.0f ? "Smaller / brighter" : "Bigger / darker";
    const juce::String detail = !shownOn ? "off: formants follow the pitch"
                              : shownShift == 0.0f ? "formants held in place"
                              : "formants moved " + dial.getTextFromValue(shownShift);
    juce::AttributedString hint;
    hint.append(character, font(12.0f, true), juce::Colour(pale));
    hint.append(juce::String::fromUTF8(" \xc2\xb7 ") + detail, font(12.0f), juce::Colour(muted));
    hint.setWordWrap(juce::AttributedString::byWord);
    hint.draw(g, juce::Rectangle<float>(160.0f, 116.0f, graph.getWidth() + 4.0f, 30.0f));
}

void RedShiftEditor::FormantControls::resized()
{
    toggle.setBounds(getWidth() - 55, 11, 43, 22);
    dial.setBounds(13, 35, 136, 107);
}

RedShiftEditor::RedShiftEditor(RedShiftProcessor& processor)
    : AudioProcessorEditor(processor),
      lowCutControls(processor, dialLook, "Low Cut", RedShiftProcessor::lowCutID,
                     RedShiftProcessor::lowCutEnabledID, redShift::lowCutDefault),
      highCutControls(processor, dialLook, "High Cut", RedShiftProcessor::highCutID,
                      RedShiftProcessor::highCutEnabledID, redShift::highCutDefault),
      formantControls(processor, dialLook)
{
    pitchDial.setName("Pitch");
    pitchDial.setTitle("Pitch in semitones");
    pitchDial.getProperties().set("bipolar", true);
    styleDial(pitchDial, dialLook, 90, 28);
    pitchDial.setDoubleClickReturnValue(true, 0.0);
    pitchDial.setTooltip("Drag vertically or click the value to enter semitones. Double-click the dial to reset.");
    addAndMakeVisible(pitchDial);

    pitchAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        processor.parameters, RedShiftProcessor::pitchID, pitchDial);
    addAndMakeVisible(formantControls);
    addAndMakeVisible(lowCutControls);
    addAndMakeVisible(highCutControls);
    setSize(396, 720);
}

RedShiftEditor::~RedShiftEditor()
{
    pitchDial.setLookAndFeel(nullptr);
}

void RedShiftEditor::resized()
{
    pitchDial.setBounds(72, 126, 252, 202);
    formantControls.setBounds(30, 355, 336, 150);
    lowCutControls.setBounds(30, 517, 162, 153);
    highCutControls.setBounds(204, 517, 162, 153);
}

void RedShiftEditor::paint(juce::Graphics& g)
{
    g.fillAll(juce::Colour(0xff020101));
    const auto panel = getLocalBounds().toFloat().reduced(10.0f);
    juce::ColourGradient body(juce::Colour(0xff6e0014), 198.0f, 12.0f,
                              juce::Colour(0xff050203), 198.0f, panel.getBottom(), false);
    body.addColour(0.32, juce::Colour(0xff22040a));
    body.addColour(0.6, juce::Colour(0xff0c0304));
    g.setGradientFill(body);
    g.fillRoundedRectangle(panel, 17.0f);
    g.setColour(juce::Colour(0xff5c1420));
    g.drawRoundedRectangle(panel, 17.0f, 1.0f);

    g.setColour(juce::Colour(hot));
    g.fillRoundedRectangle(30.0f, 32.0f, 22.0f, 3.0f, 1.5f);
    g.setColour(juce::Colour(highlight));
    g.fillRoundedRectangle(55.0f, 32.0f, 6.0f, 3.0f, 1.5f);
    text(g, "Red-Shift", {29, 42, 290, 39}, 34.0f, highlight, juce::Justification::centredLeft, true);
    text(g, "Tempo-preserving pitch shifter", {31, 82, 300, 21},
         14.0f, muted, juce::Justification::centredLeft);

    g.setColour(juce::Colour(rule));
    g.drawHorizontalLine(117, 30.0f, 366.0f);
    g.drawHorizontalLine(342, 30.0f, 366.0f);
    text(g, juce::String::fromUTF8("\xe2\x88\x92" "24"), {80, 262, 42, 20},
         12.0f, muted, juce::Justification::centred);
    text(g, "+24", {274, 262, 42, 20}, 12.0f, muted, juce::Justification::centred);
    text(g, "Double-click a dial to reset", {30, 679, 336, 20},
         12.0f, muted, juce::Justification::centred);
}

void RedShiftEditor::DialLook::drawRotarySlider(juce::Graphics& g, int x, int y, int width, int height,
                                                float position, float startAngle, float endAngle,
                                                juce::Slider& slider)
{
    const juce::Point<float> centre{x + width * 0.5f, y + height * 0.5f};
    const float radius = std::min(width, height) * 0.395f;
    const bool isPitch = slider.getName() == "Pitch";
    const bool bipolar = slider.getProperties()["bipolar"];
    const float neutralAngle = bipolar ? (startAngle + endAngle) * 0.5f : startAngle;
    const float angle = juce::jmap(position, startAngle, endAngle);
    const float from = std::min(neutralAngle, angle), to = std::max(neutralAngle, angle);

    // Track, then the value arc in hot red with a soft glow.
    arc(g, centre, radius, startAngle, endAngle, 4.0f, juce::Colour(0xff5a0a16));
    arc(g, centre, radius, from, to, 10.0f, juce::Colour(hot).withAlpha(0.22f));
    arc(g, centre, radius, from, to, 4.0f, juce::Colour(hot));

    const int tickCount = isPitch ? 16 : 8;
    for (int index = 0; index <= tickCount; ++index)
    {
        const float tick = juce::jmap(static_cast<float>(index) / tickCount, startAngle, endAngle);
        const bool major = index % 4 == 0;
        const bool unity = bipolar && index == tickCount / 2;
        const float tickLength = isPitch && major ? 13.0f : 10.0f;
        g.setColour(juce::Colour(unity ? highlight : major ? hot : 0xff8a1a2a));
        g.drawLine({polar(centre, radius + 7.0f, tick), polar(centre, radius + tickLength, tick)},
                   major ? 1.4f : 1.0f);
    }

    const auto knob = juce::Rectangle<float>(2.0f * (radius - 13.0f), 2.0f * (radius - 13.0f))
                          .withCentre(centre);
    g.setColour(juce::Colours::black.withAlpha(0.7f));
    g.fillEllipse(knob.expanded(3.0f).translated(0, 4.0f));
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xff9a0c22), centre.x, knob.getY(),
                                           juce::Colour(0xff100204), centre.x, knob.getBottom(), false));
    g.fillEllipse(knob);
    g.setColour(juce::Colour(slider.hasKeyboardFocus(false) ? highlight : hotDeep));
    g.drawEllipse(knob, 1.0f);
    g.setColour(juce::Colour(0xff4a0610));
    g.drawEllipse(knob.reduced(5.0f), 1.0f);

    const auto pointer = polar(centre, radius - (isPitch ? 26.0f : 20.0f), angle);
    g.setColour(juce::Colour(hot).withAlpha(0.45f));
    g.fillEllipse(juce::Rectangle<float>(11.0f, 11.0f).withCentre(pointer));
    g.setColour(juce::Colour(highlight));
    g.fillEllipse(juce::Rectangle<float>(6.0f, 6.0f).withCentre(pointer));
    if (isPitch)
        text(g, "PITCH", knob.toNearestInt(), 12.0f, highlight, juce::Justification::centred, true);
}
