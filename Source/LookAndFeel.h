#pragma once

#include <JuceHeader.h>

// Tema "fuoco" basato sul logo di BACKQUALIZER: nero profondo, rosso, arancio, ambra.
namespace Palette
{
    const juce::Colour background   { 0xff0a0708 };
    const juce::Colour panel        { 0xff151011 };
    const juce::Colour panelLight   { 0xff201617 };
    const juce::Colour outline      { 0xff3b201c };
    const juce::Colour text         { 0xfff5e9df };
    const juce::Colour textDim      { 0xffa48b80 };
    const juce::Colour accent       { 0xffff4d1a };   // arancio-rosso fuoco
    const juce::Colour fireRed      { 0xffe8151b };
    const juce::Colour fireOrange   { 0xffff7a1a };
    const juce::Colour fireYellow   { 0xffffc21f };
    const juce::Colour mute         { 0xffff7a1a };
    const juce::Colour solo         { 0xffffc21f };
    const juce::Colour danger       { 0xffff2020 };

    inline juce::Colour trackColour (int i)
    {
        static const juce::uint32 cols[] = { 0xffe8151b, 0xffff7a1a, 0xffffc21f, 0xffff4d1a,
                                             0xffb3121a, 0xffffa040, 0xffd4321e, 0xffffde59 };
        return juce::Colour (cols[(size_t) juce::jmax (0, i) % std::size (cols)]);
    }

    inline juce::ColourGradient fireGradient (juce::Rectangle<float> r, bool vertical = true)
    {
        juce::ColourGradient g (fireYellow, vertical ? r.getX() : r.getX(), vertical ? r.getBottom() : r.getY(),
                                fireRed,    vertical ? r.getX() : r.getRight(), vertical ? r.getY() : r.getY(), false);
        g.addColour (0.5, fireOrange);
        return g;
    }
}

class StudioLookAndFeel : public juce::LookAndFeel_V4
{
public:
    StudioLookAndFeel()
        : LookAndFeel_V4 (juce::LookAndFeel_V4::ColourScheme (
              Palette::background, Palette::panel, Palette::panelLight, Palette::outline,
              Palette::text, Palette::accent, juce::Colours::white, Palette::accent, Palette::text))
    {
        setColour (juce::TextButton::buttonColourId, Palette::panelLight);
        setColour (juce::TextButton::buttonOnColourId, Palette::accent);
        setColour (juce::TextButton::textColourOffId, Palette::text);
        setColour (juce::ComboBox::backgroundColourId, juce::Colour (0xff100b0c));
        setColour (juce::ComboBox::outlineColourId, Palette::outline);
        setColour (juce::ComboBox::arrowColourId, Palette::fireOrange);
        setColour (juce::Slider::trackColourId, Palette::fireOrange);
        setColour (juce::Slider::backgroundColourId, juce::Colour (0xff050304));
        setColour (juce::Slider::thumbColourId, juce::Colour (0xfff5e9df));
        setColour (juce::Slider::rotarySliderFillColourId, Palette::fireOrange);
        setColour (juce::Slider::rotarySliderOutlineColourId, juce::Colour (0xff050304));
        setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        setColour (juce::Slider::textBoxTextColourId, Palette::text);
        setColour (juce::Label::textColourId, Palette::text);
        setColour (juce::PopupMenu::backgroundColourId, Palette::panel);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, Palette::fireRed.withAlpha (0.75f));
        setColour (juce::PopupMenu::textColourId, Palette::text);
        setColour (juce::ScrollBar::thumbColourId, Palette::outline.brighter (0.2f));
        setColour (juce::ResizableWindow::backgroundColourId, Palette::background);
        setColour (juce::TooltipWindow::backgroundColourId, Palette::panelLight);
        setColour (juce::TooltipWindow::textColourId, Palette::text);
        setColour (juce::TooltipWindow::outlineColourId, Palette::fireRed);
        setColour (juce::ListBox::backgroundColourId, Palette::panel);
        setColour (juce::TableHeaderComponent::backgroundColourId, Palette::panelLight);
        setColour (juce::TableHeaderComponent::textColourId, Palette::text);
        setColour (juce::TableHeaderComponent::outlineColourId, Palette::outline);
        setColour (juce::ProgressBar::foregroundColourId, Palette::fireOrange);
        setColour (juce::AlertWindow::backgroundColourId, Palette::panel);
        setColour (juce::AlertWindow::outlineColourId, Palette::fireRed);
        setColour (juce::TextEditor::backgroundColourId, juce::Colour (0xff100b0c));
        setColour (juce::TextEditor::outlineColourId, Palette::outline);
        setColour (juce::TextEditor::focusedOutlineColourId, Palette::fireOrange);
        setColour (juce::ToggleButton::tickColourId, Palette::fireOrange);
    }

    juce::Font getTextButtonFont (juce::TextButton&, int buttonHeight) override
    {
        return juce::Font (juce::FontOptions (juce::jmin (14.0f, (float) buttonHeight * 0.55f), juce::Font::bold));
    }

    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& bg,
                               bool highlighted, bool down) override
    {
        auto r = b.getLocalBounds().toFloat().reduced (0.5f);
        auto c = bg;
        if (down)             c = c.brighter (0.25f);
        else if (highlighted) c = c.brighter (0.12f);

        g.setGradientFill (juce::ColourGradient (c.brighter (0.08f), r.getX(), r.getY(),
                                                 c.darker (0.25f), r.getX(), r.getBottom(), false));
        g.fillRoundedRectangle (r, 4.0f);
        g.setColour (highlighted ? Palette::fireOrange.withAlpha (0.8f) : Palette::outline.brighter (0.15f));
        g.drawRoundedRectangle (r, 4.0f, 1.0f);
    }

    void drawLinearSlider (juce::Graphics& g, int x, int y, int width, int height,
                           float sliderPos, float, float, const juce::Slider::SliderStyle style, juce::Slider& s) override
    {
        if (style != juce::Slider::LinearHorizontal)
        {
            LookAndFeel_V4::drawLinearSlider (g, x, y, width, height, sliderPos, 0, 0, style, s);
            return;
        }

        auto bounds = juce::Rectangle<float> ((float) x, (float) y, (float) width, (float) height);
        auto track = bounds.withSizeKeepingCentre (bounds.getWidth(), 6.0f);
        g.setColour (juce::Colour (0xff050304));
        g.fillRoundedRectangle (track, 3.0f);
        g.setColour (Palette::outline);
        g.drawRoundedRectangle (track, 3.0f, 1.0f);

        auto filled = track.withRight (sliderPos);
        g.setGradientFill (Palette::fireGradient (track, false));
        g.fillRoundedRectangle (filled, 3.0f);

        // 0 dB marker
        auto zeroX = (float) s.getPositionOfValue (0.0);
        g.setColour (Palette::textDim.withAlpha (0.6f));
        g.drawVerticalLine ((int) zeroX, track.getY() - 4.0f, track.getBottom() + 4.0f);

        auto thumb = juce::Rectangle<float> (10.0f, 18.0f).withCentre ({ sliderPos, track.getCentreY() });
        g.setColour (juce::Colour (0xfff5e9df));
        g.fillRoundedRectangle (thumb, 2.5f);
        g.setColour (Palette::fireRed);
        g.fillRect (thumb.withSizeKeepingCentre (2.0f, thumb.getHeight() - 6.0f));
    }

    void drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height, float pos,
                           float startAngle, float endAngle, juce::Slider&) override
    {
        auto bounds = juce::Rectangle<int> (x, y, width, height).toFloat().reduced (4.0f);
        auto radius = juce::jmin (bounds.getWidth(), bounds.getHeight()) / 2.0f;
        auto centre = bounds.getCentre();
        auto angle = startAngle + pos * (endAngle - startAngle);
        auto midAngle = (startAngle + endAngle) * 0.5f;
        const float lw = 3.5f;
        auto arcR = radius - lw * 0.5f;

        juce::Path bg;
        bg.addCentredArc (centre.x, centre.y, arcR, arcR, 0.0f, startAngle, endAngle, true);
        g.setColour (juce::Colour (0xff050304));
        g.strokePath (bg, juce::PathStrokeType (lw, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        juce::Path val;
        val.addCentredArc (centre.x, centre.y, arcR, arcR, 0.0f, juce::jmin (midAngle, angle), juce::jmax (midAngle, angle), true);
        g.setColour (Palette::fireOrange);
        g.strokePath (val, juce::PathStrokeType (lw, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        auto knobR = radius - lw - 3.0f;
        g.setGradientFill (juce::ColourGradient (Palette::panelLight.brighter (0.2f), centre.x, centre.y - knobR,
                                                 juce::Colour (0xff070505), centre.x, centre.y + knobR, false));
        g.fillEllipse (juce::Rectangle<float> (knobR * 2.0f, knobR * 2.0f).withCentre (centre));

        juce::Point<float> tip (centre.x + knobR * 0.85f * std::sin (angle), centre.y - knobR * 0.85f * std::cos (angle));
        g.setColour (Palette::fireYellow);
        g.drawLine ({ centre, tip }, 2.0f);
    }

    void drawComboBox (juce::Graphics& g, int width, int height, bool, int, int, int, int, juce::ComboBox& box) override
    {
        auto r = juce::Rectangle<int> (0, 0, width, height).toFloat().reduced (0.5f);
        g.setColour (box.findColour (juce::ComboBox::backgroundColourId));
        g.fillRoundedRectangle (r, 4.0f);
        g.setColour (box.hasKeyboardFocus (true) ? Palette::fireOrange : Palette::outline);
        g.drawRoundedRectangle (r, 4.0f, 1.0f);

        juce::Path arrow;
        auto ax = (float) width - 14.0f, ay = (float) height * 0.5f;
        arrow.addTriangle (ax - 4.0f, ay - 2.0f, ax + 4.0f, ay - 2.0f, ax, ay + 3.0f);
        g.setColour (Palette::fireOrange);
        g.fillPath (arrow);
    }

    void drawProgressBar (juce::Graphics& g, juce::ProgressBar&, int width, int height, double progress, const juce::String& text) override
    {
        auto r = juce::Rectangle<float> (0, 0, (float) width, (float) height);
        g.setColour (juce::Colour (0xff050304));
        g.fillRoundedRectangle (r, 4.0f);
        if (progress >= 0.0 && progress <= 1.0)
        {
            g.setGradientFill (Palette::fireGradient (r, false));
            g.fillRoundedRectangle (r.withWidth (r.getWidth() * (float) progress), 4.0f);
        }
        g.setColour (Palette::text);
        g.drawText (text, r, juce::Justification::centred);
    }
};
