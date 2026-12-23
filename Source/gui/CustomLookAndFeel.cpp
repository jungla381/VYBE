#include "CustomLookAndFeel.h"

CustomLookAndFeel::CustomLookAndFeel()
{
    using namespace theme;
    setColour (juce::Slider::textBoxTextColourId, text);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::Slider::trackColourId, violet);
    setColour (juce::Slider::thumbColourId, turquoise);
    setColour (juce::Slider::backgroundColourId, line);
    setColour (juce::ComboBox::backgroundColourId, panelHi);
    setColour (juce::ComboBox::outlineColourId, line);
    setColour (juce::ComboBox::textColourId, text);
    setColour (juce::ComboBox::arrowColourId, turquoise);
    setColour (juce::PopupMenu::backgroundColourId, panel);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, violet.withAlpha (0.5f));
    setColour (juce::TextButton::buttonColourId, panelHi);
    setColour (juce::TextButton::buttonOnColourId, violet);
    setColour (juce::TextButton::textColourOffId, dim);
    setColour (juce::TextButton::textColourOnId, juce::Colours::white);
    setColour (juce::Label::textColourId, text);
    setColour (juce::TooltipWindow::backgroundColourId, panelHi);
    setColour (juce::TooltipWindow::textColourId, text);
    setColour (juce::TooltipWindow::outlineColourId, violet);
}

void CustomLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                                          float a0, float a1, juce::Slider& s)
{
    auto area = juce::Rectangle<int> (x, y, w, h).toFloat().reduced (5.0f);
    const float r = juce::jmin (area.getWidth(), area.getHeight()) * 0.5f;
    const auto c = area.getCentre();
    const float angle = a0 + pos * (a1 - a0), thick = juce::jmax (3.0f, r * 0.11f);

    // Arco: desde el centro en controles bipolares.
    const bool bipolar = s.getMinimum() < 0.0 && s.getMaximum() > 0.0;
    const float from = bipolar ? a0 + (float) s.valueToProportionOfLength (0.0) * (a1 - a0) : a0;
    juce::Path track, value;
    track.addCentredArc (c.x, c.y, r - thick, r - thick, 0.0f, a0, a1, true);
    value.addCentredArc (c.x, c.y, r - thick, r - thick, 0.0f, juce::jmin (from, angle), juce::jmax (from, angle), true);
    const auto stroke = juce::PathStrokeType (thick, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
    g.setColour (theme::line);
    g.strokePath (track, stroke);
    g.setColour (theme::violet.withAlpha (0.25f));
    g.strokePath (value, juce::PathStrokeType (thick * 2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setGradientFill ({ theme::violet, c.x - r, c.y, theme::turquoise, c.x + r, c.y, false });
    g.strokePath (value, stroke);

    const float body = r - thick * 2.4f;
    g.setGradientFill ({ juce::Colour (0xff3a3d48), c.x, c.y - body, juce::Colour (0xff101116), c.x, c.y + body, false });
    g.fillEllipse (c.x - body, c.y - body, body * 2, body * 2);
    g.setColour (juce::Colours::white.withAlpha (s.isMouseOverOrDragging() ? 0.25f : 0.1f));
    g.drawEllipse (c.x - body, c.y - body, body * 2, body * 2, 1.0f);
    juce::Path pointer;
    pointer.addRoundedRectangle (-1.5f, -body + 3.0f, 3.0f, body * 0.45f, 1.5f);
    g.setColour (theme::turquoise);
    g.fillPath (pointer, juce::AffineTransform::rotation (angle).translated (c.x, c.y));
}

void CustomLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (1.0f);
    const bool on = b.getToggleState();
    auto base = on ? theme::violet : theme::panelHi;
    if (over) base = base.brighter (0.15f);
    if (down) base = base.darker (0.2f);
    g.setGradientFill ({ base.brighter (0.08f), 0, r.getY(), base.darker (0.15f), 0, r.getBottom(), false });
    g.fillRoundedRectangle (r, 6.0f);
    g.setColour (on ? theme::turquoise.withAlpha (0.8f) : theme::line);
    g.drawRoundedRectangle (r, 6.0f, 1.0f);
}
