#pragma once
// Stile delle finestre degli effetti integrati: testata con logo e nome, pannelli neri con bordo sottile,
// manopole ad anello con il valore al centro, curve arancio fuoco con un leggero bagliore.
// (incluso da AuditionEffects.h prima delle interfacce degli effetti)

namespace AuditionFx
{
    /** Colori delle finestre degli effetti (nascondono quelli globali dentro AuditionFx). */
    namespace Palette
    {
        const Colour background   { 0xff0b0b0b };
        const Colour panel        { 0xff111111 };   // fondo della finestra (sotto c'e' una sfumatura)
        const Colour panelLight   { 0xff262626 };   // binari e anelli spenti
        const Colour outline      { 0xff5a5a5a };   // bordi dei pannelli
        const Colour grid         { 0xff262626 };
        const Colour text         { 0xffffffff };
        const Colour textDim      { 0xffa3a3a3 };
        const Colour focus        { 0xffffd34d };
        const Colour accent       { 0xffff7a1a };   // arancio fuoco
        const Colour accentLight  { 0xffffb357 };
        const Colour fireRed      { 0xffff4d12 };
        const Colour fireOrange   { 0xffff7a1a };
        const Colour fireYellow   { 0xffffb347 };
        const Colour mute         { 0xffe5484d };
        const Colour danger       { 0xffff2020 };
    }

    inline FontOptions uiFont (float size, int style = Font::plain) { return FontOptions ("Segoe UI", size, style); }

    class PluginLook : public LookAndFeel_V4
    {
    public:
        PluginLook()
        {
            using namespace Palette;
            setColour (ResizableWindow::backgroundColourId, panel);
            setColour (Label::textColourId, text);
            setColour (Slider::textBoxTextColourId, text);
            setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
            setColour (Slider::textBoxBackgroundColourId, Colours::transparentBlack);
            setColour (Slider::textBoxHighlightColourId, accent.withAlpha (0.5f));
            setColour (TextEditor::backgroundColourId, Colour (0xff080808));
            setColour (TextEditor::textColourId, text);
            setColour (TextEditor::outlineColourId, outline);
            setColour (TextEditor::focusedOutlineColourId, accent);
            setColour (TextEditor::highlightColourId, accent.withAlpha (0.45f));
            setColour (CaretComponent::caretColourId, accent);
            setColour (ComboBox::backgroundColourId, Colour (0xff0a0a0a));
            setColour (ComboBox::textColourId, accent);
            setColour (ComboBox::outlineColourId, Colour (0xff6a6a6a));
            setColour (ComboBox::arrowColourId, text);
            setColour (PopupMenu::backgroundColourId, Colour (0xff141414));
            setColour (PopupMenu::textColourId, text);
            setColour (PopupMenu::highlightedBackgroundColourId, accent.withAlpha (0.25f));
            setColour (PopupMenu::highlightedTextColourId, accentLight);
            setColour (ToggleButton::textColourId, text);
            setColour (ToggleButton::tickColourId, accent);
            setColour (TooltipWindow::backgroundColourId, Colour (0xff181818));
            setColour (TooltipWindow::textColourId, text);
            setColour (TooltipWindow::outlineColourId, outline);
            setColour (TextButton::buttonColourId, Colour (0xff1a1a1a));
            setColour (TextButton::textColourOffId, text);
            setColour (TextButton::buttonOnColourId, accent);
            setColour (TextButton::textColourOnId, Colours::black);
        }

        Font getLabelFont (Label& l) override
        {
            const auto f = l.getFont();
            return f.getTypefaceName() == Font::getDefaultSansSerifFontName() ? Font (uiFont (f.getHeight() * 0.95f, f.getStyleFlags())) : f;
        }
        Font getComboBoxFont (ComboBox& b) override { return Font (uiFont (jmin (14.0f, (float) b.getHeight() * 0.6f))); }
        Font getPopupMenuFont() override { return Font (uiFont (14.0f)); }
        Font getTextButtonFont (TextButton&, int h) override { return Font (uiFont (jmin (14.0f, (float) h * 0.6f))); }
        Label* createSliderTextBox (Slider& s) override
        {
            auto* l = LookAndFeel_V4::createSliderTextBox (s);
            l->setFont (Font (uiFont (13.0f)));
            return l;
        }

        // ---------------------------------------------------------------- manopola ad anello
        void drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, Slider& s) override
        {
            using namespace Palette;
            auto b = Rectangle<int> (x, y, w, h).toFloat().reduced (2.0f);
            const float d = jmin (b.getWidth(), b.getHeight(), s.getProperties().contains ("bq.big") ? 120.0f : 74.0f);
            const float lw = jlimit (4.0f, 9.0f, d * 0.12f);
            const float r = d * 0.5f - lw * 0.5f - 1.0f;
            const auto c = b.getCentre();
            const float ang = a0 + pos * (a1 - a0);
            const bool on = s.isEnabled();

            // disco scuro dentro l'anello
            g.setGradientFill (ColourGradient (Colour (0xff1c1c1c), c.x, c.y - r, Colour (0xff070707), c.x, c.y + r, false));
            g.fillEllipse (Rectangle<float> (2.0f * (r - lw * 0.5f), 2.0f * (r - lw * 0.5f)).withCentre (c));

            Path track; track.addCentredArc (c.x, c.y, r, r, 0.0f, a0, a1, true);
            g.setColour (panelLight);
            g.strokePath (track, PathStrokeType (lw, PathStrokeType::curved, PathStrokeType::butt));

            // da 0 se il range lo comprende (es. guadagni), altrimenti dall'inizio
            float from = a0;
            if (s.getMinimum() < 0.0 && s.getMaximum() > 0.0) from = a0 + (float) s.valueToProportionOfLength (0.0) * (a1 - a0);
            if (std::abs (ang - from) > 0.001f)
            {
                Path val; val.addCentredArc (c.x, c.y, r, r, 0.0f, jmin (from, ang), jmax (from, ang), true);
                const auto col = on ? accent : textDim.darker (0.6f);
                g.setColour (col.withAlpha (0.10f));   // bagliore
                g.strokePath (val, PathStrokeType (lw * 2.0f, PathStrokeType::curved, PathStrokeType::butt));
                g.setGradientFill (ColourGradient (col.darker (0.25f), c.x - r, c.y + r, on ? accentLight : col, c.x + r, c.y - r, false));
                g.strokePath (val, PathStrokeType (lw, PathStrokeType::curved, PathStrokeType::butt));
            }
            if (s.getTextBoxPosition() == Slider::NoTextBox)
            {
                g.setColour (on ? text : textDim);
                g.setFont (uiFont (jlimit (10.0f, 14.0f, r * 0.42f)));
                g.drawFittedText (s.getTextFromValue (s.getValue()), Rectangle<float> (r * 1.7f, r).withCentre (c).toNearestInt(), Justification::centred, 1, 0.8f);
            }
            if (s.hasKeyboardFocus (false))
            {
                g.setColour (focus);
                g.drawEllipse (Rectangle<float> (2.0f * r + lw + 4.0f, 2.0f * r + lw + 4.0f).withCentre (c), 1.5f);
            }
        }

        // ---------------------------------------------------------------- barra orizzontale (come Mix/Gain)
        void drawLinearSlider (Graphics& g, int x, int y, int w, int h, float sp, float, float, const Slider::SliderStyle st, Slider& s) override
        {
            using namespace Palette;
            auto b = Rectangle<int> (x, y, w, h).toFloat();
            const bool on = s.isEnabled();
            if (st == Slider::LinearVertical)
            {
                auto tr = b.withSizeKeepingCentre (6.0f, b.getHeight());
                g.setColour (Colour (0xff050505)); g.fillRoundedRectangle (tr, 3.0f);
                g.setColour (outline); g.drawRoundedRectangle (tr, 3.0f, 1.0f);
                auto fill = tr.withTop (sp);
                g.setGradientFill (ColourGradient (accentLight, 0, tr.getY(), accent.darker (0.3f), 0, tr.getBottom(), false));
                if (on) g.fillRoundedRectangle (fill, 3.0f);
                g.setColour (Colour (0xffd9d9d9));
                g.fillEllipse (Rectangle<float> (14.0f, 14.0f).withCentre ({ tr.getCentreX(), sp }));
                g.setColour (Colour (0xff3a3a3a));
                g.drawEllipse (Rectangle<float> (14.0f, 14.0f).withCentre ({ tr.getCentreX(), sp }), 1.0f);
                if (s.hasKeyboardFocus (false)) { g.setColour (focus); g.drawEllipse (Rectangle<float> (19.0f, 19.0f).withCentre ({ tr.getCentreX(), sp }), 1.5f); }
                return;
            }
            if (st != Slider::LinearHorizontal) { LookAndFeel_V4::drawLinearSlider (g, x, y, w, h, sp, 0, 0, st, s); return; }
            auto tr = b.withSizeKeepingCentre (b.getWidth(), jmin (14.0f, b.getHeight() - 4.0f));
            g.setColour (Colour (0xff050505)); g.fillRect (tr);
            float from = tr.getX();
            if (s.getMinimum() < 0.0 && s.getMaximum() > 0.0) from = (float) s.getPositionOfValue (0.0);
            auto fill = Rectangle<float>::leftTopRightBottom (jmin (from, sp), tr.getY(), jmax (from, sp), tr.getBottom());
            g.setGradientFill (ColourGradient (on ? accent.darker (0.2f) : textDim.darker (0.6f), tr.getX(), 0, on ? accentLight : textDim, tr.getRight(), 0, false));
            g.fillRect (fill);
            g.setColour (outline);
            g.drawRect (tr, 1.0f);
            if (s.hasKeyboardFocus (false)) { g.setColour (focus); g.drawRect (tr.expanded (2.0f), 1.5f); }
        }

        // ---------------------------------------------------------------- menu a tendina
        void drawComboBox (Graphics& g, int w, int h, bool, int, int, int, int, ComboBox& box) override
        {
            using namespace Palette;
            auto r = Rectangle<float> (0, 0, (float) w, (float) h).reduced (0.5f);
            g.setColour (box.findColour (ComboBox::backgroundColourId));
            g.fillRoundedRectangle (r, 3.0f);
            g.setColour (box.hasKeyboardFocus (true) ? focus : box.findColour (ComboBox::outlineColourId));
            g.drawRoundedRectangle (r, 3.0f, 1.0f);
            Path tri;
            const float ax = (float) w - 15.0f, ay = (float) h * 0.5f;
            tri.addTriangle (ax - 5.0f, ay - 3.0f, ax + 5.0f, ay - 3.0f, ax, ay + 3.5f);
            g.setColour (box.isEnabled() ? text : textDim);
            g.fillPath (tri);
        }
        void positionComboBoxText (ComboBox& box, Label& l) override
        {
            l.setBounds (6, 1, box.getWidth() - 28, box.getHeight() - 2);
            l.setFont (getComboBoxFont (box));
            l.setJustificationType (Justification::centredLeft);
        }

        // ---------------------------------------------------------------- casella di spunta
        void drawToggleButton (Graphics& g, ToggleButton& b, bool hi, bool) override
        {
            using namespace Palette;
            const float sz = 15.0f;
            auto box = Rectangle<float> (2.0f, ((float) b.getHeight() - sz) * 0.5f, sz, sz);
            g.setColour (Colour (0xff050505)); g.fillRoundedRectangle (box, 2.0f);
            g.setColour (b.hasKeyboardFocus (false) ? focus : (hi ? textDim : outline.brighter (0.2f)));
            g.drawRoundedRectangle (box, 2.0f, 1.0f);
            if (b.getToggleState())
            {
                g.setColour (b.isEnabled() ? accent : textDim);
                g.fillRoundedRectangle (box.reduced (3.5f), 1.5f);
            }
            g.setColour (b.isEnabled() ? text : textDim);
            g.setFont (uiFont (14.0f));
            g.drawFittedText (b.getButtonText(), b.getLocalBounds().withTrimmedLeft ((int) sz + 8), Justification::centredLeft, 2);
        }

        void drawTooltip (Graphics& g, const String& t, int w, int h) override
        {
            g.fillAll (findColour (TooltipWindow::backgroundColourId));
            g.setColour (findColour (TooltipWindow::outlineColourId));
            g.drawRect (0, 0, w, h);
            AttributedString s; s.setJustification (Justification::centredLeft);
            s.append (t, Font (uiFont (13.5f)), Palette::text);
            TextLayout tl; tl.createLayoutWithBalancedLineLengths (s, (float) w - 16.0f);
            tl.draw (g, Rectangle<float> (8.0f, 6.0f, (float) w - 16.0f, (float) h - 12.0f));
        }
        Rectangle<int> getTooltipBounds (const String& t, Point<int> p, Rectangle<int> area) override
        {
            AttributedString s; s.append (t, Font (uiFont (13.5f)));
            TextLayout tl; tl.createLayoutWithBalancedLineLengths (s, 360.0f);
            const int w = (int) tl.getWidth() + 18, h = (int) tl.getHeight() + 14;
            return Rectangle<int> (p.x > area.getCentreX() ? p.x - (w + 12) : p.x + 24, p.y > area.getCentreY() ? p.y - (h + 6) : p.y + 6, w, h).constrainedWithin (area);
        }

        // ---------------------------------------------------------------- pezzi comuni
        /** Pannello nero con bordo sottile (grafici, misure). */
        static void panelBox (Graphics& g, Rectangle<float> r)
        {
            g.setColour (Colours::black);
            g.fillRect (r);
            g.setColour (Palette::outline);
            g.drawRect (r, 1.0f);
        }
        /** Curva arancio con bagliore. */
        static void glowCurve (Graphics& g, const Path& p, float thick = 2.5f, Colour c = Palette::accent)
        {
            g.setColour (c.withAlpha (0.12f)); g.strokePath (p, PathStrokeType (thick * 4.0f, PathStrokeType::curved, PathStrokeType::rounded));
            g.setColour (c.withAlpha (0.25f)); g.strokePath (p, PathStrokeType (thick * 2.2f, PathStrokeType::curved, PathStrokeType::rounded));
            g.setColour (c.brighter (0.15f));  g.strokePath (p, PathStrokeType (thick, PathStrokeType::curved, PathStrokeType::rounded));
        }

        static PluginLook& get() { static PluginLook l; return l; }
    };
}
