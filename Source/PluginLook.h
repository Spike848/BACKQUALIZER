#pragma once
// Stile delle finestre degli effetti integrati, ispirato ai plugin "dopaminici" (metaTune di Slate Digital):
// fondo grafite con una lastra diagonale, manopole fisiche con anello di LED e valore su display a 7 segmenti,
// pulsanti a pillola che si accendono e lampeggiano quando vengono premuti, tutto che si illumina con l'audio
// che passa nell'effetto (intensita' letta dalla proprieta' "bq.glow" della finestra dell'effetto).
// (incluso da AuditionEffects.h prima delle interfacce degli effetti)

namespace AuditionFx
{
    /** Colori delle finestre degli effetti (nascondono quelli globali dentro AuditionFx). */
    namespace Palette
    {
        const Colour background   { 0xff141416 };
        const Colour panel        { 0xff1a1a1d };
        const Colour panelLight   { 0xff2c2c30 };   // LED e binari spenti
        const Colour outline      { 0xff3a3a3f };   // bordi dei pannelli
        const Colour grid         { 0xff26262a };
        const Colour text         { 0xffffffff };
        const Colour textDim      { 0xffa3a3a8 };
        const Colour focus        { 0xffffd34d };
        const Colour accent       { 0xffff7a1a };   // arancio fuoco
        const Colour accentLight  { 0xffffb357 };
        const Colour accentDeep   { 0xffc0260e };   // inizio dell'anello (rosso brace)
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
            setColour (TextEditor::backgroundColourId, Colour (0xff0b0b0d));
            setColour (TextEditor::textColourId, text);
            setColour (TextEditor::outlineColourId, outline);
            setColour (TextEditor::focusedOutlineColourId, accent);
            setColour (TextEditor::highlightColourId, accent.withAlpha (0.45f));
            setColour (CaretComponent::caretColourId, accent);
            setColour (ComboBox::backgroundColourId, Colour (0xff1d1d20));
            setColour (ComboBox::textColourId, accentLight);
            setColour (ComboBox::outlineColourId, outline);
            setColour (ComboBox::arrowColourId, accent);
            setColour (PopupMenu::backgroundColourId, Colour (0xff1a1a1d));
            setColour (PopupMenu::textColourId, text);
            setColour (PopupMenu::highlightedBackgroundColourId, accent.withAlpha (0.3f));
            setColour (PopupMenu::highlightedTextColourId, accentLight);
            setColour (ToggleButton::textColourId, text);
            setColour (ToggleButton::tickColourId, accent);
            setColour (TooltipWindow::backgroundColourId, Colour (0xff1d1d20));
            setColour (TooltipWindow::textColourId, text);
            setColour (TooltipWindow::outlineColourId, outline);
            setColour (TextButton::buttonColourId, Colour (0xff232326));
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
            l->setFont (Font (uiFont (13.0f)));
            return l;
        }

        // ---------------------------------------------------------------- audio e animazioni
        /** Quanto audio passa nell'effetto (0..1), messo dalla finestra dell'effetto nella proprieta' "bq.glow". */
        static float glowOf (const Component& c)
        {
            for (auto* p = &c; p != nullptr; p = p->getParentComponent())
                if (auto* v = p->getProperties().getVarPointer ("bq.glow"))
                    return (float) (double) *v;
            return 0.0f;
        }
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
            return c.brighter (0.35f * glow);
        }

        // ---------------------------------------------------------------- display a 7 segmenti
        static float sevenSegWidth (const String& s, float h)
        {
            float w = 0.0f;
            for (auto ch : s) w += (ch == '.' || ch == ':') ? h * 0.2f : ch == ' ' ? h * 0.3f : h * 0.62f;
            return w;
        }
        static void drawSevenSeg (Graphics& g, const String& s, float x, float yTop, float h, Colour c, float glow, bool ghosts = true)
        {
            static const uint8 mask[10] = { 0x3f, 0x06, 0x5b, 0x4f, 0x66, 0x6d, 0x7d, 0x07, 0x7f, 0x6f };   // bit 0..6 = a..g
            const float W = h * 0.5f, t = jmax (1.4f, h * 0.12f), r = t * 0.5f;
            Path lit, ghost;
            for (auto ch : s)
            {
                if (ch == '.' || ch == ':')
                {
                    const float dx = x + h * 0.06f;
                    lit.addEllipse (dx, yTop + h - t, t, t);
                    if (ch == ':') lit.addEllipse (dx, yTop + h * 0.3f, t, t);
                    x += h * 0.2f;
                    continue;
                }
                if (ch == ' ') { x += h * 0.3f; continue; }
                int m = 0;
                if (ch >= '0' && ch <= '9') m = mask[ch - '0'];
                else if (ch == '-') m = 0x40;
                else if (ch == '+') m = 0x40;
                const float hx = x + t * 0.6f, hw = W - t * 1.2f, vh = h * 0.5f - t * 1.0f;
                const Rectangle<float> seg[7] = {
                    { hx, yTop, hw, t },                                   // a
                    { x + W - t, yTop + t * 0.5f + r * 0.4f, t, vh },     // b
                    { x + W - t, yTop + h * 0.5f + r * 0.6f, t, vh },     // c
                    { hx, yTop + h - t, hw, t },                           // d
                    { x, yTop + h * 0.5f + r * 0.6f, t, vh },             // e
                    { x, yTop + t * 0.5f + r * 0.4f, t, vh },             // f
                    { hx, yTop + h * 0.5f - t * 0.5f, hw, t } };          // g
                for (int k = 0; k < 7; ++k)
                    ((m >> k) & 1 ? lit : ghost).addRoundedRectangle (seg[k], r);
                x += h * 0.62f;
            }
            const auto sh = AffineTransform::shear (-0.09f, 0.0f).translated (0.09f * (yTop + h), 0.0f);
            lit.applyTransform (sh); ghost.applyTransform (sh);
            if (ghosts) { g.setColour (c.withAlpha (0.06f)); g.fillPath (ghost); }
            g.setColour (Palette::accent.withAlpha (0.10f + 0.25f * glow));
            g.strokePath (lit, PathStrokeType (t * 1.3f));
            g.setColour (c);
            g.fillPath (lit);
        }
        /** Testo di un valore ("-24.0 dB"): cifre a 7 segmenti e unita' piccola accanto, centrato in r. */
        static void drawValue (Graphics& g, const String& txt, Rectangle<float> r, float h, Colour c, float glow)
        {
            int n = 0;
            while (n < txt.length() && String ("0123456789.-+:").containsChar (txt[n])) ++n;
            const auto num = txt.substring (0, n).trimEnd(), unit = txt.substring (n).trim();
            if (num.isEmpty() || num == "-")
            {
                g.setColour (c); g.setFont (uiFont (h * 0.95f, Font::bold));
                g.drawFittedText (txt, r.toNearestInt(), Justification::centred, 1, 0.7f);
                return;
            }
            const Font uf (uiFont (jmax (8.0f, h * 0.55f)));
            auto measure = [&] (float hh) { return sevenSegWidth (num, hh) + (unit.isEmpty() ? 0.0f : 3.0f + GlyphArrangement::getStringWidth (Font (uiFont (jmax (8.0f, hh * 0.55f))), unit)); };
            while (h > 7.0f && measure (h) > r.getWidth()) h *= 0.92f;
            const float w = measure (h);
            const float x0 = r.getCentreX() - w * 0.5f, y0 = r.getCentreY() - h * 0.5f;
            drawSevenSeg (g, num, x0, y0, h, c, glow);
            if (unit.isNotEmpty())
            {
                g.setColour (c.withMultipliedAlpha (0.75f));
                g.setFont (uiFont (jmax (8.0f, h * 0.55f)));
                g.drawText (unit, Rectangle<float> (x0 + sevenSegWidth (num, h) + 3.0f, y0, 80.0f, h + 1.0f), Justification::bottomLeft);
            }
        }

        // ---------------------------------------------------------------- manopola fisica con anello di LED
        void drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, Slider& s) override
        {
            using namespace Palette;
            auto b = Rectangle<int> (x, y, w, h).toFloat();
            const float d = jmin (b.getWidth(), b.getHeight(), s.getProperties().contains ("bq.big") ? 156.0f : 104.0f);
            const float R = d * 0.5f - 1.0f;
            const auto c = b.getCentre();
            const float ang = a0 + pos * (a1 - a0);
            const bool on = s.isEnabled(), hot = s.isMouseOverOrDragging();
            const float glow = on ? glowOf (s) : 0.0f;
            auto pt = [&] (float rr, float a) { return Point<float> (c.x + rr * std::sin (a), c.y - rr * std::cos (a)); };

            // alone che pulsa con l'audio
            if (on && (glow > 0.02f || hot))
            {
                const float a = jmin (0.55f, 0.08f + 0.45f * glow + (hot ? 0.10f : 0.0f));
                ColourGradient halo (accent.withAlpha (a), c.x, c.y, accent.withAlpha (0.0f), c.x + R * 1.0f, c.y, true);
                halo.addColour (0.55, accent.withAlpha (a * 0.6f));
                g.setGradientFill (halo);
                g.fillEllipse (Rectangle<float> (R * 2.0f, R * 2.0f).withCentre (c));
            }
            // corpo esterno (ghiera)
            const auto body = Rectangle<float> (R * 1.86f, R * 1.86f).withCentre (c);
            g.setColour (Colours::black.withAlpha (0.55f));
            g.fillEllipse (body.translated (0.0f, R * 0.05f).expanded (1.5f));
            g.setGradientFill (ColourGradient (Colour (0xff3c3c41), c.x, body.getY(), Colour (0xff141416), c.x, body.getBottom(), false));
            g.fillEllipse (body);
            g.setColour (hot && on ? accent.withAlpha (0.55f) : Colour (0x22ffffff));
            g.drawEllipse (body.reduced (0.5f), 1.0f);
            // canale scuro dei LED
            const float rr = R * 0.78f, tw = R * 0.22f;
            Path trough; trough.addCentredArc (c.x, c.y, rr, rr, 0.0f, a0 - 0.06f, a1 + 0.06f, true);
            g.setColour (Colour (0xff0c0c0e));
            g.strokePath (trough, PathStrokeType (tw, PathStrokeType::curved, PathStrokeType::rounded));
            // LED: dal valore 0 (se il range lo comprende) o dall'inizio fino al valore
            float from = a0;
            if (s.getMinimum() < 0.0 && s.getMaximum() > 0.0) from = a0 + (float) s.valueToProportionOfLength (0.0) * (a1 - a0);
            const int n = jlimit (22, 46, (int) (d / 2.6f));
            const float lo = jmin (from, ang), hi = jmax (from, ang);
            const float th = jmax (1.4f, R * 0.05f);
            for (int i = 0; i < n; ++i)
            {
                const float t = (float) i / (float) (n - 1), a = a0 + t * (a1 - a0);
                const bool l = a >= lo - 0.001f && a <= hi + 0.001f && hi - lo > 0.001f;
                const auto p1 = pt (rr - tw * 0.30f, a), p2 = pt (rr + tw * 0.30f, a);
                if (l && on)
                {
                    const auto col = ledColour (t, glow);
                    g.setColour (col.withAlpha (0.16f + 0.30f * glow));
                    g.drawLine ({ p1, p2 }, th * 2.8f);
                    g.setColour (col);
                }
                else g.setColour (l ? textDim.darker (0.3f) : Colour (0xff2a2a2e));
                g.drawLine ({ p1, p2 }, th);
            }
            // tappo interno con il puntino che gira
            const float rc = R * 0.63f;
            const auto cap = Rectangle<float> (rc * 2.0f, rc * 2.0f).withCentre (c);
            g.setColour (Colours::black.withAlpha (0.6f));
            g.fillEllipse (cap.expanded (2.0f).translated (0.0f, 1.5f));
            g.setGradientFill (ColourGradient (Colour (0xff2b2b2f), c.x, cap.getY(), Colour (0xff0d0d0f), c.x, cap.getBottom(), false));
            g.fillEllipse (cap);
            {
                Path rim; rim.addCentredArc (c.x, c.y, rc - 0.8f, rc - 0.8f, 0.0f, -1.2f, 1.2f, true);
                g.setColour (Colour (0x26ffffff));
                g.strokePath (rim, PathStrokeType (1.2f));
            }
            const auto dot = pt (rc + (rr - tw * 0.5f - rc) * 0.5f + 0.5f, ang);
            const float ds = jmax (3.0f, R * 0.07f);
            if (on) { g.setColour (accent.withAlpha (0.35f + 0.4f * glow)); g.fillEllipse (Rectangle<float> (ds * 2.6f, ds * 2.6f).withCentre (dot)); }
            g.setColour (on ? accentLight.brighter (0.3f * glow) : textDim);
            g.fillEllipse (Rectangle<float> (ds, ds).withCentre (dot));

            // valore (7 segmenti) e nome dentro al tappo
            const auto name = s.getProperties()["bq.name"].toString();
            const float vh = jlimit (9.0f, 30.0f, rc * 0.42f);
            auto vr = Rectangle<float> (rc * 1.62f, vh + 2.0f).withCentre ({ c.x, c.y - (name.isNotEmpty() ? rc * 0.16f : 0.0f) });
            drawValue (g, s.getTextFromValue (s.getValue()), vr, vh, on ? Colour (0xfffff3e6) : textDim, glow);
            if (name.isNotEmpty())
            {
                g.setColour (on ? text.withAlpha (0.85f) : textDim);
                g.setFont (uiFont (jlimit (8.5f, 14.0f, rc * 0.24f)));
                g.drawFittedText (name, Rectangle<float> (rc * 1.6f, rc * 0.42f).withCentre ({ c.x, c.y + rc * 0.40f }).toNearestInt(), Justification::centred, 2, 0.75f);
            }
            if (s.hasKeyboardFocus (false))
            {
                g.setColour (focus.withAlpha (0.8f));
                g.drawEllipse (body.expanded (2.0f), 1.2f);
            }
        }

        // ---------------------------------------------------------------- barre a LED
        /** Barra a LED: frac di riempimento da sinistra (o da destra con fromRight). */
        static void ledBar (Graphics& g, Rectangle<float> r, float lo, float hi, float glow, bool enabled = true)
        {
            using namespace Palette;
            g.setColour (Colour (0xff0b0b0d));
            g.fillRoundedRectangle (r.expanded (2.0f), 3.0f);
            const float seg = jlimit (3.0f, 7.0f, r.getHeight() * 0.55f), gap = jmax (1.5f, seg * 0.35f);
            const int n = jmax (4, (int) ((r.getWidth() + gap) / (seg + gap)));
            const float sw = (r.getWidth() - gap * (float) (n - 1)) / (float) n;
            for (int i = 0; i < n; ++i)
            {
                const float t0 = (float) i / (float) n, t1 = (float) (i + 1) / (float) n;
                const bool l = t1 > lo + 0.0001f && t0 < hi - 0.0001f;
                auto cell = Rectangle<float> (r.getX() + (float) i * (sw + gap), r.getY(), sw, r.getHeight());
                if (l && enabled)
                {
                    const auto col = ledColour ((t0 + t1) * 0.5f, glow);
                    g.setColour (col.withAlpha (0.18f + 0.25f * glow)); g.fillRoundedRectangle (cell.expanded (1.5f), 2.0f);
                    g.setColour (col);
                }
                else g.setColour (l ? textDim.darker (0.4f) : Colour (0xff27272b));
                g.fillRoundedRectangle (cell, 1.5f);
            }
        }
        static void ledBarV (Graphics& g, Rectangle<float> r, float lo, float hi, float glow, bool enabled = true)
        {
            using namespace Palette;
            g.setColour (Colour (0xff0b0b0d));
            g.fillRoundedRectangle (r.expanded (2.0f), 3.0f);
            const float seg = 4.0f, gap = 2.0f;
            const int n = jmax (4, (int) ((r.getHeight() + gap) / (seg + gap)));
            const float sh = (r.getHeight() - gap * (float) (n - 1)) / (float) n;
            for (int i = 0; i < n; ++i)
            {
                const float t0 = (float) i / (float) n, t1 = (float) (i + 1) / (float) n;
                const bool l = t1 > lo + 0.0001f && t0 < hi - 0.0001f;
                auto cell = Rectangle<float> (r.getX(), r.getBottom() - (float) (i + 1) * (sh + gap) + gap, r.getWidth(), sh);
                if (l && enabled)
                {
                    const auto col = ledColour ((t0 + t1) * 0.5f, glow);
                    g.setColour (col.withAlpha (0.18f + 0.25f * glow)); g.fillRoundedRectangle (cell.expanded (1.5f), 2.0f);
                    g.setColour (col);
                }
                else g.setColour (l ? textDim.darker (0.4f) : Colour (0xff27272b));
                g.fillRoundedRectangle (cell, 1.5f);
            }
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
                ledBarV (g, tr, jmin (z, p), jmax (z, p), glow, on);
                auto th = Rectangle<float> (22.0f, 10.0f).withCentre ({ tr.getCentreX(), sp });
                g.setColour (Colours::black.withAlpha (0.5f)); g.fillRoundedRectangle (th.translated (0, 1.5f), 4.0f);
                g.setGradientFill (ColourGradient (Colour (0xff4a4a50), 0, th.getY(), Colour (0xff1c1c1f), 0, th.getBottom(), false));
                g.fillRoundedRectangle (th, 4.0f);
                g.setColour (on ? accent : textDim); g.fillRect (th.withSizeKeepingCentre (14.0f, 1.6f));
                if (s.hasKeyboardFocus (false) || s.isMouseOverOrDragging()) { g.setColour (focus.withAlpha (0.7f)); g.drawRoundedRectangle (th.expanded (1.5f), 5.0f, 1.0f); }
                return;
            }
            if (st == Slider::LinearBar)
            {
                auto r = b.reduced (1.0f, 2.0f);
                g.setGradientFill (ColourGradient (Colour (0xff0b0b0d), 0, r.getY(), Colour (0xff16161a), 0, r.getBottom(), false));
                g.fillRoundedRectangle (r, 4.0f);
                const float zx = r.getX() + z * r.getWidth();
                auto fill = Rectangle<float>::leftTopRightBottom (jmin (zx, sp), r.getY(), jmax (zx, sp), r.getBottom()).getIntersection (r);
                if (on && fill.getWidth() > 0.5f)
                {
                    g.setGradientFill (ColourGradient (accentDeep.withAlpha (0.75f), r.getX(), 0, accent.withAlpha (0.85f + 0.15f * glow), r.getRight(), 0, false));
                    g.fillRoundedRectangle (fill, 4.0f);
                    g.setColour (accentLight.withAlpha (0.5f + 0.5f * glow));
                    g.fillRect (Rectangle<float> (jmax (zx, sp) - 1.5f, r.getY() + 2.0f, 1.5f, r.getHeight() - 4.0f));
                }
                g.setColour (s.isMouseOverOrDragging() && on ? accent.withAlpha (0.6f) : Colour (0xff2e2e33));
                g.drawRoundedRectangle (r, 4.0f, 1.0f);
                return;
            }
            if (st != Slider::LinearHorizontal) { LookAndFeel_V4::drawLinearSlider (g, x, y, w, h, sp, 0, 0, st, s); return; }
            auto tr = b.withSizeKeepingCentre (b.getWidth() - 4.0f, jmin (12.0f, b.getHeight() - 6.0f));
            const float p = jlimit (0.0f, 1.0f, (sp - tr.getX()) / tr.getWidth());
            ledBar (g, tr, jmin (z, p), jmax (z, p), glow, on);
            if (s.hasKeyboardFocus (false) || s.isMouseOverOrDragging()) { g.setColour (accent.withAlpha (0.5f)); g.drawRoundedRectangle (tr.expanded (3.0f), 4.0f, 1.0f); }
        }

        // ---------------------------------------------------------------- pillole (menu, pulsanti, interruttori)
        static void pill (Graphics& g, Rectangle<float> r, bool lit, bool hot, bool down, float flash, float glow, bool enabled)
        {
            using namespace Palette;
            const float rad = r.getHeight() * 0.5f;
            if (down) r = r.reduced (1.0f);
            g.setColour (Colours::black.withAlpha (0.5f));
            g.fillRoundedRectangle (r.translated (0.0f, 1.5f), rad);
            if (lit && enabled)
            {
                const float a = jmin (0.8f, 0.22f + 0.30f * glow + 0.45f * flash);
                g.setColour (accent.withAlpha (a * 0.45f)); g.fillRoundedRectangle (r.expanded (5.0f), rad + 5.0f);
                g.setColour (accent.withAlpha (a * 0.6f));  g.fillRoundedRectangle (r.expanded (2.5f), rad + 2.5f);
                g.setGradientFill (ColourGradient (accentLight.brighter (0.25f * flash), r.getX(), r.getY(), accent.darker (down ? 0.5f : 0.25f), r.getX(), r.getBottom(), false));
                g.fillRoundedRectangle (r, rad);
                g.setColour (Colour (0x55ffffff)); g.drawRoundedRectangle (r.reduced (0.5f), rad, 1.0f);
            }
            else
            {
                g.setGradientFill (ColourGradient (Colour (down ? 0xff141416 : (hot ? 0xff34343a : 0xff2a2a2e)), r.getX(), r.getY(),
                                                   Colour (down ? 0xff1d1d20 : 0xff18181b), r.getX(), r.getBottom(), false));
                g.fillRoundedRectangle (r, rad);
                g.setColour (hot && enabled ? accent.withAlpha (0.55f) : Colour (0xff3c3c42));
                g.drawRoundedRectangle (r.reduced (0.5f), rad, 1.0f);
            }
        }

        void drawComboBox (Graphics& g, int w, int h, bool down, int, int, int, int, ComboBox& box) override
        {
            using namespace Palette;
            auto r = Rectangle<float> (0, 0, (float) w, (float) h).reduced (1.0f, 2.0f);
            pill (g, r, false, box.isMouseOver (true) || box.hasKeyboardFocus (true), down, 0.0f, 0.0f, box.isEnabled());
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
        }
        void drawButtonText (Graphics& g, TextButton& b, bool, bool) override
        {
            g.setColour (b.isEnabled() ? Palette::text : Palette::textDim);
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
                g.setColour (Colours::white.withAlpha (0.45f)); g.fillEllipse (led.expanded (2.5f));
                g.setColour (Colours::white); g.fillEllipse (led);
            }
            else { g.setColour (Colour (0xff111113)); g.fillEllipse (led); g.setColour (Colour (0xff4a4a50)); g.drawEllipse (led, 1.0f); }
            g.setColour (st && b.isEnabled() ? Colours::white : (hot ? text : textDim));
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
            g.setColour (Colour (0x30ffffff));
            g.drawRoundedRectangle (r.expanded (1.0f).translated (0.0f, 0.5f), 7.0f, 1.0f);
            g.setGradientFill (ColourGradient (Colour (0xff050506), 0, r.getY(), Colour (0xff0d0d10), 0, r.getBottom(), false));
            g.fillRoundedRectangle (r, 6.0f);
            g.setColour (Colours::black);
            g.drawRoundedRectangle (r, 6.0f, 1.2f);
        }
        /** Curva arancio con bagliore (piu' intenso con l'audio). */
        static void glowCurve (Graphics& g, const Path& p, float thick = 2.5f, Colour c = Palette::accent, float glow = 0.0f)
        {
            g.setColour (c.withAlpha (0.10f + 0.18f * glow)); g.strokePath (p, PathStrokeType (thick * (4.0f + 2.0f * glow), PathStrokeType::curved, PathStrokeType::rounded));
            g.setColour (c.withAlpha (0.25f + 0.2f * glow)); g.strokePath (p, PathStrokeType (thick * 2.2f, PathStrokeType::curved, PathStrokeType::rounded));
            g.setColour (c.brighter (0.15f + 0.4f * glow));  g.strokePath (p, PathStrokeType (thick, PathStrokeType::curved, PathStrokeType::rounded));
        }

        static PluginLook& get() { static PluginLook l; return l; }
    };
}
