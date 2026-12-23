#pragma once
#include <JuceHeader.h>

namespace thickr::ui
{
namespace colours
{
    const juce::Colour bg        { 0xff12161a };
    const juce::Colour panel     { 0xff1c2329 };
    const juce::Colour panelEdge { 0xff2a343c };
    const juce::Colour header    { 0xff0d1013 };
    const juce::Colour text      { 0xffc9d3da };
    const juce::Colour dim       { 0xff6f7d88 };
    const juce::Colour accent    { 0xff2fb8ff }; // azul
    const juce::Colour accent2   { 0xff8ee04e }; // verde
    const juce::Colour warn      { 0xffff6b5a };
    const juce::Colour knobBody  { 0xff2b343c };
}

inline juce::Font uiFont (float size, bool bold = true)
{
    return juce::Font (juce::FontOptions (size).withStyle (bold ? "Bold" : "Regular"));
}

class ThickrLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    ThickrLookAndFeel()
    {
        using namespace juce;
        setColour (ResizableWindow::backgroundColourId, colours::bg);
        setColour (Label::textColourId, colours::text);
        setColour (ComboBox::backgroundColourId, colours::header);
        setColour (ComboBox::outlineColourId, colours::panelEdge);
        setColour (ComboBox::textColourId, colours::text);
        setColour (ComboBox::arrowColourId, colours::accent);
        setColour (PopupMenu::backgroundColourId, colours::panel);
        setColour (PopupMenu::textColourId, colours::text);
        setColour (PopupMenu::highlightedBackgroundColourId, colours::accent.withAlpha (0.35f));
        setColour (PopupMenu::highlightedTextColourId, Colours::white);
        setColour (PopupMenu::headerTextColourId, colours::dim);
        setColour (TextButton::buttonColourId, colours::header);
        setColour (TextButton::buttonOnColourId, colours::accent);
        setColour (TextButton::textColourOffId, colours::dim);
        setColour (TextButton::textColourOnId, colours::header);
        setColour (Slider::textBoxTextColourId, colours::text);
        setColour (BubbleComponent::backgroundColourId, colours::header);
        setColour (BubbleComponent::outlineColourId, colours::accent);
        setColour (TooltipWindow::backgroundColourId, colours::header);
        setColour (TooltipWindow::textColourId, colours::text);
        setColour (TooltipWindow::outlineColourId, colours::panelEdge);
    }

    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider& s) override
    {
        using namespace juce;
        const auto bounds = Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (3.0f);
        const float radius = jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
        const auto  centre = bounds.getCentre();
        const float lineW  = jmax (2.0f, radius * 0.14f);
        const float arcR   = radius - lineW * 0.5f;
        const float angle  = startAngle + pos * (endAngle - startAngle);
        const bool  bipolar = s.getMinimum() < 0.0 && s.getMaximum() > 0.0;
        const float zeroAngle = bipolar ? startAngle + (float) s.valueToProportionOfLength (0.0) * (endAngle - startAngle) : startAngle;
        const auto  col = s.isColourSpecified (Slider::rotarySliderFillColourId) ? s.findColour (Slider::rotarySliderFillColourId)
                                                                                 : colours::accent;

        Path track;
        track.addCentredArc (centre.x, centre.y, arcR, arcR, 0.0f, startAngle, endAngle, true);
        g.setColour (colours::header);
        g.strokePath (track, PathStrokeType (lineW, PathStrokeType::curved, PathStrokeType::rounded));

        if (s.isEnabled())
        {
            Path val;
            val.addCentredArc (centre.x, centre.y, arcR, arcR, 0.0f, jmin (zeroAngle, angle), jmax (zeroAngle, angle), true);
            g.setColour (col);
            g.strokePath (val, PathStrokeType (lineW, PathStrokeType::curved, PathStrokeType::rounded));
        }

        const float bodyR = arcR - lineW * 1.1f;
        g.setGradientFill (ColourGradient (colours::knobBody.brighter (0.25f), centre.x, centre.y - bodyR,
                                           colours::knobBody.darker (0.5f), centre.x, centre.y + bodyR, false));
        g.fillEllipse (Rectangle<float> (bodyR * 2, bodyR * 2).withCentre (centre));
        g.setColour (colours::panelEdge.brighter (0.2f));
        g.drawEllipse (Rectangle<float> (bodyR * 2, bodyR * 2).withCentre (centre), 1.0f);

        const auto tip = centre.getPointOnCircumference (bodyR * 0.85f, angle);
        const auto mid = centre.getPointOnCircumference (bodyR * 0.3f, angle);
        g.setColour (Colours::white.withAlpha (s.isEnabled() ? 0.9f : 0.3f));
        g.drawLine ({ mid, tip }, jmax (1.5f, lineW * 0.6f));
    }

    void drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float sliderPos, float, float,
                           juce::Slider::SliderStyle, juce::Slider& s) override
    {
        using namespace juce;
        auto r = Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (0.0f, (float) h * 0.25f);
        g.setColour (colours::header);
        g.fillRoundedRectangle (r, 3.0f);
        const float zeroX = (float) x + (float) s.valueToProportionOfLength (s.getMinimum() < 0 ? 0.0 : s.getMinimum()) * (float) w;
        const float v = jlimit (r.getX(), r.getRight(), sliderPos);
        g.setColour (s.getValue() < 0 ? colours::accent2 : colours::accent);
        g.fillRoundedRectangle (Rectangle<float> (jmin (zeroX, v), r.getY(), std::abs (v - zeroX), r.getHeight()), 3.0f);
        g.setColour (colours::dim.withAlpha (0.6f));
        g.drawVerticalLine ((int) zeroX, r.getY(), r.getBottom());
    }

    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down) override
    {
        using namespace juce;
        auto r = b.getLocalBounds().toFloat().reduced (1.0f);
        const bool on = b.getToggleState();
        auto fill = on ? b.findColour (TextButton::buttonOnColourId) : b.findColour (TextButton::buttonColourId);
        if (over) fill = fill.brighter (0.12f);
        if (down) fill = fill.darker (0.15f);
        g.setColour (fill);
        g.fillRoundedRectangle (r, 4.0f);
        g.setColour (on ? fill.brighter (0.3f) : colours::panelEdge);
        g.drawRoundedRectangle (r, 4.0f, 1.0f);
    }

    juce::Font getTextButtonFont (juce::TextButton&, int h) override { return uiFont (juce::jmin (13.0f, (float) h * 0.55f)); }

    void drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box) override
    {
        using namespace juce;
        auto r = Rectangle<float> (0, 0, (float) w, (float) h).reduced (0.5f);
        g.setColour (box.findColour (ComboBox::backgroundColourId));
        g.fillRoundedRectangle (r, 4.0f);
        g.setColour (box.findColour (ComboBox::outlineColourId));
        g.drawRoundedRectangle (r, 4.0f, 1.0f);
        Path arrow;
        const float ax = (float) w - 12.0f, ay = (float) h * 0.5f;
        arrow.addTriangle (ax - 4, ay - 2, ax + 4, ay - 2, ax, ay + 3);
        g.setColour (box.findColour (ComboBox::arrowColourId));
        g.fillPath (arrow);
    }

    juce::Font getComboBoxFont (juce::ComboBox& b) override { return uiFont (juce::jmin (13.0f, (float) b.getHeight() * 0.6f)); }
    juce::Font getPopupMenuFont() override { return uiFont (14.0f, false); }
    juce::Font getLabelFont (juce::Label& l) override { return uiFont (l.getFont().getHeight()); }

    void positionComboBoxText (juce::ComboBox& box, juce::Label& label) override
    {
        label.setBounds (4, 0, box.getWidth() - 20, box.getHeight());
        label.setFont (getComboBoxFont (box));
        label.setJustificationType (juce::Justification::centredLeft);
    }
};
} // namespace thickr::ui
