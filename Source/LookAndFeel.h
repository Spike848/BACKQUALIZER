#pragma once

#include <JuceHeader.h>

// Tema "fuoco" basato sul logo di BACKQUALIZER: nero profondo, rosso, arancio, ambra.
namespace Palette
{
    // contrasti pensati per la leggibilita' (testo secondario >= 7:1 sul fondo)
    // stile "terminale": nero, testo bianco, bordi sottili grigi, angoli vivi
    const juce::Colour background   { 0xff000000 };
    const juce::Colour panel        { 0xff050505 };
    const juce::Colour panelLight   { 0xff141414 };
    const juce::Colour outline      { 0xff303030 };
    const juce::Colour text         { 0xffffffff };
    const juce::Colour textDim      { 0xffa0a0a0 };
    const juce::Colour focus        { 0xffffd34d };   // anello di focus da tastiera
    const juce::Colour accent       { 0xffff4d1a };   // arancio-rosso fuoco
    const juce::Colour fireRed      { 0xffe8151b };
    const juce::Colour fireOrange   { 0xffff7a1a };
    const juce::Colour fireYellow   { 0xffffc21f };
    const juce::Colour mute         { 0xffe5484d };   // rosso: traccia muta (diverso dall'arancio delle azioni)
    const juce::Colour solo         { 0xfff5c400 };   // giallo: solo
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


// Stili e icone dell'interfaccia: si impostano sulle proprieta' del componente, il LookAndFeel li disegna.
namespace Ui
{
    /** "primary" (azione principale), "ghost" (trasparente, appare al passaggio), "pill" (interruttore tondo), "chip" (effetto). */
    inline void style (juce::Component& c, const char* s)       { c.getProperties().set ("bq.style", s); }
    inline void icon (juce::Component& c, const char* name)     { c.getProperties().set ("bq.icon", name); }
    inline juce::String styleOf (const juce::Component& c)       { return c.getProperties()["bq.style"].toString(); }

    /** Icone a tratto disegnate in un quadrato r. */
    inline void drawIcon (juce::Graphics& g, const juce::String& name, juce::Rectangle<float> r, juce::Colour c)
    {
        using namespace juce;
        const float s = jmin (r.getWidth(), r.getHeight());
        r = r.withSizeKeepingCentre (s, s);
        const float lw = jmax (1.4f, s * 0.1f);
        auto P = [&] (float x, float y) { return Point<float> (r.getX() + x * s, r.getY() + y * s); };
        Path p;
        auto line = [&] (float x1, float y1, float x2, float y2) { p.startNewSubPath (P (x1, y1)); p.lineTo (P (x2, y2)); };
        bool fill = false;

        if (name == "trash")
        {
            line (0.18f, 0.27f, 0.82f, 0.27f);
            line (0.40f, 0.27f, 0.40f, 0.15f); line (0.40f, 0.15f, 0.60f, 0.15f); line (0.60f, 0.15f, 0.60f, 0.27f);
            line (0.27f, 0.27f, 0.32f, 0.86f); line (0.32f, 0.86f, 0.68f, 0.86f); line (0.68f, 0.86f, 0.73f, 0.27f);
            line (0.43f, 0.42f, 0.44f, 0.72f); line (0.57f, 0.42f, 0.56f, 0.72f);
        }
        else if (name == "lock")
        {
            p.addRectangle (P (0.22f, 0.46f).x, P (0.22f, 0.46f).y, 0.56f * s, 0.40f * s);
            line (0.34f, 0.46f, 0.34f, 0.30f); line (0.34f, 0.30f, 0.42f, 0.18f); line (0.42f, 0.18f, 0.58f, 0.18f);
            line (0.58f, 0.18f, 0.66f, 0.30f); line (0.66f, 0.30f, 0.66f, 0.46f);
        }
        else if (name == "plus")        { line (0.5f, 0.15f, 0.5f, 0.85f); line (0.15f, 0.5f, 0.85f, 0.5f); }
        else if (name == "close")  { line (0.22f, 0.22f, 0.78f, 0.78f); line (0.78f, 0.22f, 0.22f, 0.78f); }
        else if (name == "new")
        {
            p.startNewSubPath (P (0.22f, 0.08f)); p.lineTo (P (0.6f, 0.08f)); p.lineTo (P (0.8f, 0.28f)); p.lineTo (P (0.8f, 0.92f));
            p.lineTo (P (0.22f, 0.92f)); p.closeSubPath();
            line (0.58f, 0.08f, 0.58f, 0.3f); line (0.58f, 0.3f, 0.8f, 0.3f);
        }
        else if (name == "open")
        {
            p.startNewSubPath (P (0.08f, 0.82f)); p.lineTo (P (0.08f, 0.2f)); p.lineTo (P (0.38f, 0.2f)); p.lineTo (P (0.46f, 0.3f));
            p.lineTo (P (0.84f, 0.3f)); p.lineTo (P (0.84f, 0.42f));
            p.startNewSubPath (P (0.08f, 0.82f)); p.lineTo (P (0.24f, 0.44f)); p.lineTo (P (0.95f, 0.44f)); p.lineTo (P (0.8f, 0.82f)); p.closeSubPath();
        }
        else if (name == "save" || name == "saveas")
        {
            p.startNewSubPath (P (0.12f, 0.12f)); p.lineTo (P (0.72f, 0.12f)); p.lineTo (P (0.88f, 0.28f)); p.lineTo (P (0.88f, 0.88f));
            p.lineTo (P (0.12f, 0.88f)); p.closeSubPath();
            p.addRectangle (Rectangle<float> (P (0.3f, 0.12f), P (0.62f, 0.34f)));
            p.addRectangle (Rectangle<float> (P (0.28f, 0.56f), P (0.72f, 0.88f)));
            if (name == "saveas") { line (0.62f, 0.72f, 0.98f, 0.72f); line (0.8f, 0.54f, 0.8f, 0.9f); }
        }
        else if (name == "audio")   // altoparlante con onde
        {
            p.startNewSubPath (P (0.1f, 0.38f)); p.lineTo (P (0.28f, 0.38f)); p.lineTo (P (0.5f, 0.18f)); p.lineTo (P (0.5f, 0.82f));
            p.lineTo (P (0.28f, 0.62f)); p.lineTo (P (0.1f, 0.62f)); p.closeSubPath();
            p.addCentredArc (P (0.5f, 0.5f).x, P (0.5f, 0.5f).y, s * 0.2f, s * 0.2f, 0.0f, 0.75f, 2.4f, true);
            p.addCentredArc (P (0.5f, 0.5f).x, P (0.5f, 0.5f).y, s * 0.36f, s * 0.36f, 0.0f, 0.75f, 2.4f, true);
        }
        else if (name == "plug")    // modulo plugin
        {
            p.addRectangle (Rectangle<float> (P (0.14f, 0.34f), P (0.86f, 0.86f)));
            line (0.36f, 0.1f, 0.36f, 0.34f); line (0.64f, 0.1f, 0.64f, 0.34f);
            line (0.3f, 0.6f, 0.7f, 0.6f);
        }
        else if (name == "preset")  // cursori
        {
            for (int k = 0; k < 3; ++k)
            {
                const float y = 0.22f + 0.28f * (float) k, kx = k == 1 ? 0.66f : (k == 0 ? 0.34f : 0.5f);
                line (0.1f, y, 0.9f, y);
                p.addEllipse (Rectangle<float> (s * 0.18f, s * 0.18f).withCentre (P (kx, y)));
            }
        }
        else if (name == "test")    // cuffie
        {
            p.addCentredArc (P (0.5f, 0.55f).x, P (0.5f, 0.55f).y, s * 0.38f, s * 0.38f, 0.0f, -1.75f, 1.75f, true);
            p.addRectangle (Rectangle<float> (P (0.08f, 0.52f), P (0.28f, 0.88f)));
            p.addRectangle (Rectangle<float> (P (0.72f, 0.52f), P (0.92f, 0.88f)));
        }
        else if (name == "zoom")
        {
            p.addEllipse (Rectangle<float> (P (0.1f, 0.1f), P (0.66f, 0.66f)));
            line (0.6f, 0.6f, 0.9f, 0.9f);
        }
        else if (name == "power")
        {
            p.addCentredArc (P (0.5f, 0.55f).x, P (0.5f, 0.55f).y, s * 0.34f, s * 0.34f, 0.0f, 0.6f, MathConstants<float>::twoPi - 0.6f, true);
            line (0.5f, 0.1f, 0.5f, 0.5f);
        }
        else if (name == "chev-right") { p.startNewSubPath (P (0.38f, 0.2f)); p.lineTo (P (0.68f, 0.5f)); p.lineTo (P (0.38f, 0.8f)); }
        else if (name == "chev-down")  { p.startNewSubPath (P (0.2f, 0.36f)); p.lineTo (P (0.5f, 0.66f)); p.lineTo (P (0.8f, 0.36f)); }
        else if (name == "dot")        { p.addEllipse (r.reduced (s * 0.3f)); fill = true; }

        g.setColour (c);
        if (fill) g.fillPath (p);
        else      g.strokePath (p, PathStrokeType (lw, PathStrokeType::curved, PathStrokeType::rounded));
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
        setDefaultSansSerifTypefaceName ("Consolas");   // monospazio, come un terminale
        setColour (juce::TextButton::buttonColourId, Palette::panelLight);
        setColour (juce::TextButton::buttonOnColourId, Palette::accent);
        setColour (juce::TextButton::textColourOffId, Palette::text);
        setColour (juce::ComboBox::backgroundColourId, Palette::background);
        setColour (juce::ComboBox::outlineColourId, Palette::outline);
        setColour (juce::ComboBox::arrowColourId, Palette::textDim);
        setColour (juce::Slider::trackColourId, Palette::textDim);
        setColour (juce::Slider::backgroundColourId, juce::Colour (0xff050304));
        setColour (juce::Slider::thumbColourId, juce::Colour (0xfff5e9df));
        setColour (juce::Slider::rotarySliderFillColourId, Palette::text);
        setColour (juce::Slider::rotarySliderOutlineColourId, juce::Colour (0xff050304));
        setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        setColour (juce::Slider::textBoxTextColourId, Palette::text);
        setColour (juce::Label::textColourId, Palette::text);
        setColour (juce::PopupMenu::backgroundColourId, Palette::panel);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, Palette::text);
        setColour (juce::PopupMenu::highlightedTextColourId, Palette::background);
        setColour (juce::PopupMenu::textColourId, Palette::text);
        setColour (juce::ScrollBar::thumbColourId, Palette::outline.brighter (0.5f));
        setColour (juce::ResizableWindow::backgroundColourId, Palette::background);
        setColour (juce::TooltipWindow::backgroundColourId, Palette::panelLight);
        setColour (juce::TooltipWindow::textColourId, Palette::text);
        setColour (juce::TooltipWindow::outlineColourId, Palette::outline.brighter (0.6f));
        setColour (juce::ListBox::backgroundColourId, Palette::panel);
        setColour (juce::TableHeaderComponent::backgroundColourId, Palette::panelLight);
        setColour (juce::TableHeaderComponent::textColourId, Palette::text);
        setColour (juce::TableHeaderComponent::outlineColourId, Palette::outline);
        setColour (juce::ProgressBar::foregroundColourId, Palette::text);
        setColour (juce::AlertWindow::backgroundColourId, Palette::panel);
        setColour (juce::AlertWindow::outlineColourId, Palette::outline.brighter (0.6f));
        setColour (juce::TextEditor::backgroundColourId, Palette::background);
        setColour (juce::TextEditor::outlineColourId, Palette::outline);
        setColour (juce::TextEditor::focusedOutlineColourId, Palette::text);
        setColour (juce::ToggleButton::tickColourId, Palette::text);
    }

    juce::Font getTextButtonFont (juce::TextButton&, int buttonHeight) override
    {
        return juce::Font (juce::FontOptions (juce::jmin (14.0f, (float) buttonHeight * 0.6f)));
    }

    juce::Font getPopupMenuFont() override { return juce::Font (juce::FontOptions (14.0f)); }
    juce::Font getComboBoxFont (juce::ComboBox& b) override { return juce::Font (juce::FontOptions (juce::jmin (15.0f, (float) b.getHeight() * 0.62f))); }
    juce::Font getLabelFont (juce::Label& l) override { return l.getFont(); }

    juce::TextLayout layoutTooltipText (const juce::String& text, juce::Colour colour)   // alloca: niente noexcept
    {
        juce::AttributedString s;
        s.setJustification (juce::Justification::centredLeft);
        s.append (text, juce::Font (juce::FontOptions (14.0f)), colour);
        juce::TextLayout tl;
        tl.createLayoutWithBalancedLineLengths (s, 420.0f);
        return tl;
    }

    juce::Rectangle<int> getTooltipBounds (const juce::String& tipText, juce::Point<int> screenPos, juce::Rectangle<int> parentArea) override
    {
        const auto tl = layoutTooltipText (tipText, juce::Colours::black);
        const int w = (int) (tl.getWidth() + 20.0f), h = (int) (tl.getHeight() + 14.0f);
        return juce::Rectangle<int> (screenPos.x > parentArea.getCentreX() ? screenPos.x - (w + 12) : screenPos.x + 24,
                                     screenPos.y > parentArea.getCentreY() ? screenPos.y - (h + 6) : screenPos.y + 6, w, h)
                   .constrainedWithin (parentArea);
    }

    void drawTooltip (juce::Graphics& g, const juce::String& text, int width, int height) override
    {
        auto r = juce::Rectangle<float> ((float) width, (float) height);
        g.setColour (Palette::panelLight);
        g.fillRect (r);
        g.setColour (Palette::fireOrange.withAlpha (0.7f));
        g.drawRect (r.reduced (0.5f), 1.0f);
        layoutTooltipText (text, Palette::text).draw (g, r.reduced (10.0f, 7.0f));
    }

    void getIdealPopupMenuItemSize (const juce::String& text, bool isSeparator, int standardHeight, int& w, int& h) override
    {
        LookAndFeel_V4::getIdealPopupMenuItemSize (text, isSeparator, standardHeight, w, h);
        if (! isSeparator) h = juce::jmax (h, 28);
    }

    static void drawFocusRing (juce::Graphics& g, juce::Rectangle<float> r, float /*radius*/)
    {
        g.setColour (Palette::focus.withAlpha (0.85f));
        g.drawRect (r.reduced (1.0f), 2.0f);
    }

    void drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool highlighted, bool) override
    {
        const float h = (float) b.getHeight();
        const float box = juce::jmin (18.0f, h - 6.0f);
        auto tick = juce::Rectangle<float> (4.0f, (h - box) * 0.5f, box, box);
        const bool on = b.getToggleState();
        g.setColour (on ? b.findColour (juce::ToggleButton::tickColourId) : juce::Colour (0xff0d0a0b));
        g.fillRect (tick);
        g.setColour (on ? b.findColour (juce::ToggleButton::tickColourId).brighter (0.2f)
                        : (highlighted ? Palette::textDim : Palette::outline.brighter (0.4f)));
        g.drawRect (tick, 1.5f);
        if (on)
        {
            juce::Path p;
            p.startNewSubPath (tick.getX() + box * 0.24f, tick.getCentreY());
            p.lineTo (tick.getX() + box * 0.43f, tick.getBottom() - box * 0.27f);
            p.lineTo (tick.getRight() - box * 0.22f, tick.getY() + box * 0.27f);
            g.setColour (juce::Colour (0xff140d0b));
            g.strokePath (p, juce::PathStrokeType (2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        g.setColour (b.findColour (juce::ToggleButton::textColourId).withMultipliedAlpha (b.isEnabled() ? 1.0f : 0.45f));
        g.setFont (juce::FontOptions (juce::jmin (15.0f, h * 0.6f)));
        g.drawFittedText (b.getButtonText(), b.getLocalBounds().withTrimmedLeft ((int) tick.getRight() + 8).withTrimmedRight (2),
                          juce::Justification::centredLeft, 2, 0.8f);
        if (b.hasKeyboardFocus (false))
            drawFocusRing (g, b.getLocalBounds().toFloat(), 5.0f);
    }

    void drawScrollbar (juce::Graphics& g, juce::ScrollBar&, int x, int y, int width, int height, bool vertical,
                        int thumbStart, int thumbSize, bool over, bool down) override
    {
        auto thumb = vertical ? juce::Rectangle<float> ((float) x, (float) (y + thumbStart), (float) width, (float) thumbSize)
                              : juce::Rectangle<float> ((float) (x + thumbStart), (float) y, (float) thumbSize, (float) height);
        thumb = thumb.reduced (vertical ? 3.0f : 1.0f, vertical ? 1.0f : 3.0f);
        g.setColour (Palette::outline.brighter (over || down ? 0.9f : 0.5f));
        g.fillRect (thumb);
    }

    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& bg,
                               bool highlighted, bool down) override
    {
        // stile piatto e moderno: angoli arrotondati, stato chiaro al passaggio del mouse
        const auto style = Ui::styleOf (b);
        auto r = b.getLocalBounds().toFloat().reduced (0.5f);
        float radius = juce::jmin (7.0f, r.getHeight() * 0.3f);
        const bool on = b.getToggleState();
        auto c = bg;
        if (! b.isEnabled())  c = c.withMultipliedAlpha (0.5f);
        else if (down)        c = c.brighter (0.28f);
        else if (highlighted) c = c.brighter (0.14f);

        if (style == "primary")
        {
            // azione principale: invertita (bianco su nero), come una selezione nel terminale
            g.setColour (down ? Palette::textDim : (highlighted ? juce::Colour (0xffe0e0e0) : Palette::text));
            g.fillRect (r);
        }
        else if (style == "ghost")
        {
            if (on)                        { g.setColour (c); g.fillRect (r); }
            else if (highlighted || down)  { g.setColour (Palette::panelLight.brighter (down ? 0.3f : 0.1f)); g.fillRect (r); }
        }
        else if (style == "pill")
        {
            radius = r.getHeight() * 0.5f;
            g.setColour (on ? c : Palette::panelLight.brighter (highlighted ? 0.12f : 0.0f));
            g.fillRect (r);
            if (! on)
            {
                g.setColour (highlighted ? Palette::text : Palette::outline.brighter (0.3f));
                g.drawRect (r, 1.0f);
            }
        }
        else if (style == "dashed")
        {
            juce::Path outline;
            outline.addRectangle (r.reduced (1.0f));
            juce::Path dashed;
            const float dashes[] = { 6.0f, 5.0f };
            juce::PathStrokeType (1.2f).createDashedStroke (dashed, outline, dashes, 2);
            if (highlighted || down) { g.setColour (Palette::panel.brighter (down ? 0.2f : 0.08f)); g.fillRect (r.reduced (1.0f)); }
            g.setColour (highlighted ? Palette::text : Palette::outline.brighter (0.5f));
            g.fillPath (dashed);
        }
        else if (style == "chip")
        {
            radius = juce::jmin (6.0f, r.getHeight() * 0.3f);
            g.setColour (c);
            g.fillRect (r);
            g.setColour (highlighted ? Palette::text : Palette::outline.brighter (0.3f));
            g.drawRect (r, 1.0f);
        }
        else
        {
            g.setColour (c);
            g.fillRect (r);
            g.setColour (highlighted ? Palette::text : Palette::outline.brighter (0.35f));
            g.drawRect (r, 1.0f);
        }
        if (b.hasKeyboardFocus (false))
            drawFocusRing (g, r, radius);
    }

    void drawButtonText (juce::Graphics& g, juce::TextButton& b, bool highlighted, bool down) override
    {
        const auto iconName = b.getProperties()["bq.icon"].toString();
        if (Ui::styleOf (b) == "chip")
        {
            // chip: punto colorato (se c'e') e testo allineato a sinistra, con "..." se non ci sta
            auto area = b.getLocalBounds().toFloat().reduced (10.0f, 0.0f);
            if (b.getProperties().contains ("bq.dot"))
            {
                const auto dot = juce::Colour ((juce::uint32) (juce::int64) b.getProperties()["bq.dot"]);
                const auto c = juce::Point<float> (area.getX() + 3.0f, area.getCentreY());
                if ((bool) b.getProperties()["bq.dotHover"])
                {
                    // al passaggio: il quadratino diventa un pulsante (cornice e alone)
                    g.setColour (dot.withAlpha (0.25f));
                    g.fillRect (juce::Rectangle<float> (14.0f, 14.0f).withCentre (c));
                    g.setColour (dot.brighter (0.4f));
                    g.drawRect (juce::Rectangle<float> (14.0f, 14.0f).withCentre (c), 1.0f);
                }
                g.setColour (dot);
                g.fillRect (juce::Rectangle<float> (6.0f, 6.0f).withCentre (c));
                area.removeFromLeft (14.0f);
            }
            g.setFont (juce::FontOptions (juce::jmin (13.0f, (float) b.getHeight() * 0.62f)));
            g.setColour (b.findColour (juce::TextButton::textColourOffId).withMultipliedAlpha (b.isEnabled() ? 1.0f : 0.5f));
            g.drawText (b.getButtonText(), area, juce::Justification::centredLeft, true);
            return;
        }
        auto colour = b.findColour (b.getToggleState() ? juce::TextButton::textColourOnId : juce::TextButton::textColourOffId)
                          .withMultipliedAlpha (b.isEnabled() ? 1.0f : 0.5f);
        if (Ui::styleOf (b) == "ghost" && ! b.getToggleState() && ! highlighted && ! down)
            colour = colour.withMultipliedAlpha (0.92f);
        if ((highlighted || down) && b.getProperties().contains ("bq.hover"))   // colore al passaggio del mouse
            colour = juce::Colour ((juce::uint32) (juce::int64) b.getProperties()["bq.hover"]);
        if (iconName.isEmpty())
        {
            LookAndFeel_V4::drawButtonText (g, b, highlighted, down);
            return;
        }
        const auto font = getTextButtonFont (b, b.getHeight());
        const auto text = b.getButtonText();
        const float h = (float) b.getHeight();
        const float is = juce::jmin (18.0f, h * 0.52f);
        auto area = b.getLocalBounds().toFloat().reduced (8.0f, 0.0f);
        if (text.isEmpty())
        {
            Ui::drawIcon (g, iconName, area.withSizeKeepingCentre (is, is), colour);
            return;
        }
        const float tw = juce::jmin (area.getWidth() - is - 6.0f, juce::GlyphArrangement::getStringWidth (font, text) + 2.0f);
        const float x = area.getCentreX() - (is + 6.0f + tw) * 0.5f;
        Ui::drawIcon (g, iconName, { x, (h - is) * 0.5f, is, is }, colour);
        g.setFont (font);
        g.setColour (colour);
        g.drawText (text, juce::Rectangle<float> (x + is + 6.0f, 0.0f, tw, h), juce::Justification::centredLeft, true);
    }

    void drawLinearSlider (juce::Graphics& g, int x, int y, int width, int height,
                           float sliderPos, float, float, const juce::Slider::SliderStyle style, juce::Slider& s) override
    {
        if (style == juce::Slider::LinearVertical)
        {
            // fader verticale: stessa grafica di quello orizzontale, ruotata
            auto bounds = juce::Rectangle<float> ((float) x, (float) y, (float) width, (float) height);
            auto track = bounds.withSizeKeepingCentre (4.0f, bounds.getHeight());
            g.setColour (Palette::panelLight);
            g.fillRect (track);
            g.setColour (Palette::outline);
            g.drawRect (track, 1.0f);
            g.setColour (Palette::textDim);
            g.fillRect (track.withTop (sliderPos));
            if (s.getMinimum() < 0.0 && s.getMaximum() > 0.0)   // marker 0 dB solo se lo 0 e' nel range
            {
                const auto zeroY = (float) s.getPositionOfValue (0.0);
                g.setColour (Palette::textDim.withAlpha (0.6f));
                g.drawHorizontalLine ((int) zeroY, track.getX() - 6.0f, track.getRight() + 6.0f);
            }
            auto thumb = juce::Rectangle<float> (22.0f, 8.0f).withCentre ({ track.getCentreX(), sliderPos });
            g.setColour (Palette::text);
            g.fillRect (thumb);
            if (s.hasKeyboardFocus (false))
            {
                g.setColour (Palette::focus);
                g.drawRect (thumb.expanded (3.0f), 2.0f);
            }
            return;
        }
        if (style != juce::Slider::LinearHorizontal)
        {
            LookAndFeel_V4::drawLinearSlider (g, x, y, width, height, sliderPos, 0, 0, style, s);
            return;
        }

        auto bounds = juce::Rectangle<float> ((float) x, (float) y, (float) width, (float) height);
        auto track = bounds.withSizeKeepingCentre (bounds.getWidth(), 4.0f);
        g.setColour (Palette::panelLight);
        g.fillRect (track);
        g.setColour (Palette::outline);
        g.drawRect (track, 1.0f);

        auto filled = track.withRight (sliderPos);
        g.setColour (Palette::textDim);
        g.fillRect (filled);

        // marker 0 dB, solo se lo 0 e' dentro il range
        if (s.getMinimum() < 0.0 && s.getMaximum() > 0.0)
        {
            auto zeroX = (float) s.getPositionOfValue (0.0);
            g.setColour (Palette::textDim.withAlpha (0.6f));
            g.drawVerticalLine ((int) zeroX, track.getY() - 4.0f, track.getBottom() + 4.0f);
        }

        auto thumb = juce::Rectangle<float> (8.0f, 16.0f).withCentre ({ sliderPos, track.getCentreY() });
        g.setColour (Palette::text);
        g.fillRect (thumb);
        if (s.hasKeyboardFocus (false))
        {
            g.setColour (Palette::focus);
            g.drawRect (thumb.expanded (3.0f), 2.0f);
        }
    }

    void drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height, float pos,
                           float startAngle, float endAngle, juce::Slider& slider) override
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
        g.setColour (Palette::panelLight.brighter (0.15f));
        g.strokePath (bg, juce::PathStrokeType (lw, juce::PathStrokeType::curved, juce::PathStrokeType::butt));

        juce::Path val;
        val.addCentredArc (centre.x, centre.y, arcR, arcR, 0.0f, juce::jmin (midAngle, angle), juce::jmax (midAngle, angle), true);
        g.setColour (Palette::text);
        g.strokePath (val, juce::PathStrokeType (lw, juce::PathStrokeType::curved, juce::PathStrokeType::butt));

        auto knobR = radius - lw - 3.0f;
        g.setColour (Palette::panelLight);
        g.fillEllipse (juce::Rectangle<float> (knobR * 2.0f, knobR * 2.0f).withCentre (centre));

        juce::Point<float> tip (centre.x + knobR * 0.85f * std::sin (angle), centre.y - knobR * 0.85f * std::cos (angle));
        g.setColour (Palette::text);
        g.drawLine ({ centre, tip }, 2.0f);
        if (slider.hasKeyboardFocus (false))
        {
            g.setColour (Palette::focus);
            g.drawEllipse (juce::Rectangle<float> (radius * 2.0f + 4.0f, radius * 2.0f + 4.0f).withCentre (centre), 2.0f);
        }
    }

    // testo dei menu a tendina: se non ci sta finisce con "..." invece di venire schiacciato
    void positionComboBoxText (juce::ComboBox& box, juce::Label& label) override
    {
        LookAndFeel_V4::positionComboBoxText (box, label);
        label.setMinimumHorizontalScale (1.0f);
    }

    void drawComboBox (juce::Graphics& g, int width, int height, bool, int, int, int, int, juce::ComboBox& box) override
    {
        auto r = juce::Rectangle<int> (0, 0, width, height).toFloat().reduced (0.5f);
        g.setColour (box.findColour (juce::ComboBox::backgroundColourId));
        g.fillRect (r);
        g.setColour (box.isMouseOver (true) ? Palette::text : Palette::outline.brighter (0.35f));
        g.drawRect (r, 1.0f);
        if (box.hasKeyboardFocus (true))
            drawFocusRing (g, r, 6.0f);

        juce::Path arrow;
        auto ax = (float) width - 14.0f, ay = (float) height * 0.5f;
        arrow.addTriangle (ax - 4.0f, ay - 2.0f, ax + 4.0f, ay - 2.0f, ax, ay + 3.0f);
        g.setColour (box.findColour (juce::ComboBox::arrowColourId));
        g.fillPath (arrow);
    }

    void drawProgressBar (juce::Graphics& g, juce::ProgressBar&, int width, int height, double progress, const juce::String& text) override
    {
        auto r = juce::Rectangle<float> (0, 0, (float) width, (float) height);
        g.setColour (juce::Colour (0xff050304));
        g.fillRect (r);
        if (progress >= 0.0 && progress <= 1.0)
        {
            g.setGradientFill (Palette::fireGradient (r, false));
            g.fillRect (r.withWidth (r.getWidth() * (float) progress));
        }
        g.setColour (Palette::text);
        g.drawText (text, r, juce::Justification::centred);
    }
};
