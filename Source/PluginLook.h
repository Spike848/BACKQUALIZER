#pragma once
#include "NumberFont.h"
// Stile delle finestre degli effetti integrati, ispirato ai plugin "dopaminici" (metaTune di Slate Digital):
// notte viola con scie arancio e viola come la finestra principale, lastre di vetro scuro, manopole con anello luminoso continuo,
// pulsanti a pillola che si accendono e lampeggiano quando vengono premuti, tutto che si illumina con l'audio
// che passa nell'effetto (intensita' letta dalla proprieta' "bq.glow" della finestra dell'effetto).
// (incluso da AuditionEffects.h prima delle interfacce degli effetti)

/** Vero se in Windows gli effetti di animazione sono spenti (WinUtil.cpp). */
bool bqReduceMotion();

namespace AuditionFx
{
    /** Colori delle finestre degli effetti (nascondono quelli globali dentro AuditionFx). */
    namespace Palette
    {
        const Colour background   { 0xff0d0b12 };   // notte viola, come la finestra principale
        const Colour panel        { 0xff15121d };
        const Colour panelLight   { 0xff272233 };   // LED e binari spenti
        const Colour outline      { 0xff352e47 };   // bordi dei pannelli
        const Colour grid         { 0xff211d2c };
        const Colour text         { 0xffffffff };
        const Colour textDim      { 0xffaaa3b8 };
        const Colour focus        { 0xffffd34d };
        const Colour violet       { 0xff9a5cff };   // seconda tinta, quella del master
        // due colori, due compiti: arancio = quello che si regola, viola = quello che il programma misura
        const Colour measureDeep  { 0xff5a35b0 };
        const Colour measure      { 0xffa46cff };
        const Colour measureLight { 0xffd9c6ff };
        const Colour accent       { 0xffff7a1a };   // arancio fuoco
        const Colour accentLight  { 0xffffb357 };
        const Colour accentDeep   { 0xffe05a14 };   // inizio dell'anello (brace)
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
            setColour (ResizableWindow::backgroundColourId, background);
            setColour (Label::textColourId, text);
            setColour (Slider::textBoxTextColourId, text);
            setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
            setColour (Slider::textBoxBackgroundColourId, Colours::transparentBlack);
            setColour (Slider::textBoxHighlightColourId, accent.withAlpha (0.5f));
            setColour (TextEditor::backgroundColourId, Colour (0xff0b0a0f));
            setColour (TextEditor::textColourId, text);
            setColour (TextEditor::outlineColourId, outline);
            setColour (TextEditor::focusedOutlineColourId, accent);
            setColour (TextEditor::highlightColourId, accent.withAlpha (0.45f));
            setColour (CaretComponent::caretColourId, accent);
            setColour (ComboBox::backgroundColourId, Colour (0xff1d1a28));
            setColour (ComboBox::textColourId, accentLight);
            setColour (ComboBox::outlineColourId, outline);
            setColour (ComboBox::arrowColourId, accent);
            setColour (PopupMenu::backgroundColourId, Colour (0xff1a1724));
            setColour (PopupMenu::textColourId, text);
            setColour (PopupMenu::highlightedBackgroundColourId, accent.withAlpha (0.3f));
            setColour (PopupMenu::highlightedTextColourId, accentLight);
            setColour (ToggleButton::textColourId, text);
            setColour (ToggleButton::tickColourId, accent);
            setColour (TooltipWindow::backgroundColourId, Colour (0xff1d1a28));
            setColour (TooltipWindow::textColourId, text);
            setColour (TooltipWindow::outlineColourId, outline);
            setColour (TextButton::buttonColourId, Colour (0xff231f30));
            setColour (TextButton::textColourOffId, text);
            setColour (TextButton::buttonOnColourId, accent);
            setColour (TextButton::textColourOnId, Colours::white);
        }

        Font getLabelFont (Label& l) override
        {
            const auto f = l.getFont();
            return f.getTypefaceName() == Font::getDefaultSansSerifFontName() ? Font (uiFont (f.getHeight() * 0.95f, f.getStyleFlags())) : f;
        }
        Font getComboBoxFont (ComboBox& b) override { return Font (uiFont (jmin (14.0f, (float) b.getHeight() * 0.56f))); }
        Font getPopupMenuFont() override { return Font (uiFont (14.0f)); }
        Font getTextButtonFont (TextButton&, int h) override { return Font (uiFont (jmin (14.0f, (float) h * 0.56f))); }
        Label* createSliderTextBox (Slider& s) override
        {
            auto* l = LookAndFeel_V4::createSliderTextBox (s);
            l->setFont (numberFont (14.0f));
            return l;
        }

        // ---------------------------------------------------------------- audio e animazioni
        /** Quanto audio passa nell'effetto (0..1), messo dalla finestra dell'effetto nella proprieta' "bq.glow". */
        static float editorProp (const Component& c, const Identifier& key)
        {
            for (auto* p = &c; p != nullptr; p = p->getParentComponent())
                if (auto* v = p->getProperties().getVarPointer (key))
                    return (float) (double) *v;
            return 0.0f;
        }
        static float glowOf (const Component& c)  { static const Identifier k ("bq.glow");  return editorProp (c, k); }
        static float phaseOf (const Component& c) { static const Identifier k ("bq.phase"); return editorProp (c, k); }
        /** Lampo quando un pulsante cambia stato (1 appena premuto, 0 dopo mezzo secondo). */
        static float flashOf (Button& b)
        {
            auto& pr = b.getProperties();
            const bool st = b.getToggleState() || b.isDown();
            const double now = Time::getMillisecondCounterHiRes();
            if (! pr.contains ("bq.last")) pr.set ("bq.last", st);
            else if ((bool) pr["bq.last"] != st) { pr.set ("bq.last", st); if (st) pr.set ("bq.flashT", now); }
            if (! pr.contains ("bq.flashT")) return 0.0f;
            return jlimit (0.0f, 1.0f, 1.0f - (float) ((now - (double) pr["bq.flashT"]) / 450.0));
        }
        static bool isFlashing (Button& b)
        {
            auto& pr = b.getProperties();
            return pr.contains ("bq.flashT") && Time::getMillisecondCounterHiRes() - (double) pr["bq.flashT"] < 500.0;
        }

        /** Colore dei LED lungo l'anello: rosso brace -> arancio -> giallo chiaro. */
        static Colour ledColour (float t, float glow)
        {
            using namespace Palette;
            const auto c = t < 0.5f ? accentDeep.interpolatedWith (accent, t * 2.0f) : accent.interpolatedWith (Colour (0xffffd9a0), (t - 0.5f) * 2.0f);
            return c.interpolatedWith (accentLight, 0.35f * glow);
        }
        /** Come ledColour, per le misure. */
        static Colour measureColour (float t, float glow)
        {
            using namespace Palette;
            const auto c = t < 0.5f ? measureDeep.interpolatedWith (measure, t * 2.0f) : measure.interpolatedWith (measureLight, (t - 0.5f) * 2.0f);
            return c.interpolatedWith (measureLight, 0.35f * glow);
        }

        // ---------------------------------------------------------------- valori
        /** Testo di un valore ("-24.0 dB"): numero grande e nitido, unita' piccola accanto, centrato in r. h = altezza delle cifre. */
        static void drawValue (Graphics& g, const String& txt, Rectangle<float> r, float h, Colour c, float)
        {
            int n = 0;
            while (n < txt.length() && String ("0123456789.-+:/").containsChar (txt[n])) ++n;
            auto num = txt.substring (0, n).trimEnd();
            const auto unit = txt.substring (n).trim();
            if (num.startsWithChar ('-') && num.length() > 1 && ! num.containsAnyOf ("123456789")) num = num.substring (1);   // "-0.0" si legge 0.0
            auto numFont  = [] (float hh) { return numberFont (hh * 1.42f, true); };
            auto unitFont = [] (float hh) { return numberFont (jmax (11.0f, hh * 0.80f)); };
            if (num.isEmpty() || num == "-")
            {
                g.setColour (c); g.setFont (numFont (h * 0.8f));
                g.drawFittedText (txt, r.toNearestInt(), Justification::centred, 1, 0.7f);
                return;
            }
            float nw = 0.0f, uw = 0.0f;
            auto measure = [&] (float hh)
            {
                nw = GlyphArrangement::getStringWidth (numFont (hh), num);
                uw = unit.isEmpty() ? 0.0f : GlyphArrangement::getStringWidth (unitFont (hh), unit) + 2.0f;
                return nw + uw;
            };
            while (h > 6.5f && measure (h) > r.getWidth()) h *= 0.94f;
            const float w = measure (h), x0 = r.getCentreX() - w * 0.5f, base = r.getCentreY() + h * 0.5f;
            g.setColour (c);
            g.setFont (numFont (h));
            g.drawSingleLineText (num, roundToInt (x0), roundToInt (base));
            if (unit.isNotEmpty())
            {
                g.setColour (c.withMultipliedAlpha (0.62f));
                g.setFont (unitFont (h));
                g.drawSingleLineText (unit, roundToInt (x0 + nw + 2.0f), roundToInt (base));
            }
        }

        // ---------------------------------------------------------------- manopola fisica con anello di LED
        static constexpr int captionH = 18;   // riga del nome sotto la manopola, uguale per tutte le misure
        static Font captionFont (bool big) { return Font (big ? FontOptions ("Segoe UI Semibold", 14.0f, Font::plain) : uiFont (12.5f)); }
        /** Cerchio della manopola dentro la sua cella: il nome sta sotto, leggibile (dentro al tappo era di 8 punti). */
        static Rectangle<float> knobCircle (Rectangle<float> b, const Slider& s)
        {
            const bool big = s.getProperties().contains ("bq.big");
            const float label = s.getProperties().contains ("bq.name") ? (float) captionH : 0.0f;
            const float d = jmax (20.0f, jmin (b.getWidth() * 0.92f, b.getHeight() * 0.98f - label, big ? 156.0f : 104.0f));
            // la base del cerchio cade su un pixel intero: i nomi di manopole vicine stanno sulla stessa riga
            const float base = std::round (b.getCentreY() - label * 0.5f + d * 0.5f);
            return { b.getCentreX() - d * 0.5f, base - d, d, d };
        }

        /** Raggio dell'anello luminoso (anche per le scintille). R = meta' del cerchio meno un pixel. */
        static float ringRadius (float R) { return R * 0.845f; }

        void drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, Slider& s) override
        {
            using namespace Palette;
            auto b = Rectangle<int> (x, y, w, h).toFloat();
            const auto circle = knobCircle (b, s);
            const float d = circle.getWidth(), R = d * 0.5f - 1.0f;
            const auto c = circle.getCentre();
            if (auto* ap = s.getProperties().getVarPointer ("bq.pos")) pos = (float) (double) *ap;   // posizione animata
            const float ang = a0 + pos * (a1 - a0);
            const bool on = s.isEnabled(), hot = s.isMouseOverOrDragging();
            const float glow = on ? glowOf (s) : 0.0f;
            auto pt = [&] (float rr, float a) { return Point<float> (c.x + rr * std::sin (a), c.y - rr * std::cos (a)); };

            // alone che pulsa con l'audio
            if (on && (glow > 0.02f || hot))
            {
                const float a = jmin (0.65f, 0.50f * glow + (hot ? 0.16f : 0.0f) + (s.isMouseButtonDown() ? 0.22f : 0.0f));
                ColourGradient halo (accent.withAlpha (a), c.x, c.y, accent.withAlpha (0.0f), c.x + R * 1.0f, c.y, true);
                halo.addColour (0.55, accent.withAlpha (a * 0.6f));
                g.setGradientFill (halo);
                g.fillEllipse (Rectangle<float> (R * 2.0f, R * 2.0f).withCentre (c));
            }
            // anello: canale scuro continuo e arco luminoso fino al valore (dallo zero, se il range lo comprende)
            const float rr = ringRadius (R), tw = jmax (3.0f, R * 0.105f);
            auto arc = [&] (float f, float t) { Path p; p.addCentredArc (c.x, c.y, rr, rr, 0.0f, f, t, true); return p; };
            auto pen = [] (float t) { return PathStrokeType (t, PathStrokeType::curved, PathStrokeType::rounded); };
            const auto full = arc (a0, a1);
            g.setColour (Colour (0xff060409)); g.strokePath (full, pen (tw + 2.4f));
            g.setColour (Colour (0xff272134)); g.strokePath (full, pen (tw));
            float from = a0;
            const bool bipolar = s.getMinimum() < 0.0 && s.getMaximum() > 0.0;
            if (bipolar) from = a0 + (float) s.valueToProportionOfLength (0.0) * (a1 - a0);
            const float lo = jmin (from, ang), hi = jmax (from, ang);
            if (hi - lo > 0.004f)
            {
                const auto lit = arc (lo, hi);
                if (on)
                {
                    if (const float a = 0.26f * glow + (hot ? 0.14f : 0.0f); a > 0.01f) { g.setColour (accent.withAlpha (a)); g.strokePath (lit, pen (tw * 2.5f)); }
                    ColourGradient grad (ledColour (0.0f, glow), c.x - rr, 0.0f, ledColour (1.0f, glow), c.x + rr, 0.0f, false);
                    grad.addColour (0.5, ledColour (0.5f, glow));
                    g.setGradientFill (grad);
                }
                else g.setColour (textDim.withAlpha (0.45f));
                g.strokePath (lit, pen (tw));
            }
            if (bipolar)
            {
                g.setColour (Colour (0x66ffffff));   // tacca dello zero
                g.drawLine ({ pt (rr - tw * 0.5f, from), pt (rr + tw * 0.5f, from) }, 1.2f);
            }
            if (on)
            {
                // punta dell'arco: un punto chiaro, che diventa luce solo con l'audio o sotto il mouse
                const auto tp = pt (rr, ang);
                const float shine = jmax (hot ? 0.75f : 0.0f, jmin (0.9f, glow * 1.6f));
                const float room = jmin (c.x - b.getX(), c.y - b.getY(), b.getRight() - c.x) - rr;
                const float bs = jmin (room, tw * (1.5f + 0.9f * glow + (hot ? 0.3f : 0.0f)));
                if (shine > 0.01f)
                {
                    g.setGradientFill (ColourGradient (Colour (0xffffe6c4).withAlpha (shine), tp.x, tp.y, accent.withAlpha (0.0f), tp.x + bs, tp.y, true));
                    g.fillEllipse (Rectangle<float> (bs * 2.0f, bs * 2.0f).withCentre (tp));
                }
                g.setColour (accentLight.interpolatedWith (Colour (0xfffff6ea), jmax (0.35f, shine))); g.fillEllipse (Rectangle<float> (tw * 0.62f, tw * 0.62f).withCentre (tp));
            }
            // tappo: disco scuro satinato con ombra, riflesso in alto e indice che gira
            const float rc = R * 0.68f;
            const auto cap = Rectangle<float> (rc * 2.0f, rc * 2.0f).withCentre (c), body = cap;
            for (int k = 3; k > 0; --k)
            {
                g.setColour (Colours::black.withAlpha (0.16f));
                g.fillEllipse (cap.expanded ((float) k * 1.2f).translated (0.0f, R * 0.03f * (float) k));
            }
            g.setGradientFill (ColourGradient (Colour (0xff463d58), c.x, cap.getY(), Colour (0xff120e1a), c.x, cap.getBottom(), false));
            g.fillEllipse (cap);
            g.setGradientFill (ColourGradient (Colour (0xff2c2639), c.x, cap.getY(), Colour (0xff15111e), c.x, cap.getBottom(), false));
            g.fillEllipse (cap.reduced (jmax (1.2f, R * 0.035f)));
            if (hot && on) { g.setColour (accent.withAlpha (0.5f)); g.drawEllipse (cap.reduced (0.6f), 1.2f); }
            {
                const Line<float> hand (pt (rc * 0.80f, ang), pt (rc * 0.93f, ang));
                g.setColour (on ? accentLight.brighter (0.3f * glow) : textDim.withAlpha (0.6f));
                Path hp; hp.startNewSubPath (hand.getStart()); hp.lineTo (hand.getEnd());
                g.strokePath (hp, pen (jmax (2.0f, R * 0.055f)));
            }

            // valore dentro al tappo, nome sotto la manopola
            const auto name = s.getProperties()["bq.name"].toString();
            const float vh = jlimit (8.0f, 30.0f, rc * 0.40f);
            auto vr = Rectangle<float> (rc * 1.52f, vh + 2.0f).withCentre (c);
            drawValue (g, s.getTextFromValue (s.getValue()), vr, vh, on ? Colour (0xfffff3e6) : textDim, glow);
            if (name.isNotEmpty())
            {
                g.setColour (on ? text.withAlpha (0.85f) : textDim);
                Font f (captionFont (s.getProperties().contains ("bq.big")));
                if (const float nw = GlyphArrangement::getStringWidth (f, name); nw > b.getWidth()) f.setHorizontalScale (jmax (0.7f, b.getWidth() / nw));
                g.setFont (f);
                g.drawSingleLineText (name, roundToInt (b.getCentreX()), roundToInt (circle.getBottom()) + 14, Justification::horizontallyCentred);
            }
            if (s.hasKeyboardFocus (false))
            {
                g.setColour (focus.withAlpha (0.8f));
                g.drawEllipse (body.expanded (2.0f), 1.2f);
            }
        }

        // ---------------------------------------------------------------- barre
        static void ledBar (Graphics& g, Rectangle<float> r, float lo, float hi, float glow, bool enabled = true)
        {
            solidBar (g, r, lo, hi, glow, enabled, false);
        }
        static void ledBarV (Graphics& g, Rectangle<float> r, float lo, float hi, float glow, bool enabled = true)
        {
            solidBar (g, r, lo, hi, glow, enabled, true);
        }
        /** Barra continua (niente quadratini): canale scuro, riempimento sfumato da lo a hi, alone con l'audio.
            Viola se misura qualcosa, arancio se e' un comando (control). */
        static void solidBar (Graphics& g, Rectangle<float> r, float lo, float hi, float glow, bool enabled, bool vertical, bool control = false)
        {
            using namespace Palette;
            const float rad = jmin (r.getWidth(), r.getHeight()) * 0.5f;
            g.setColour (Colour (0xff08070b)); g.fillRoundedRectangle (r.expanded (1.5f), rad + 1.5f);
            g.setGradientFill (vertical ? ColourGradient (Colour (0xff1b1825), r.getX(), 0, Colour (0xff2c273c), r.getRight(), 0, false)
                                        : ColourGradient (Colour (0xff1b1825), 0, r.getY(), Colour (0xff2c273c), 0, r.getBottom(), false));
            g.fillRoundedRectangle (r, rad);
            lo = jlimit (0.0f, 1.0f, lo); hi = jlimit (0.0f, 1.0f, hi);
            const float len = vertical ? r.getHeight() : r.getWidth();
            if ((hi - lo) * len < 0.4f) return;
            const auto fill = vertical ? r.withTop (r.getBottom() - hi * len).withBottom (r.getBottom() - lo * len)
                                       : r.withLeft (r.getX() + lo * len).withRight (r.getX() + hi * len);
            Graphics::ScopedSaveState save (g);
            auto colour = [control, glow] (float t) { return control ? ledColour (t, glow) : measureColour (t, glow); };
            if (enabled && glow > 0.03f)
            {
                g.setColour ((control ? accent : measure).withAlpha (0.26f * glow));
                g.fillRoundedRectangle (fill.expanded (2.5f), rad + 2.5f);
            }
            Path clip; clip.addRoundedRectangle (r, rad);
            g.reduceClipRegion (clip);   // gli estremi restano tondi come il canale
            if (! enabled) { g.setColour (textDim.darker (0.4f)); g.fillRect (fill); return; }
            ColourGradient grad (colour (0.0f), r.getX(), vertical ? r.getBottom() : 0.0f, colour (1.0f), vertical ? r.getX() : r.getRight(), vertical ? r.getY() : 0.0f, false);
            grad.addColour (0.5, colour (0.5f));
            g.setGradientFill (grad);
            g.fillRect (fill);
            // riflesso
            g.setColour (Colours::white.withAlpha (0.16f));
            g.fillRect (vertical ? fill.withWidth (fill.getWidth() * 0.4f) : fill.withHeight (fill.getHeight() * 0.4f));
        }

        void drawLinearSlider (Graphics& g, int x, int y, int w, int h, float sp, float, float, const Slider::SliderStyle st, Slider& s) override
        {
            using namespace Palette;
            auto b = Rectangle<int> (x, y, w, h).toFloat();
            const bool on = s.isEnabled();
            const float glow = glowOf (s);
            float z = 0.0f;   // proporzione dello zero (barre bipolari)
            if (s.getMinimum() < 0.0 && s.getMaximum() > 0.0) z = (float) s.valueToProportionOfLength (0.0);
            if (st == Slider::LinearVertical)
            {
                auto tr = b.withSizeKeepingCentre (8.0f, b.getHeight() - 4.0f);
                const float p = jlimit (0.0f, 1.0f, (tr.getBottom() - sp) / tr.getHeight());
                solidBar (g, tr, jmin (z, p), jmax (z, p), glow, on, true, true);
                auto th = Rectangle<float> (22.0f, 10.0f).withCentre ({ tr.getCentreX(), sp });
                g.setColour (Colours::black.withAlpha (0.5f)); g.fillRoundedRectangle (th.translated (0, 1.5f), 4.0f);
                g.setGradientFill (ColourGradient (Colour (0xff494164), 0, th.getY(), Colour (0xff1c1926), 0, th.getBottom(), false));
                g.fillRoundedRectangle (th, 4.0f);
                g.setColour (edgeColour (on)); g.drawRoundedRectangle (th.reduced (0.5f), 3.5f, 1.0f);
                g.setColour (on ? accent : textDim); g.fillRect (th.withSizeKeepingCentre (14.0f, 1.6f));
                if (s.hasKeyboardFocus (false) || s.isMouseOverOrDragging()) { g.setColour (focus.withAlpha (0.7f)); g.drawRoundedRectangle (th.expanded (1.5f), 5.0f, 1.0f); }
                return;
            }
            if (st == Slider::LinearBar)
            {
                auto r = b.reduced (1.0f, 2.0f);
                g.setGradientFill (ColourGradient (Colour (0xff0b0a0f), 0, r.getY(), Colour (0xff16141f), 0, r.getBottom(), false));
                g.fillRoundedRectangle (r, 4.0f);
                // riempimento sottile in basso: sopra restano leggibili i numeri
                auto low = r.reduced (3.0f, 0.0f).removeFromBottom (3.0f).withTrimmedBottom (1.0f);
                const float zx = r.getX() + z * r.getWidth();
                auto fill = Rectangle<float>::leftTopRightBottom (jmin (zx, sp), low.getY(), jmax (zx, sp), low.getBottom()).getIntersection (low);
                if (on && fill.getWidth() > 0.5f)
                {
                    g.setGradientFill (ColourGradient (accentDeep.withAlpha (0.75f), r.getX(), 0, accent.withAlpha (0.85f + 0.15f * glow), r.getRight(), 0, false));
                    g.fillRoundedRectangle (fill, 1.5f);
                    g.setColour (accentLight.withAlpha (0.7f + 0.3f * glow));
                    g.fillEllipse (Rectangle<float> (4.0f, 4.0f).withCentre ({ jlimit (low.getX(), low.getRight(), sp), low.getCentreY() }));
                }
                g.setColour (s.isMouseOverOrDragging() && on ? accent.withAlpha (0.85f) : edgeColour (on).withMultipliedAlpha (0.75f));
                g.drawRoundedRectangle (r, 4.0f, 1.0f);
                return;
            }
            if (st != Slider::LinearHorizontal) { LookAndFeel_V4::drawLinearSlider (g, x, y, w, h, sp, 0, 0, st, s); return; }
            auto tr = b.withSizeKeepingCentre (b.getWidth() - 4.0f, jmin (12.0f, b.getHeight() - 6.0f));
            const float p = jlimit (0.0f, 1.0f, (sp - tr.getX()) / tr.getWidth());
            solidBar (g, tr, jmin (z, p), jmax (z, p), glow, on, false, true);
            // cursore sempre visibile, anche quando il riempimento e' vuoto (valore a zero)
            auto th = Rectangle<float> (10.0f, tr.getHeight() + 8.0f).withCentre ({ jlimit (tr.getX() + 5.0f, tr.getRight() - 5.0f, sp), tr.getCentreY() });
            g.setColour (Colours::black.withAlpha (0.5f)); g.fillRoundedRectangle (th.translated (0, 1.5f), 4.0f);
            g.setGradientFill (ColourGradient (Colour (0xff494164), 0, th.getY(), Colour (0xff1c1926), 0, th.getBottom(), false));
            g.fillRoundedRectangle (th, 4.0f);
            g.setColour (edgeColour (on)); g.drawRoundedRectangle (th.reduced (0.5f), 3.5f, 1.0f);
            g.setColour (on ? accent : textDim); g.fillRect (th.withSizeKeepingCentre (1.6f, th.getHeight() - 6.0f));
            if (s.hasKeyboardFocus (false) || s.isMouseOverOrDragging()) { g.setColour (accent.withAlpha (0.5f)); g.drawRoundedRectangle (tr.expanded (3.0f), 4.0f, 1.0f); }
        }

        // ---------------------------------------------------------------- campo del valore dentro la manopola
        void fillTextEditorBackground (Graphics& g, int w, int h, TextEditor& t) override
        {
            if (! t.getProperties().contains ("bq.value")) { LookAndFeel_V4::fillTextEditorBackground (g, w, h, t); return; }
            g.setColour (Colour (0xff0b0911)); g.fillRoundedRectangle (0.5f, 0.5f, (float) w - 1.0f, (float) h - 1.0f, 7.0f);
        }
        void drawTextEditorOutline (Graphics& g, int w, int h, TextEditor& t) override
        {
            if (! t.getProperties().contains ("bq.value")) { LookAndFeel_V4::drawTextEditorOutline (g, w, h, t); return; }
            g.setColour (Palette::accent); g.drawRoundedRectangle (0.75f, 0.75f, (float) w - 1.5f, (float) h - 1.5f, 6.5f, 1.5f);
        }

        // ---------------------------------------------------------------- pillole (menu, pulsanti, interruttori)
        static constexpr uint32 inkOnLit = 0xff1a0b02;   // testo scuro sopra l'arancio: leggibile (contrasto 7:1)
        static Colour edgeColour (bool enabled) { return Colour (enabled ? 0xff766c98 : 0xff3c3552); }
        static void focusRing (Graphics& g, Rectangle<float> r, float rad) { g.setColour (Palette::focus); g.drawRoundedRectangle (r, rad, 1.6f); }

        static void pill (Graphics& g, Rectangle<float> r, bool lit, bool hot, bool down, float flash, float glow, bool enabled)
        {
            using namespace Palette;
            const float rad = r.getHeight() * 0.5f;
            if (down) r = r.reduced (1.0f);
            g.setColour (Colours::black.withAlpha (0.5f));
            g.fillRoundedRectangle (r.translated (0.0f, 1.5f), rad);
            if (lit && enabled)
            {
                const float a = jmin (0.8f, 0.45f * glow + 0.60f * flash + (hot ? 0.20f : 0.0f));
                if (a > 0.02f) for (float e : { 2.0f, 1.35f, 0.7f }) { g.setColour (accent.withAlpha (a * 0.45f)); g.fillRoundedRectangle (r.expanded (e), rad + e); }
                g.setGradientFill (ColourGradient (accentLight.brighter (0.25f * flash), r.getX(), r.getY(), accent.darker (down ? 0.5f : 0.25f), r.getX(), r.getBottom(), false));
                g.fillRoundedRectangle (r, rad);
                g.setColour (Colour (0x55ffffff)); g.drawRoundedRectangle (r.reduced (0.5f), rad, 1.0f);
            }
            else
            {
                g.setGradientFill (ColourGradient (Colour (down ? 0xff14121b : (hot ? 0xff342e47 : 0xff2a2539)), r.getX(), r.getY(),
                                                   Colour (down ? 0xff1d1a28 : 0xff181621), r.getX(), r.getBottom(), false));
                g.fillRoundedRectangle (r, rad);
                g.setColour (hot && enabled ? accent.withAlpha (0.85f) : edgeColour (enabled));
                g.drawRoundedRectangle (r.reduced (0.5f), rad, 1.0f);
            }
        }

        void drawComboBox (Graphics& g, int w, int h, bool down, int, int, int, int, ComboBox& box) override
        {
            using namespace Palette;
            auto r = Rectangle<float> (0, 0, (float) w, (float) h).reduced (1.0f, 2.0f);
            pill (g, r, false, box.isMouseOver (true) || box.hasKeyboardFocus (true), down, 0.0f, 0.0f, box.isEnabled());
            if (box.hasKeyboardFocus (true)) focusRing (g, r.reduced (0.8f), r.getHeight() * 0.5f);
            Path chev;
            const float ax = (float) w - 16.0f, ay = (float) h * 0.5f;
            chev.startNewSubPath (ax - 4.5f, ay - 2.0f); chev.lineTo (ax, ay + 2.5f); chev.lineTo (ax + 4.5f, ay - 2.0f);
            g.setColour (box.isEnabled() ? accent : textDim);
            g.strokePath (chev, PathStrokeType (1.8f, PathStrokeType::curved, PathStrokeType::rounded));
        }
        void positionComboBoxText (ComboBox& box, Label& l) override
        {
            l.setBounds (10, 1, box.getWidth() - 34, box.getHeight() - 2);
            l.setFont (getComboBoxFont (box));
            l.setJustificationType (Justification::centredLeft);
        }

        void drawButtonBackground (Graphics& g, Button& b, const Colour&, bool hot, bool down) override
        {
            const float f = flashOf (b);
            pill (g, b.getLocalBounds().toFloat().reduced (2.0f, 3.0f), b.getToggleState() || down || f > 0.0f, hot, down, f, glowOf (b), b.isEnabled());
            if (b.hasKeyboardFocus (false)) focusRing (g, b.getLocalBounds().toFloat().reduced (1.2f, 2.2f), (float) b.getHeight() * 0.5f);
        }
        void drawButtonText (Graphics& g, TextButton& b, bool, bool down) override
        {
            const bool lit = b.getToggleState() || down || flashOf (b) > 0.0f;
            g.setColour (! b.isEnabled() ? Palette::textDim : lit ? Colour (inkOnLit) : Palette::text);
            g.setFont (getTextButtonFont (b, b.getHeight()));
            g.drawFittedText (b.getButtonText(), b.getLocalBounds().reduced (8, 2), Justification::centred, 1);
        }

        /** Interruttore: pillola con LED, accesa in arancio quando attiva, con un lampo al cambio. */
        void drawToggleButton (Graphics& g, ToggleButton& b, bool hot, bool down) override
        {
            using namespace Palette;
            const bool st = b.getToggleState();
            const float f = flashOf (b);
            const Font font (uiFont (13.5f));
            const auto txt = b.getButtonText();
            const float tw = GlyphArrangement::getStringWidth (font, txt);
            auto bounds = b.getLocalBounds().toFloat().reduced (3.0f, 3.0f);
            const float ph = jmin (26.0f, bounds.getHeight());
            const float pw = jmin (bounds.getWidth(), tw + 42.0f);
            const bool left = b.getProperties().contains ("bq.left");
            auto r = Rectangle<float> (left ? bounds.getX() : bounds.getCentreX() - pw * 0.5f, bounds.getCentreY() - ph * 0.5f, pw, ph);
            pill (g, r, st, hot, down, f, glowOf (b), b.isEnabled());
            // LED
            const auto led = Rectangle<float> (7.0f, 7.0f).withCentre ({ r.getX() + 14.0f, r.getCentreY() });
            if (st && b.isEnabled())
            {
                if (const float a = jmin (0.5f, 0.6f * glowOf (b) + 0.5f * f); a > 0.02f) { g.setColour (Colours::white.withAlpha (a)); g.fillEllipse (led.expanded (2.5f)); }
                g.setColour (Colours::white); g.fillEllipse (led);
            }
            else if (st) { g.setColour (textDim); g.fillEllipse (led); }
            else { g.setColour (Colour (0xff0d0b14)); g.fillEllipse (led); g.setColour (edgeColour (b.isEnabled())); g.drawEllipse (led, 1.0f); }
            g.setColour (! b.isEnabled() ? textDim.withAlpha (0.65f) : st ? Colour (inkOnLit) : hot ? text : textDim);
            g.setFont (font);
            g.drawFittedText (txt, r.withTrimmedLeft (24.0f).withTrimmedRight (10.0f).toNearestInt(), Justification::centred, 1, 0.8f);
            if (b.hasKeyboardFocus (false)) { g.setColour (focus.withAlpha (0.7f)); g.drawRoundedRectangle (r.expanded (2.0f), ph * 0.5f + 2.0f, 1.0f); }
        }

        void drawPopupMenuBackground (Graphics& g, int w, int h) override
        {
            g.fillAll (findColour (PopupMenu::backgroundColourId));
            g.setColour (Palette::accent.withAlpha (0.4f));
            g.drawRect (0, 0, w, h);
        }

        void drawTooltip (Graphics& g, const String& t, int w, int h) override
        {
            g.fillAll (findColour (TooltipWindow::backgroundColourId));
            g.setColour (Palette::accent.withAlpha (0.5f));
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
        /** Display nero incassato (grafici, misure). */
        static void panelBox (Graphics& g, Rectangle<float> r)
        {
            g.setGradientFill (ColourGradient (Colour (0xff08060d), 0, r.getY(), Colour (0xff0f0c17), 0, r.getBottom(), false));
            g.fillRoundedRectangle (r, 10.0f);
            edge (g, r, 10.0f, 0.6f);
        }
        /** Curva con un bagliore che segue l'audio: in silenzio e' una linea netta. */
        static void glowCurve (Graphics& g, const Path& p, float thick = 2.5f, Colour c = Palette::accent, float glow = 0.0f)
        {
            if (glow > 0.02f) { g.setColour (c.withAlpha (0.28f * glow)); g.strokePath (p, PathStrokeType (thick * (4.0f + 2.0f * glow), PathStrokeType::curved, PathStrokeType::rounded));
            g.setColour (c.withAlpha (0.45f * glow)); g.strokePath (p, PathStrokeType (thick * 2.2f, PathStrokeType::curved, PathStrokeType::rounded)); }
            g.setColour (c.brighter (0.15f + 0.4f * glow));  g.strokePath (p, PathStrokeType (thick, PathStrokeType::curved, PathStrokeType::rounded));
        }

        // ---------------------------------------------------------------- lastra metallica e sfera
        static const Image& noiseTexture()
        {
            static const Image img = []
            {
                Image im (Image::ARGB, 160, 160, true);
                Random rnd (77);
                for (int y = 0; y < 160; ++y)
                    for (int x = 0; x < 160; ++x)
                    {
                        const auto v = (uint8) rnd.nextInt (256);
                        im.setPixelAt (x, y, Colour (v, v, v, (uint8) 16));
                    }
                return im;
            }();
            return img;
        }
        /** Lastra di vetro scuro dove stanno le manopole: angoli tondi, luce in alto, bordo dall'arancio al viola. */
        static void drawSlab (Graphics& g, Rectangle<float> r, float rad = 16.0f)
        {
            Path p; p.addRoundedRectangle (r, rad);
            DropShadow (Colours::black.withAlpha (0.55f), 18, { 0, 4 }).drawForPath (g, p);
            g.setGradientFill (ColourGradient (Colour (0xff272136), r.getX(), r.getY(), Colour (0xff14111d), r.getX() + r.getWidth() * 0.25f, r.getBottom(), false));
            g.fillPath (p);
            g.setGradientFill (ColourGradient (Palette::accent.withAlpha (0.07f), r.getX(), r.getY(), Palette::accent.withAlpha (0.0f), r.getX() + r.getHeight() * 0.9f, r.getY() + r.getHeight() * 0.5f, true));
            g.fillPath (p);
            g.setGradientFill (ColourGradient (Palette::violet.withAlpha (0.10f), r.getRight(), r.getBottom(), Palette::violet.withAlpha (0.0f), r.getRight() - r.getHeight(), r.getBottom() - r.getHeight() * 0.5f, true));
            g.fillPath (p);
            g.setTiledImageFill (noiseTexture(), 0, 0, 0.35f);
            g.fillPath (p);
            primaryEdge (g, r, rad, 0.75f);
        }
        /** Bordo neutro e sottile dei pannelli secondari e dei grafici. */
        static void edge (Graphics& g, Rectangle<float> r, float rad, float alpha)
        {
            g.setColour (Palette::outline.withAlpha (jmin (1.0f, alpha * 1.2f)));
            g.drawRoundedRectangle (r.reduced (0.5f), rad, 1.0f);
        }
        /** Bordo colorato, arancio a sinistra e viola a destra: solo per il pannello principale della finestra. */
        static void primaryEdge (Graphics& g, Rectangle<float> r, float rad, float alpha)
        {
            ColourGradient e (Palette::accent.withAlpha (0.55f * alpha), r.getX(), r.getY(), Palette::violet.withAlpha (0.75f * alpha), r.getRight(), r.getBottom(), false);
            e.addColour (0.45, Palette::outline.withAlpha (alpha));
            g.setGradientFill (e);
            g.drawRoundedRectangle (r.reduced (0.5f), rad, 1.0f);
        }
        /** Fondo delle finestre: notte viola, ferma. La luce la portano i comandi e le misure quando passa l'audio. */
        static void drawBackdrop (Graphics& g, Rectangle<float> r)
        {
            using namespace Palette;
            g.setGradientFill (ColourGradient (Colour (0xff120e1b), r.getX(), r.getY(), Colour (0xff09070e), r.getX(), r.getBottom(), false));
            g.fillRect (r);
            g.setGradientFill (ColourGradient (accent.withAlpha (0.05f), r.getX(), r.getBottom(), accent.withAlpha (0.0f), r.getX() + r.getWidth() * 0.55f, r.getBottom() - r.getHeight() * 0.3f, true));
            g.fillRect (r);
            g.setGradientFill (ColourGradient (violet.withAlpha (0.13f), r.getRight(), r.getY(), violet.withAlpha (0.0f), r.getRight() - r.getWidth() * 0.6f, r.getY() + r.getHeight() * 0.4f, true));
            g.fillRect (r);
        }

        /** Sfera di particelle con anello e nucleo luminoso che respira con l'audio (il "cuore" della finestra). */
        static void drawOrb (Graphics& g, Rectangle<float> area, float phase, float lv, float lvIn)
        {
            const auto accent = Palette::measure, accentLight = Palette::measureLight;   // la sfera misura il suono: viola
            const auto c = area.getCentre();
            const float R = jmin (area.getWidth(), area.getHeight()) * 0.355f;
            auto at = [&c] (float rad, float a) { return Point<float> (c.x + rad * std::cos (a), c.y + rad * std::sin (a)); };
            // alone
            g.setGradientFill (ColourGradient (accent.withAlpha (0.28f * lv), c.x, c.y, accent.withAlpha (0.0f), c.x + R * 1.45f, c.y, true));
            g.fillEllipse (Rectangle<float> (R * 2.9f, R * 2.9f).withCentre (c));
            // guscio di fumo
            {
                ColourGradient sm (Colour (0x00ffffff), c.x, c.y, Colour (0x00ffffff), c.x + R * 1.1f, c.y, true);
                sm.addColour (0.62, Colour (0x08ffffff));
                sm.addColour (0.88, Colour (0x2effffff).interpolatedWith (accentLight.withAlpha (0.18f), lv * 0.6f));
                sm.addColour (0.96, Colour (0x12ffffff));
                g.setGradientFill (sm);
                g.fillEllipse (Rectangle<float> (R * 2.2f, R * 2.2f).withCentre (c));
            }
            // particelle su una sfera che ruota
            struct Pt { float x, y, z, r, s; };
            static const std::vector<Pt> pts = []
            {
                std::vector<Pt> v; Random rnd (4242);
                const int n = 1100;
                for (int i = 0; i < n; ++i)
                {
                    const float y = 1.0f - 2.0f * ((float) i + 0.5f) / (float) n, rad = std::sqrt (1.0f - y * y), th = 2.39996323f * (float) i;
                    v.push_back ({ std::cos (th) * rad, y, std::sin (th) * rad, 0.82f + 0.26f * std::pow (rnd.nextFloat(), 1.6f), rnd.nextFloat() });
                }
                return v;
            }();
            const float yaw = phase * 0.30f, pitch = 0.45f + 0.18f * std::sin (phase * 0.23f);
            const float cy = std::cos (yaw), sy = std::sin (yaw), cp = std::cos (pitch), sp = std::sin (pitch);
            const auto warm = Colour (0xfff3ece6);
            for (auto& p : pts)
            {
                const float x = p.x * cy + p.z * sy, z0 = -p.x * sy + p.z * cy;
                const float y = p.y * cp - z0 * sp, z = p.y * sp + z0 * cp;
                const float wob = 1.0f + lv * (0.07f + 0.08f * p.s) * std::sin (phase * 5.0f + p.s * 40.0f);
                const float rr = R * p.r * wob, depth = (z + 1.0f) * 0.5f;
                const float a = (0.08f + 0.6f * depth) * (0.5f + 0.5f * lv);
                const float sz = 0.8f + 1.4f * depth;
                g.setColour ((p.s > 0.72f ? warm.interpolatedWith (accentLight, 0.4f + 0.6f * lv) : warm).withAlpha (a));
                g.fillRect (c.x + x * rr - sz * 0.5f, c.y + y * rr - sz * 0.5f, sz, sz);
            }
            // due archi esterni continui: ingresso a sinistra, uscita a destra (dal basso verso l'alto)
            {
                const float rr = R * 1.24f, tw = jmax (3.0f, R * 0.045f), pi = MathConstants<float>::pi;
                auto pen = [] (float t) { return PathStrokeType (t, PathStrokeType::curved, PathStrokeType::rounded); };
                for (int side = 0; side < 2; ++side)
                {
                    const float v = jlimit (0.0f, 1.0f, side == 0 ? lvIn : lv), dir = side == 0 ? 1.0f : -1.0f;
                    const float start = pi + dir * 0.12f * pi, len = dir * 0.76f * pi;   // angoli dalla cima, in senso orario
                    Path track; track.addCentredArc (c.x, c.y, rr, rr, 0.0f, start, start + len, true);
                    g.setColour (Colour (0xff241f31)); g.strokePath (track, pen (tw));
                    if (v < 0.01f) continue;
                    Path lit; lit.addCentredArc (c.x, c.y, rr, rr, 0.0f, start, start + len * v, true);
                    g.setColour (accent.withAlpha (0.12f + 0.12f * lv)); g.strokePath (lit, pen (tw * 2.6f));
                    ColourGradient grad (measureColour (0.0f, lv), 0.0f, c.y + rr, measureColour (1.0f, lv), 0.0f, c.y - rr, false);
                    grad.addColour (0.5, measureColour (0.5f, lv));
                    g.setGradientFill (grad); g.strokePath (lit, pen (tw));
                }
            }
            // anello luminoso
            const float ring = R * (0.60f + 0.03f * lv);
            {
                Path p; p.addEllipse (Rectangle<float> (ring * 2.0f, ring * 2.0f).withCentre (c));
                glowCurve (g, p, 1.6f + 4.9f * lv, accent.withMultipliedAlpha (jmin (1.0f, 0.45f + 2.0f * lv)), lv);
            }
            // scintille in orbita sull'anello
            if (lv > 0.01f) for (int k = 0; k < 16; ++k)
            {
                const float sp2 = 0.5f + 0.9f * std::fmod ((float) k * 0.618f, 1.0f);
                const float a = phase * sp2 * (k % 2 == 0 ? 1.0f : -0.7f) + (float) k * 0.93f;
                const auto p = at (ring + (float) (k % 3 - 1) * R * 0.035f, a);
                const float s = 2.0f + 4.0f * lv * (0.5f + 0.5f * std::sin (phase * 3.0f + (float) k));
                g.setGradientFill (ColourGradient (Colours::white.withAlpha (jmin (0.95f, 1.3f * lv)), p.x, p.y, accent.withAlpha (0.0f), p.x + s * 2.0f, p.y, true));
                g.fillEllipse (Rectangle<float> (s * 4.0f, s * 4.0f).withCentre (p));
            }
            // nucleo che si deforma con l'audio
            const float rb = R * 0.42f;
            Path blob;
            for (int i = 0; i <= 96; ++i)
            {
                const float th = MathConstants<float>::twoPi * (float) i / 96.0f;
                const float rad = rb * (1.0f + 0.11f * lv * std::sin (3.0f * th + phase * 2.3f) + 0.07f * lv * std::sin (5.0f * th - phase * 3.4f)
                                        + 0.025f * std::sin (2.0f * th + phase * 0.9f));
                const auto p = at (rad, th);
                if (i == 0) blob.startNewSubPath (p); else blob.lineTo (p);
            }
            blob.closeSubPath();
            // sfera scura con riflessi interni
            g.setGradientFill (ColourGradient (Colour (0xff2a2040), c.x - rb * 0.3f, c.y - rb * 0.4f, Colour (0xff060409), c.x + rb * 0.9f, c.y + rb * 0.9f, true));
            g.fillPath (blob);
            {
                Graphics::ScopedSaveState s (g);
                g.reduceClipRegion (blob);
                // luce interna che gira lentamente
                for (int k = 0; k < 2; ++k)
                {
                    const float a = phase * (0.8f + 0.5f * (float) k) + (float) k * 2.5f;
                    const auto lp = at (rb * (0.38f + 0.1f * (float) k), a);
                    g.setGradientFill (ColourGradient (accentLight.withAlpha (0.12f + 0.38f * lv), lp.x, lp.y, accent.withAlpha (0.0f), lp.x + rb * 0.8f, lp.y, true));
                    g.fillEllipse (Rectangle<float> (rb * 1.6f, rb * 1.6f).withCentre (lp));
                }
                g.setGradientFill (ColourGradient (accent.withAlpha (0.10f + 0.35f * lv), c.x, c.y + rb * 0.9f, accent.withAlpha (0.0f), c.x, c.y - rb * 0.2f, false));
                g.fillPath (blob);
            }
            // bordo incandescente fatto di scintille
            glowCurve (g, blob, 1.4f + 1.4f * lv, Palette::measureLight.withMultipliedAlpha (jmin (1.0f, 0.5f + 2.0f * lv)), lv);
            {
                static const std::vector<float> jit = [] { std::vector<float> v; Random rnd (99); for (int i = 0; i < 420 * 2; ++i) v.push_back (rnd.nextFloat()); return v; }();
                for (int i = 0; i < 420; ++i)
                {
                    const float th = MathConstants<float>::twoPi * ((float) i + jit[(size_t) i * 2]) / 420.0f;
                    const float base = rb * (1.0f + 0.11f * lv * std::sin (3.0f * th + phase * 2.3f) + 0.07f * lv * std::sin (5.0f * th - phase * 3.4f)
                                             + 0.025f * std::sin (2.0f * th + phase * 0.9f));
                    const float j = jit[(size_t) i * 2 + 1];
                    const float rad = base + (j - 0.5f) * (3.0f + 9.0f * lv) * (1.0f + 0.6f * std::sin (phase * 6.0f + (float) i));
                    const auto p = at (rad, th);
                    const float s = 0.8f + 1.4f * j;
                    g.setColour (Colour (0xfffff4ea).withAlpha ((0.25f + 0.6f * j) * (0.55f + 0.45f * lv)));
                    g.fillRect (p.x - s * 0.5f, p.y - s * 0.5f, s, s);
                }
            }
            // fulmini che girano attorno al nucleo: quanti e quanto forti dipende dal suono
            {
                auto hash = [] (int a, int b, int k)
                {
                    uint32 h = (uint32) a * 374761393u + (uint32) b * 668265263u + (uint32) k * 2246822519u;
                    h = (h ^ (h >> 13)) * 1274126177u;
                    return (float) ((h ^ (h >> 16)) & 0xffffu) / 65535.0f;
                };
                const int nb = lv < 0.03f ? 0 : 1 + (int) (lv * 6.5f);
                const int tick = (int) (phase * 24.0f);   // il zig-zag cambia ~24 volte al secondo: sfarfallio da scarica elettrica
                const float rIn = rb * 1.06f, rOut = ring * 0.96f;
                for (int i = 0; i < nb; ++i)
                {
                    const float dir = i % 2 == 0 ? 1.0f : -1.0f;
                    const float start = phase * (1.8f + 0.35f * (float) i) * dir + (float) i * 2.4f;
                    const float span = (0.7f + 1.1f * hash (i, tick, 7)) * (0.6f + 0.6f * lv);
                    const int segs = 18;
                    Path bolt;
                    for (int s = 0; s <= segs; ++s)
                    {
                        const float t = (float) s / (float) segs;
                        const float env = std::sin (t * MathConstants<float>::pi);   // le estremita' toccano il nucleo e l'anello
                        const float rad = rIn + (rOut - rIn) * (0.5f + 0.5f * std::sin (t * 5.0f + (float) i))
                                          + (hash (i, tick, s) - 0.5f) * (rOut - rIn) * 0.9f * env;
                        const auto p = at (rad, start + span * t * dir);
                        if (s == 0) bolt.startNewSubPath (p); else bolt.lineTo (p);
                        // ramo che salta verso l'anello
                        if (s == 6 + (int) (hash (i, tick, 51) * 6.0f) && hash (i, tick, 52) > 0.45f)
                        {
                            Path br; br.startNewSubPath (p);
                            const float a0 = start + span * t * dir;
                            for (int q = 1; q <= 4; ++q)
                                br.lineTo (at (rad + (rOut + R * 0.06f - rad) * (float) q / 4.0f, a0 + (hash (i, tick, 60 + q) - 0.5f) * 0.25f));
                            bolt.addPath (br);
                        }
                    }
                    const float fl = (0.55f + 0.45f * hash (i, tick, 99)) * (0.5f + 0.5f * lv);
                    g.setColour (accent.withAlpha (0.22f * fl)); g.strokePath (bolt, PathStrokeType (9.0f, PathStrokeType::mitered, PathStrokeType::rounded));
                    g.setColour (accentLight.withAlpha (0.55f * fl)); g.strokePath (bolt, PathStrokeType (3.2f, PathStrokeType::mitered, PathStrokeType::rounded));
                    g.setColour (Colour (0xfffff8f0).withAlpha (0.95f * fl)); g.strokePath (bolt, PathStrokeType (1.2f, PathStrokeType::mitered, PathStrokeType::rounded));
                }
                // scarica dal nucleo all'anello sui colpi forti
                if (lv > 0.55f)
                    for (int i = 0; i < 2; ++i)
                    {
                        if (hash (i, tick, 200) > (lv - 0.45f) * 1.6f) continue;
                        const float a0 = hash (i, tick, 201) * MathConstants<float>::twoPi;
                        Path z; z.startNewSubPath (at (rb, a0));
                        for (int q = 1; q <= 7; ++q)
                            z.lineTo (at (rb + (ring - rb) * (float) q / 7.0f, a0 + (hash (i, tick, 210 + q) - 0.5f) * 0.22f));
                        g.setColour (accentLight.withAlpha (0.5f)); g.strokePath (z, PathStrokeType (3.5f));
                        g.setColour (Colours::white.withAlpha (0.95f)); g.strokePath (z, PathStrokeType (1.3f));
                    }
            }
            // riflesso
            g.setGradientFill (ColourGradient (Colours::white.withAlpha (0.22f), c.x - rb * 0.35f, c.y - rb * 0.45f, Colours::white.withAlpha (0.0f), c.x - rb * 0.05f, c.y - rb * 0.1f, true));
            g.fillEllipse (Rectangle<float> (rb * 0.7f, rb * 0.45f).withCentre ({ c.x - rb * 0.32f, c.y - rb * 0.45f }));
        }

        static PluginLook& get() { static PluginLook l; return l; }
    };

    //==============================================================================
    /** Legge un valore scritto a mano: "3,5"  "3.5 dB"  "2k"  "2k5"  "1.2 kHz"  "4:1"  "0,3 s" (su una manopola in ms).
        Restituisce false se il testo non comincia con un numero. */
    inline bool parseTypedValue (String t, const String& unit, double& out)
    {
        t = t.trim().toLowerCase().replaceCharacter (',', '.').replaceCharacter ((juce_wchar) 0x2212, '-');
        if (t.startsWith ("-inf")) { out = -1.0e9; return true; }
        int i = 0;
        bool neg = false, digits = false;
        if (t[0] == '-' || t[0] == '+') { neg = t[0] == '-'; ++i; }
        while (t[i] == ' ') ++i;
        const int from = i;
        for (bool dot = false; CharacterFunctions::isDigit (t[i]) || (t[i] == '.' && ! dot); ++i)
        {
            if (t[i] == '.') dot = true; else digits = true;
        }
        if (! digits) return false;
        double v = t.substring (from, i).getDoubleValue();
        const auto rest = t.substring (i).trimStart();
        if (rest.startsWithChar ('k'))
        {
            const auto frac = rest.substring (1).initialSectionContainingOnly ("0123456789");   // "2k5" = 2500
            if (frac.isNotEmpty()) v += frac.getDoubleValue() / std::pow (10.0, frac.length());
            v *= 1000.0;
        }
        else if (unit == "ms" && rest.startsWithChar ('s')) v *= 1000.0;
        else if (unit == "s" && rest.startsWith ("ms")) v *= 0.001;
        out = neg ? -v : v;
        return true;
    }

    /** Manopola degli effetti. In piu' rispetto a quella di JUCE:
          - clic sul numero (premi e rilascia senza trascinare) o Invio: campo per scrivere il valore esatto
          - clic destro: menu "Scrivi valore..." / "Valore predefinito"
          - Maiusc mentre si trascina: regolazione fine (un ottavo). Ctrl resta quello di JUCE (modo a velocita').
        Trascinamento, rotella, doppio clic e Alt + clic non cambiano. */
    class ValueSlider : public Slider, private Timer
    {
    public:
        ValueSlider (SliderStyle st, TextEntryBoxPosition box, const String& unitIn) : Slider (st, box), unit (unitIn)
        {
            if (st == RotaryHorizontalVerticalDrag) setWantsKeyboardFocus (true);   // per Invio
        }
        ~ValueSlider() override { stopTimer(); editing = false; }

        static constexpr float fineRatio = 0.125f;

        /** Scrive il valore come farebbe un trascinamento (inizio e fine del gesto): fuori scala viene limitato. */
        std::function<bool (const String&, double&)> parse;   // valori scelti da un elenco ("1/16", "Telefono")
        bool setTyped (const String& t)
        {
            double v = 0.0;
            if (! (parse != nullptr ? parse (t, v) : parseTypedValue (t, unit, v))) return false;
            if (fromShown) v = fromShown (v);
            ScopedDragNotification gesture (*this);
            setValue (jlimit (getMinimum(), getMaximum(), v), sendNotificationSync);
            return true;
        }
        /** Mostra e accetta il valore in un'altra unita' (per esempio ms al posto di 0..10): il parametro resta quello. */
        void showAs (const String& newUnit, std::function<String (double)> text, std::function<double (double)> back)
        {
            unit = newUnit; fromShown = std::move (back);
            textFromValueFunction = std::move (text);
            valueFromTextFunction = [this] (const String& t) { double v = 0.0; return parseTypedValue (t, unit, v) ? fromShown (v) : getValue(); };
            updateText();
        }
        void resetToDefault()
        {
            if (! isDoubleClickReturnEnabled()) return;
            ScopedDragNotification gesture (*this);
            setValue (getDoubleClickReturnValue(), sendNotificationSync);
        }

        void openField()
        {
            stopTimer();
            auto* parent = getParentComponent();
            if (! isEnabled() || parent == nullptr) return;
            if (getTextBoxPosition() != NoTextBox) { showTextBox(); return; }
            if (field == nullptr)
            {
                field = std::make_unique<TextEditor>();
                field->setJustification (Justification::centred);
                field->setFont (numberFont (17.0f, true));
                field->getProperties().set ("bq.value", true);   // campo arrotondato, vedi PluginLook
                field->setColour (TextEditor::backgroundColourId, Colours::transparentBlack);
                field->setSelectAllWhenFocused (true);
                field->onReturnKey = [this] { closeField (true, true); };
                field->onEscapeKey = [this] { closeField (false, true); };
                field->onFocusLost = [this] { closeField (true, false); };
            }
            const auto c = PluginLook::knobCircle (getBounds().toFloat(), *this).getCentre().toInt();
            field->setBounds (Rectangle<int> (76, 28).withCentre (c).constrainedWithin (parent->getLocalBounds().reduced (4)));
            const auto shown = getTextFromValue (getValue()).trim();
            field->setText (parse != nullptr ? shown : shown.initialSectionContainingOnly ("+-0123456789.,"), false);
            field->setTitle (getTitle());
            editing = true;
            parent->addAndMakeVisible (*field);
            field->toFront (false);
            if (field->isShowing()) field->grabKeyboardFocus();
            field->selectAll();
        }
        void closeField (bool commit, bool focusBack)
        {
            if (! editing) return;
            editing = false;   // prima di nascondere: perdere il fuoco richiama questa funzione
            if (commit) setTyped (field->getText());
            field->setVisible (false);
            if (focusBack && isShowing()) grabKeyboardFocus();
        }
        bool isEditing() const { return editing; }
        TextEditor* getField() const { return field.get(); }
        bool isWaitingToOpen() const { return isTimerRunning(); }

        bool keyPressed (const KeyPress& k) override
        {
            if (! k.isKeyCode (KeyPress::returnKey) || k.getModifiers().isAnyModifierKeyDown() || ! isRotary()) return false;   // le frecce non muovono i valori, come prima
            openField();
            return true;
        }
        void mouseDown (const MouseEvent& e) override
        {
            stopTimer();
            rightPress = e.mods.isPopupMenu();
            if (rightPress) { if (isEnabled()) showValueMenu(); return; }
            offset = {}; last = e.position; downValue = getValue();
            Slider::mouseDown (e);
        }
        void mouseDrag (const MouseEvent& e) override
        {
            if (rightPress) return;
            // il puntatore "visto" dalla manopola resta indietro mentre Maiusc e' premuto: nessun salto quando si preme o si lascia
            if (e.mods.isShiftDown()) offset += (last - e.position) * (1.0f - fineRatio);
            last = e.position;
            Slider::mouseDrag (offset == Point<float>() ? e : e.withNewPosition (e.position + offset));
        }
        void mouseUp (const MouseEvent& e) override
        {
            if (rightPress) { rightPress = false; return; }
            Slider::mouseUp (e);
            if (isEnabled() && isRotary() && e.getNumberOfClicks() == 1 && ! e.mods.isAnyModifierKeyDown()
                && getValue() == downValue && e.getDistanceFromDragStart() < 4 && numberArea().contains (e.mouseDownPosition))
                startTimer (jmax (1, MouseEvent::getDoubleClickTimeout() + 20 - (int) (e.eventTime - e.mouseDownTime).inMilliseconds()));   // un secondo clic e' il doppio clic (valore predefinito)
        }
        void mouseDoubleClick (const MouseEvent& e) override { stopTimer(); if (! e.mods.isPopupMenu()) Slider::mouseDoubleClick (e); }
        void mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w) override { stopTimer(); Slider::mouseWheelMove (e, w); }

        /** Zona del numero dentro al tappo. */
        Rectangle<float> numberArea() const
        {
            const auto circle = PluginLook::knobCircle (getLocalBounds().toFloat(), *this);
            return circle.withSizeKeepingCentre (circle.getWidth() * 0.56f, jmax (20.0f, circle.getHeight() * 0.30f));
        }

    private:
        void timerCallback() override { openField(); }
        void showValueMenu()
        {
            PopupMenu m;
            m.setLookAndFeel (&PluginLook::get());
            m.addItem (1, "Scrivi valore...");
            m.addItem (2, "Valore predefinito", isDoubleClickReturnEnabled());
            m.showMenuAsync (PopupMenu::Options().withMousePosition().withDeletionCheck (*this), [safe = Component::SafePointer<ValueSlider> (this)] (int r)
            {
                if (safe == nullptr) return;
                if (r == 1) safe->openField();
                if (r == 2) safe->resetToDefault();
            });
        }

        String unit;
        std::function<double (double)> fromShown;
        std::unique_ptr<TextEditor> field;
        Point<float> offset, last;
        double downValue = 0.0;
        bool editing = false, rightPress = false;
    };

    //==============================================================================
    /** Comandi della testata: accensione, le due meta' dell'interruttore A/B, ripristino. Mai il fuoco della tastiera:
        una barra spaziatrice di troppo non deve spegnere un effetto dal vivo. */
    class HeaderButton : public Button
    {
    public:
        enum class Kind { power, segmentA, segmentB, text };
        HeaderButton (Kind k, const String& title) : Button (title), kind (k)
        {
            setTitle (title);
            setButtonText (title);
            setWantsKeyboardFocus (false);
            setMouseClickGrabsKeyboardFocus (false);
        }
        std::function<void()> onMenu;   // clic destro
        bool highlighted = false;       // testo acceso ("Annulla" dopo un ripristino)

        void mouseDown (const MouseEvent& e) override
        {
            rightPress = e.mods.isPopupMenu();
            if (! rightPress) { Button::mouseDown (e); return; }
            if (onMenu && isEnabled()) onMenu();
        }
        void mouseDrag (const MouseEvent& e) override { if (! rightPress) Button::mouseDrag (e); }
        void mouseUp (const MouseEvent& e) override   { if (! rightPress) Button::mouseUp (e); rightPress = false; }

        void paintButton (Graphics& g, bool hot, bool down) override
        {
            using namespace Palette;
            const bool on = getToggleState(), en = isEnabled();
            const auto b = getLocalBounds().toFloat();
            const auto face = Colour (down ? 0xff14121b : hot && en ? 0xff342e47 : 0xff211d2d);
            if (kind == Kind::power)
            {
                const auto r = b.withSizeKeepingCentre (b.getHeight(), b.getHeight()).reduced (2.5f);
                const auto c = r.getCentre();
                g.setColour (face); g.fillEllipse (r);
                g.setColour (on && en ? accent : hot && en ? Palette::text.withAlpha (0.7f) : PluginLook::edgeColour (en)); g.drawEllipse (r.reduced (0.6f), 1.3f);
                g.setColour (! en ? textDim.withAlpha (0.5f) : on ? accentLight : textDim);
                const float q = r.getWidth() * 0.23f;
                Path p; p.addCentredArc (c.x, c.y + 0.5f, q, q, 0.0f, 0.75f, MathConstants<float>::twoPi - 0.75f, true);
                p.startNewSubPath (c.x, c.y - q - 1.5f); p.lineTo (c.x, c.y - 0.5f);
                g.strokePath (p, PathStrokeType (2.0f, PathStrokeType::curved, PathStrokeType::rounded));
                return;
            }
            const float rad = b.getHeight() * 0.5f - 0.5f;
            auto r = b.reduced (0.5f);
            Path shape;
            if (kind == Kind::text) shape.addRoundedRectangle (r, rad);
            else
            {
                const bool a = kind == Kind::segmentA;
                shape.addRoundedRectangle (r.getX(), r.getY(), r.getWidth(), r.getHeight(), rad, rad, a, ! a, a, ! a);
            }
            const bool lit = on && kind != Kind::text;
            if (lit) g.setGradientFill (ColourGradient (accentLight, 0.0f, 0.0f, accent.darker (0.15f), 0.0f, b.getBottom(), false));
            else g.setColour (face);
            g.fillPath (shape);
            g.setColour (lit ? accentLight : (hot || highlighted) && en ? accent.withAlpha (0.85f) : PluginLook::edgeColour (en).withMultipliedAlpha (0.8f));
            g.strokePath (shape, PathStrokeType (1.0f));
            g.setColour (! en ? textDim.withAlpha (0.55f) : lit ? Colour (PluginLook::inkOnLit) : highlighted ? accentLight : hot ? Palette::text : textDim.brighter (0.25f));
            g.setFont (uiFont (13.0f, lit ? Font::bold : Font::plain));
            g.drawText (getButtonText(), getLocalBounds(), Justification::centred, false);
        }
    private:
        const Kind kind;
        bool rightPress = false;
    };

    /** Le due impostazioni da confrontare e il ripristino annullabile. Vive quanto l'effetto (non nella sessione): chi apre la
        finestra lo passa all'editor, cosi' chiudere e riaprire non perde il confronto. */
    struct CompareState
    {
        std::vector<float> other;                      // valori dell'impostazione che non si sta sentendo (vuoto = mai toccata)
        bool onB = false;
        std::vector<float> beforeReset, afterReset;    // per annullare l'ultimo ripristino
    };
}
