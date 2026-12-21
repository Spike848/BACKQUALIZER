#pragma once
#include <deque>

#include <JuceHeader.h>
#include "AudioEngine.h"
#include "LookAndFeel.h"
#include "PresetIO.h"
#include "ScaledContent.h"
#include "DarkTitleBar.h"
#include "Autostart.h"

class MainComponent;

/** Descrizione dell'effetto integrato di quel tipo: cercato per tipo, non per posizione nell'elenco. */
inline juce::PluginDescription builtinFxDescription (AuditionFx::Kind kind)
{
    for (auto& i : AuditionFx::infos())
        if (i.kind == kind) return AuditionFx::describe (i);
    jassertfalse;
    return {};
}

//==============================================================================
class LevelMeter : public juce::Component
{
public:
    void setLevels (float l, float r)
    {
        levelL = juce::jmax (l, levelL * 0.82f);
        levelR = juce::jmax (r, levelR * 0.82f);
        if (l >= 1.0f || r >= 1.0f) clipHold = 60;
        else if (clipHold > 0) --clipHold;
        // ridisegna solo se cambia il numero di segmenti accesi o il LED di clip (cio' che si vede davvero)
        const int segs = numSegsFor ((float) getHeight() - 5.0f);
        const int key = (litFor (levelL, segs) << 16) | (litFor (levelR, segs) << 1) | (clipHold > 0 ? 1 : 0);
        if (key != lastKey) { lastKey = key; repaint(); }
    }

    LevelMeter() { setOpaque (false); }

    void paint (juce::Graphics& g) override
    {
        auto area = getLocalBounds().toFloat();
        g.setColour (juce::Colour (0xe6060509));
        g.fillRoundedRectangle (area, 3.0f);

        auto clip = area.removeFromTop (4.0f);
        g.setColour (clipHold > 0 ? Palette::danger : juce::Colour (0xff2a0c0c));
        g.fillRect (clip.reduced (1.0f, 0.0f));
        area.removeFromTop (1.0f);

        auto w = (area.getWidth() - 3.0f) / 2.0f;
        drawBar (g, { area.getX() + 1.0f, area.getY(), w, area.getHeight() }, levelL);
        drawBar (g, { area.getX() + 2.0f + w, area.getY(), w, area.getHeight() }, levelR);
    }

private:
    // meter a segmenti LED, come le barre del logo: giallo in basso, arancio, rosso in alto
    static constexpr float segH = 1.0f, gap = 0.0f;   // un "segmento" per pixel: barra continua
    static int numSegsFor (float barHeight) { return juce::jmax (1, (int) ((barHeight + gap) / (segH + gap))); }
    static int litFor (float level, int numSegs)
    {
        const float db = juce::Decibels::gainToDecibels (level, -60.0f);
        return juce::roundToInt (juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 66.0f) * (float) numSegs);
    }

    static void drawBar (juce::Graphics& g, juce::Rectangle<float> r, float level)
    {
        const int numSegs = numSegsFor (r.getHeight());
        const int lit = litFor (level, numSegs);

        const float litH = (float) lit;
        if (litH > 0.0f)
        {
            auto bar = r.withTop (r.getBottom() - litH);
            juce::ColourGradient cg (Palette::fireYellow, 0.0f, r.getBottom(), Palette::fireRed, 0.0f, r.getY(), false);
            cg.addColour (0.6, Palette::fireOrange);
            g.setGradientFill (cg);
            g.fillRect (bar);
            g.setColour (juce::Colour (0xfffff0c8));
            g.fillRect (bar.withHeight (1.0f));
        }
    }

    float levelL = 0.0f, levelR = 0.0f;
    int clipHold = 0, lastKey = -1;
};

//==============================================================================
/** Meter orizzontale in dB con scala e valore di picco (sotto il fader). */
class DbMeter : public juce::Component, public juce::SettableTooltipClient
{
public:
    /** Chiamata 60 volte al secondo. meanSqL/R: energia media dall'ultima chiamata (-1 = nessun dato nuovo). */
    void setLevels (float l, float r, float meanSqL = -1.0f, float meanSqR = -1.0f)
    {
        // valori non finiti (plugin difettoso): scartati, altrimenti resterebbero nel meter per sempre
        if (! std::isfinite (l)) l = 0.0f;
        if (! std::isfinite (r)) r = 0.0f;
        if (! std::isfinite (meanSqL) || ! std::isfinite (meanSqR)) meanSqL = meanSqR = -1.0f;
        // picco: sale subito, scende di circa 40 dB al secondo
        levelL = juce::jmax (l, levelL * 0.922f);
        levelR = juce::jmax (r, levelR * 0.922f);
        // RMS: media di circa 300 ms (come un VU veloce)
        if (meanSqL >= 0.0f) { energyL += 0.054f * (meanSqL - energyL); energyR += 0.054f * (meanSqR - energyR); }
        const float pk = juce::jmax (l, r);
        if (pk >= hold) { hold = pk; holdFrames = 90; }
        else
        {
            if (holdFrames > 0) --holdFrames;   // mai sotto zero
            if (holdFrames <= 0) hold *= 0.959f;
        }
        // ridisegna solo se cambia cio' che si vede: segmenti accesi e numero del picco (0,1 dB)
        const auto bar = vertical ? vBars() : barArea();
        const float holdDb = juce::Decibels::gainToDecibels (hold, -60.0f);
        const int holdKey = holdDb <= -60.0f ? 0 : juce::roundToInt (holdDb * 10.0f) + 1001;   // 0 = "-inf", come in paint
        auto lit = [&] (float lv) { return vertical ? litCountV (lv, bar) : litCount (lv, bar); };
        auto rp  = [&] (float e)  { return vertical ? rmsY (e, bar) : rmsX (e, bar); };
        const MeterKey key { lit (levelL), lit (levelR), rp (std::sqrt (energyL)), rp (std::sqrt (energyR)), holdKey, holdDb >= 0.0f };
        if (! keyValid || ! (key == lastKey)) { lastKey = key; keyValid = true; repaint(); }
    }

    DbMeter() { setOpaque (false); }

    /** Verticale: picco in alto, due barre che salgono e scala a destra (per le colonne del mixer). */
    void setVertical (bool v) { vertical = v; resized(); repaint(); }

    void mouseDown (const juce::MouseEvent&) override { hold = 0.0f; keyValid = false; repaint(); }

    void resized() override
    {
        // la scala non cambia mai: tacche e numeri si calcolano qui, non a ogni disegno
        ticks.clear();
        labels.clear();
        keyValid = false;
        scaleCache = {};
        segColours.clear();
        if (vertical)
        {
            const auto b = vBars();
            if (b.getHeight() < 12.0f) return;   // troppo piccolo (o dimensione 0): niente scala
            const float sx = b.getRight() + 2.0f;
            for (int db : { -48, -36, -24, -18, -12, -6, -3, 0, 6 })
                ticks.push_back ({ (int) yFor ((float) db, b), db == 0 ? Palette::fireRed : Palette::textDim.withAlpha (0.6f) });
            std::vector<juce::Range<float>> used;
            for (int db : { 0, -12, -24, -48, 6, -6, -36, -18, -3 })
            {
                const float y = juce::jlimit (b.getY(), b.getBottom() - 11.0f, yFor ((float) db, b) - 5.5f);
                const juce::Range<float> span (y - 1.0f, y + 12.0f);
                bool overlaps = false;
                for (auto& u : used) if (u.intersects (span)) { overlaps = true; break; }
                if (overlaps) continue;
                used.push_back (span);
                labels.push_back ({ db > 0 ? "+" + juce::String (db) : juce::String (db), juce::Rectangle<float> (sx + 4.0f, y, (float) getWidth() - sx - 4.0f, 11.0f),
                                    db == 0 ? Palette::fireOrange : Palette::textDim });
            }
            return;
        }
        const auto r = barArea().withTrimmedTop (barsHeight());   // sotto le due barre, come in paint
        if (r.getWidth() < 40.0f || r.getHeight() <= 0.0f) return;   // troppo piccolo (o dimensione 0): niente scala
        for (int db : { -48, -36, -24, -18, -12, -6, -3, 0, 6 })
            ticks.push_back ({ (int) xFor ((float) db, r), db == 0 ? Palette::fireRed : Palette::textDim.withAlpha (0.6f) });
        const juce::Font font (juce::FontOptions (10.0f));
        std::vector<juce::Range<float>> used;
        for (int db : { 0, -12, -24, -48, 6, -6, -36, -18, -3 })
        {
            const auto label = db > 0 ? "+" + juce::String (db) : juce::String (db);
            const float w = juce::GlyphArrangement::getStringWidth (font, label) + 2.0f;
            const float x = juce::jlimit (r.getX(), r.getRight() - w, xFor ((float) db, r) - w * 0.5f);
            const juce::Range<float> span (x - 3.0f, x + w + 3.0f);
            bool overlaps = false;
            for (auto& u : used) if (u.intersects (span)) { overlaps = true; break; }
            if (overlaps) continue;
            used.push_back (span);
            labels.push_back ({ label, juce::Rectangle<float> (x, r.getY() + 1.0f, w, 11.0f), db == 0 ? Palette::fireOrange : Palette::textDim });
        }
    }

    void paint (juce::Graphics& g) override
    {
        if (vertical) { paintVertical (g); return; }
        auto r = getLocalBounds().toFloat();
        auto text = r.removeFromRight (46.0f);
        r.removeFromRight (4.0f);
        const float holdDb = juce::Decibels::gainToDecibels (hold, -60.0f);
        const bool clipping = holdDb >= 0.0f;   // segue il picco: resta rosso ~1,5 s e poi scende da solo
        if (clipping)
        {
            g.setColour (Palette::danger);
            g.fillRect (text.withSizeKeepingCentre (text.getWidth(), juce::jmin (16.0f, text.getHeight())));
        }
        g.setColour (clipping ? juce::Colours::white : Palette::fireYellow);
        g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
        g.drawText (holdDb <= -60.0f ? juce::String ("-inf") : juce::String (holdDb, 1), text, juce::Justification::centredRight);

        auto bars = r.removeFromTop (barsHeight());
        paintTrough (g, bars, false);
        auto barL = bars.removeFromTop (bars.getHeight() * 0.5f).reduced (0.0f, 0.5f), barR = bars.reduced (0.0f, 0.5f);
        const float scale = g.getInternalContext().getPhysicalPixelScaleFactor();
        drawBar (g, barL, levelL);
        drawBar (g, barR, levelR);
        // linea bianca sottile: livello medio (RMS), cioe' il volume percepito
        g.setColour (juce::Colours::white);
        for (auto [bar, e] : { std::pair { barL, energyL }, std::pair { barR, energyR } })
            if (e > 1.0e-7f) g.fillRect (juce::Rectangle<float> ((float) rmsX (std::sqrt (e), bar) - 1.0f, bar.getY(), 2.0f, bar.getHeight()));

        // scala dB (precalcolata in resized): tacche per tutti i valori, numeri solo dove c'è spazio.
        // Il testo costa: si disegna una volta in un'immagine e poi si copia.
        if (! scaleCache.isValid() || scaleCacheScale != scale)
        {
            scaleCacheScale = scale;
            scaleCache = juce::Image (juce::Image::ARGB, juce::jmax (1, juce::roundToInt ((float) getWidth() * scale)),
                                      juce::jmax (1, juce::roundToInt ((float) getHeight() * scale)), true);
            juce::Graphics sg (scaleCache);
            sg.addTransform (juce::AffineTransform::scale (scale));
            for (auto& t : ticks)
            {
                sg.setColour (t.colour);
                sg.drawVerticalLine (t.x, r.getY(), r.getY() + 3.0f);
            }
            sg.setFont (juce::FontOptions (11.0f));
            for (auto& l : labels)
            {
                sg.setColour (l.colour);
                sg.drawText (l.text, l.area, juce::Justification::centred, false);
            }
        }
        if (scale == 1.0f) g.drawImageAt (scaleCache, 0, 0);
        else g.drawImageTransformed (scaleCache, juce::AffineTransform::scale (1.0f / scale));
    }

private:
    bool vertical = false;
    static constexpr float vScaleW = 26.0f;

    /** Verticale: area delle due barre (sotto il numero del picco, a sinistra della scala). */
    juce::Rectangle<float> vBars() const
    {
        return getLocalBounds().toFloat().withTrimmedTop (19.0f).withTrimmedBottom (2.0f).withTrimmedRight (vScaleW);
    }
    static float yFor (float db, juce::Rectangle<float> r)
    {
        return r.getBottom() - juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 66.0f) * r.getHeight();
    }
    static int litCountV (float level, juce::Rectangle<float> r)
    {
        const float litY = yFor (juce::Decibels::gainToDecibels (level, -60.0f), r);
        return juce::roundToInt ((r.getBottom() - juce::jmax (r.getY(), litY)) * 2.0f);   // mezzo pixel: barra fluida
    }
    static int rmsY (float rms, juce::Rectangle<float> r) { return juce::roundToInt (yFor (juce::Decibels::gainToDecibels (rms, -60.0f), r)); }

    /** Fondo delle barre: vasca scura arrotondata con un velo caldo. */
    static void paintTrough (juce::Graphics& g, juce::Rectangle<float> r, bool vert)
    {
        g.setColour (juce::Colour (0xe6060509));
        g.fillRoundedRectangle (r.expanded (1.0f), 3.0f);
        g.setGradientFill (juce::ColourGradient (Palette::fireOrange.withAlpha (0.07f), vert ? 0.0f : r.getX(), vert ? r.getBottom() : 0.0f,
                                                 Palette::violet.withAlpha (0.05f), vert ? 0.0f : r.getRight(), vert ? r.getY() : 0.0f, false));
        g.fillRoundedRectangle (r, 2.0f);
        g.setColour (juce::Colours::white.withAlpha (0.06f));
        g.drawRoundedRectangle (r.expanded (1.0f), 3.0f, 1.0f);
    }

    void paintVertical (juce::Graphics& g)
    {
        auto r = getLocalBounds().toFloat();
        auto text = r.removeFromTop (16.0f);
        const float holdDb = juce::Decibels::gainToDecibels (hold, -60.0f);
        const bool clipping = holdDb >= 0.0f;
        if (clipping) { g.setColour (Palette::danger); g.fillRoundedRectangle (text.reduced (2.0f, 0.0f), 4.0f); }
        g.setColour (clipping ? juce::Colours::white : Palette::fireYellow);
        g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
        g.drawText (holdDb <= -60.0f ? juce::String ("-inf") : juce::String (holdDb, 1), text, juce::Justification::centred);

        auto bars = vBars();
        paintTrough (g, bars, true);
        auto barL = bars.removeFromLeft (bars.getWidth() * 0.5f).reduced (0.5f, 0.0f), barR = bars.reduced (0.5f, 0.0f);
        drawBarV (g, barL, levelL);
        drawBarV (g, barR, levelR);
        g.setColour (juce::Colours::white);
        for (auto [bar, e] : { std::pair { barL, energyL }, std::pair { barR, energyR } })
            if (e > 1.0e-7f) g.fillRect (juce::Rectangle<float> (bar.getX(), (float) rmsY (std::sqrt (e), bar) - 1.0f, bar.getWidth(), 2.0f));

        const float scale = g.getInternalContext().getPhysicalPixelScaleFactor();
        if (! scaleCache.isValid() || scaleCacheScale != scale)
        {
            scaleCacheScale = scale;
            scaleCache = juce::Image (juce::Image::ARGB, juce::jmax (1, juce::roundToInt ((float) getWidth() * scale)),
                                      juce::jmax (1, juce::roundToInt ((float) getHeight() * scale)), true);
            juce::Graphics sg (scaleCache);
            sg.addTransform (juce::AffineTransform::scale (scale));
            const float sx = vBars().getRight() + 1.0f;
            for (auto& t : ticks)
            {
                sg.setColour (t.colour);
                sg.drawHorizontalLine (t.x, sx, sx + 3.0f);
            }
            sg.setFont (juce::FontOptions (10.0f));
            for (auto& l : labels)
            {
                sg.setColour (l.colour);
                sg.drawText (l.text, l.area, juce::Justification::centredLeft, false);
            }
        }
        if (scale == 1.0f) g.drawImageAt (scaleCache, 0, 0);
        else g.drawImageTransformed (scaleCache, juce::AffineTransform::scale (1.0f / scale));
    }

    /** Come drawBar, dal basso verso l'alto. */
    void drawBarV (juce::Graphics& g, juce::Rectangle<float> rf, float level)
    {
        // barra continua (niente trattini): sfumatura giallo -> arancio -> rosso, bordo superiore luminoso
        const float litY = juce::jmax (rf.getY(), yFor (juce::Decibels::gainToDecibels (level, -60.0f), rf));
        if (litY >= rf.getBottom() - 0.25f) return;
        auto lit = rf.withTop (litY);
        juce::ColourGradient cg (Palette::fireYellow, 0.0f, rf.getBottom(), Palette::fireRed, 0.0f, rf.getY(), false);
        cg.addColour (0.7, Palette::fireOrange);
        g.setGradientFill (cg);
        g.fillRect (lit);
        g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.28f), lit.getX(), 0.0f, juce::Colours::white.withAlpha (0.0f), lit.getCentreX(), 0.0f, false));
        g.fillRect (lit);
        g.setColour (juce::Colour (0xfffff0c8));
        g.fillRect (lit.withHeight (1.5f));
    }

    float barsHeight() const { return juce::jmax (12.0f, (float) getHeight() - 13.0f); }   // il resto e' la scala
    static float xFor (float db, juce::Rectangle<float> r)
    {
        return r.getX() + juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 66.0f) * r.getWidth();
    }

    /** Area delle barre e della scala (senza il numero del picco a destra). */
    juce::Rectangle<float> barArea() const { return getLocalBounds().toFloat().withTrimmedRight (50.0f); }

    /** Segmenti accesi, con la stessa regola di drawBar (x < posizione del livello). */
    static int litCount (float level, juce::Rectangle<float> r)
    {
        const float litX = xFor (juce::Decibels::gainToDecibels (level, -60.0f), r);
        return juce::roundToInt ((juce::jmin (r.getRight(), litX) - r.getX()) * 2.0f);
    }

    static int rmsX (float rms, juce::Rectangle<float> r) { return juce::roundToInt (xFor (juce::Decibels::gainToDecibels (rms, -60.0f), r)); }

    struct Tick  { int x; juce::Colour colour; };
    struct Label { juce::String text; juce::Rectangle<float> area; juce::Colour colour; };
    std::vector<Tick> ticks;
    std::vector<Label> labels;

    juce::Image scaleCache;
    float scaleCacheScale = 0.0f;

    /** Segmenti da 3 px (passo 4) con il colore della loro posizione (giallo, arancio, rosso).
        Coordinate intere e colori precalcolati: riempimenti pieni, senza bordi sfumati da calcolare. */
    void drawBar (juce::Graphics& g, juce::Rectangle<float> rf, float level)
    {
        const float litX = juce::jmin (rf.getRight(), xFor (juce::Decibels::gainToDecibels (level, -60.0f), rf));
        if (litX <= rf.getX() + 0.25f) return;
        auto lit = rf.withRight (litX);
        juce::ColourGradient cg (Palette::fireYellow, rf.getX(), 0.0f, Palette::fireRed, rf.getRight(), 0.0f, false);
        cg.addColour (0.7, Palette::fireOrange);
        g.setGradientFill (cg);
        g.fillRect (lit);
        g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.28f), 0.0f, lit.getY(), juce::Colours::white.withAlpha (0.0f), 0.0f, lit.getCentreY(), false));
        g.fillRect (lit);
        g.setColour (juce::Colour (0xfffff0c8));
        g.fillRect (lit.withLeft (litX - 1.5f));
    }
    struct SegColour { juce::Colour lit, unlit; };
    std::vector<SegColour> segColours;

    float levelL = 0.0f, levelR = 0.0f, hold = 0.0f, energyL = 0.0f, energyR = 0.0f;
    int holdFrames = 0;
    // ultimo stato disegnato: campi separati (una chiave unica combinata poteva collidere)
    struct MeterKey
    {
        int litL = 0, litR = 0, rmsL = 0, rmsR = 0, hold = 0;
        bool clip = false;
        bool operator== (const MeterKey& o) const { return litL == o.litL && litR == o.litR && rmsL == o.rmsL && rmsR == o.rmsR && hold == o.hold && clip == o.clip; }
    };
    MeterKey lastKey;
    bool keyValid = false;
};

//==============================================================================
/** Barra di stato: CPU, latenza e controllo L/R come "pillole" con un punto colorato. */
class StatusPills : public juce::Component, public juce::SettableTooltipClient
{
public:
    struct Pill { juce::String text; juce::Colour dot; };

    void set (std::vector<Pill> p)
    {
        bool same = p.size() == pills.size();
        for (size_t i = 0; same && i < p.size(); ++i) same = p[i].text == pills[i].text && p[i].dot == pills[i].dot;
        if (same) return;
        pills = std::move (p);
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        const juce::Font f (juce::FontOptions (12.0f));
        g.setFont (f);
        float x = (float) getWidth();
        const float h = juce::jmin (22.0f, (float) getHeight()), y = ((float) getHeight() - h) * 0.5f;
        for (auto it = pills.rbegin(); it != pills.rend(); ++it)
        {
            const float w = juce::GlyphArrangement::getStringWidth (f, it->text) + 34.0f;
            x -= w;
            juce::Rectangle<float> r (x, y, w, h);
            g.setColour (juce::Colour (0xcc17141f));
            g.fillRoundedRectangle (r, 8.0f);
            g.setColour (juce::Colours::white.withAlpha (0.09f));
            g.drawRoundedRectangle (r.reduced (0.5f), 8.0f, 1.0f);
            const auto c = juce::Point<float> (r.getX() + 13.0f, r.getCentreY());
            g.setColour (it->dot.withAlpha (0.3f));
            g.fillEllipse (juce::Rectangle<float> (13.0f, 13.0f).withCentre (c));
            g.setColour (it->dot);
            g.fillEllipse (juce::Rectangle<float> (8.0f, 8.0f).withCentre (c));
            g.setColour (Palette::text);
            g.drawText (it->text, r.withTrimmedLeft (24.0f).withTrimmedRight (6.0f), juce::Justification::centredLeft, false);
            x -= 6.0f;
        }
    }

private:
    std::vector<Pill> pills;
};

//==============================================================================
class FxSlotButton : public juce::TextButton
{
public:
    std::function<void()> onLeftClick, onRightClick;
    /** Clic sul quadratino colorato a sinistra (accende/spegne l'effetto). */
    std::function<void()> onDotClick;
    static constexpr int dotZone = 24;
    bool overDot (int x) const { return onDotClick != nullptr && x < dotZone; }
    /** Trascinamento libero (riordino e spostamento su un'altra traccia), posizioni in coordinate dello schermo.
        Parte solo dopo 6 px: sotto quella soglia resta un clic. canDrag: false = niente trascinamento (bloccato). */
    std::function<bool()> canDrag;
    std::function<void (juce::Point<int>)> onDragStart, onDragMove, onDragEnd;

    void clicked (const juce::ModifierKeys& mods) override
    {
        if (dragging) return;   // era un trascinamento, non un clic
        if (! mods.isPopupMenu() && overDot (downX)) { onDotClick(); return; }
        if (mods.isPopupMenu()) { if (onRightClick) onRightClick(); }
        else if (onLeftClick)   onLeftClick();
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        dragging = false;
        downX = e.x;
        juce::TextButton::mouseDown (e);
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        juce::TextButton::mouseMove (e);
        const bool d = overDot (e.x);
        if (d != hoverDot)
        {
            hoverDot = d;
            getProperties().set ("bq.dotHover", d);
            setMouseCursor (d ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
            repaint();
        }
    }
    void mouseExit (const juce::MouseEvent& e) override
    {
        juce::TextButton::mouseExit (e);
        if (hoverDot) { hoverDot = false; getProperties().set ("bq.dotHover", false); setMouseCursor (juce::MouseCursor::NormalCursor); repaint(); }
    }
    juce::String getTooltip() override
    {
        return hoverDot ? juce::String ("Clic: accendi/spegni l'effetto (bypass)") : juce::TextButton::getTooltip();
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        juce::TextButton::mouseDrag (e);
        if (onDragMove == nullptr || e.mods.isPopupMenu()) return;
        if (! dragging)
        {
            if (e.getDistanceFromDragStart() < 6) return;
            if (canDrag != nullptr && ! canDrag()) return;
            dragging = true;
            setMouseCursor (juce::MouseCursor::DraggingHandCursor);
            updateMouseCursor();
            if (onDragStart) onDragStart (e.getScreenPosition());
        }
        onDragMove (e.getScreenPosition());
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        juce::TextButton::mouseUp (e);   // con dragging attivo clicked() non fa nulla
        const bool wasDragging = dragging;
        dragging = false;
        setMouseCursor (juce::MouseCursor::NormalCursor);
        if (wasDragging && onDragEnd) onDragEnd (e.getScreenPosition());
    }

private:
    bool dragging = false, hoverDot = false;
    int downX = 1000;
};

//==============================================================================
/** Una riga dell'elenco effetti (uno sotto l'altro): accensione, nome, rimozione. */
class FxSlotRow : public juce::Component
{
public:
    FxSlotRow()
    {
        // acceso/spento dal pallino colorato del nome; la X compare solo passandoci sopra
        for (auto* b : { (juce::Button*) &name, (juce::Button*) &remove }) addAndMakeVisible (b);
        addChildComponent (power);
        remove.setButtonText ("x");
        remove.setVisible (false);
        power.setClickingTogglesState (false);
        addMouseListener (this, true);
    }
    void mouseEnter (const juce::MouseEvent&) override { remove.setVisible (true); }
    void mouseExit (const juce::MouseEvent&) override { remove.setVisible (isMouseOver (true)); }
    void resized() override
    {
        auto r = getLocalBounds();
        name.setBounds (r);
        remove.setBounds (r.removeFromRight (22).reduced (1));
    }
    juce::TextButton power, remove;
    FxSlotButton name;
};

//==============================================================================
/** Elenco degli effetti di una traccia: scorre con la rotella quando non ci sta tutto (barra sottile a destra). */
class FxScrollList : public juce::Component
{
public:
    int scroll = 0, contentH = 0;
    std::function<void()> onScroll;
    FxScrollList() { setInterceptsMouseClicks (false, true); }
    bool canScroll() const { return contentH > getHeight(); }
    void scrollBy (int dy)
    {
        const int s = juce::jlimit (0, juce::jmax (0, contentH - getHeight()), scroll + dy);
        if (s != scroll) { scroll = s; if (onScroll) onScroll(); repaint(); }
    }
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
    {
        if (! canScroll() || std::abs (w.deltaY) < 1.0e-4f) { Component::mouseWheelMove (e, w); return; }   // niente da scorrere: passa oltre
        scrollBy (juce::roundToInt (-w.deltaY * 120.0f));
    }
    void paintOverChildren (juce::Graphics& g) override
    {
        if (! canScroll()) return;
        // barra di scorrimento sottile e sfumature ai bordi: si capisce che c'e' altro sopra o sotto
        const float h = (float) getHeight(), frac = h / (float) contentH;
        const float th = juce::jmax (16.0f, h * frac), ty = (h - th) * (float) scroll / (float) juce::jmax (1, contentH - getHeight());
        g.setColour (juce::Colours::white.withAlpha (0.06f));
        g.fillRoundedRectangle (juce::Rectangle<float> ((float) getWidth() - 3.0f, 0.0f, 3.0f, h), 1.5f);
        g.setGradientFill (juce::ColourGradient (Palette::fireOrange, 0.0f, ty, Palette::violet, 0.0f, ty + th, false));
        g.fillRoundedRectangle (juce::Rectangle<float> ((float) getWidth() - 3.0f, ty, 3.0f, th), 1.5f);
        if (scroll > 0)
        {
            g.setGradientFill (juce::ColourGradient (Palette::fireOrange.withAlpha (0.35f), 0.0f, 0.0f, Palette::fireOrange.withAlpha (0.0f), 0.0f, 8.0f, false));
            g.fillRect (0.0f, 0.0f, (float) getWidth() - 4.0f, 8.0f);
        }
        if (scroll < contentH - getHeight())
        {
            g.setGradientFill (juce::ColourGradient (Palette::violet.withAlpha (0.0f), 0.0f, h - 8.0f, Palette::violet.withAlpha (0.4f), 0.0f, h, false));
            g.fillRect (0.0f, h - 8.0f, (float) getWidth() - 4.0f, 8.0f);
        }
    }
};

//==============================================================================
class TrackRow : public juce::Component
{
public:
    TrackRow (MainComponent& ownerIn, Track& trackIn);

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void paintOverChildren (juce::Graphics&) override;
    void setSilenced (bool);
    void toggleMute()  { muteButton.triggerClick(); }
    void toggleSolo()  { if (! track.isMaster) soloButton.triggerClick(); }
    void openAddFx();
    /** Rilegge volume, pan, mute, solo, mono e nome dalla traccia (dopo Annulla/Ripeti), senza ricostruire la riga. */
    void refreshControls();

    void refreshRouting();
    void rebuildFx();
    void layoutFx();          // posiziona gli effetti nell'elenco scorrevole
    FxScrollList fxList;
    void applyLock();
    /** Trascinamento di un effetto: posizione d'inserimento (0..numero di effetti) per il punto p (coordinate
        della riga), calcolata dalle righe reali dell'elenco. line = linea d'inserimento; header = intestazione
        "Effetti" da evidenziare (elenco chiuso o vuoto: si inserisce in fondo). */
    int dropTargetAt (juce::Point<int> p, juce::Rectangle<int>& line, juce::Rectangle<int>& header) const;
    /** Larghezza di una colonna (traccia o master); "colonne strette" la riduce. */
    static inline bool narrowStrips = false;
    static int stripWidth() { return narrowStrips ? 112 : 156; }
    void updateMeter()
    {
        const float l = track.peakL.exchange (0.0f);
        const float r = track.peakR.exchange (0.0f);
        const int ns = track.energySamples.exchange (0);
        const float eL = track.energyL.exchange (0.0f), eR = track.energyR.exchange (0.0f);
        dbMeter.setLevels (l, r, ns > 0 ? eL / (float) ns : -1.0f, ns > 0 ? eR / (float) ns : -1.0f);
        if (track.asleep.load() != shownAsleep) { shownAsleep = ! shownAsleep; repaint(); }
    }

    Track& track;

private:
    void showTrackMenu();
    void refreshPresets();
    void updateTitles();   // titoli di accessibilita' dei controlli (contengono il nome della traccia)

    MainComponent& owner;
    juce::ComboBox presetBox;
    int presetActiveId = 0;
    juce::Label nameLabel;
    juce::ComboBox inBox, outBox;
    std::vector<Route> inOptions, outOptions;
    juce::TextButton muteButton { "M" }, soloButton { "S" }, monoButton { "MONO" }, removeButton;
    juce::Slider fader, panKnob;
    DbMeter dbMeter;
    juce::OwnedArray<FxSlotRow> fxRows;
    juce::OwnedArray<FxSlotButton> chips;   // effetti come chip quando l'elenco e' chiuso
    FxSlotButton moreChip;                  // "+N" quando non ci stanno tutti
    juce::TextButton fxToggle, addFxButton { "+ FX" };
    juce::Rectangle<int> inCaption, outCaption, panCaption;
    bool silenced = false, shownAsleep = false;
    /** Clic in qualsiasi punto della riga (anche sui controlli): la traccia diventa quella selezionata. */
    struct SelectOnClick : juce::MouseListener
    {
        explicit SelectOnClick (TrackRow& r) : row (r) {}
        void mouseDown (const juce::MouseEvent&) override;
        TrackRow& row;
    } selector { *this };
};

//==============================================================================
/** Trascinamento di un effetto: copia semitrasparente del nome sotto il mouse e linea d'inserimento
    (o intestazione "Effetti" evidenziata). Sta sopra tutto, non riceve clic ed e' invisibile a riposo. */
class FxDragOverlay : public juce::Component, private juce::Timer
{
public:
    FxDragOverlay()
    {
        setInterceptsMouseClicks (false, false);
        setAccessible (false);
    }

    /** Circa 30 volte al secondo durante il trascinamento (Esc, scorrimento ai bordi). */
    std::function<void()> onTick;

    void start (const juce::String& text)
    {
        label = text;
        mouse = {};
        line = header = {};
        hasTarget = false;
        setVisible (true);
        toFront (false);
        startTimerHz (30);
    }

    void stop()
    {
        stopTimer();
        setVisible (false);
        line = header = {};
        hasTarget = false;
    }

    /** Coordinate di questo componente. */
    void update (juce::Point<int> mouseIn, juce::Rectangle<int> lineIn, juce::Rectangle<int> headerIn, bool target)
    {
        const auto before = dirtyArea();
        mouse = mouseIn;
        line = lineIn;
        header = headerIn;
        hasTarget = target;
        repaint (before);
        repaint (dirtyArea());
    }

    void paint (juce::Graphics& g) override
    {
        if (! header.isEmpty())
        {
            g.setColour (Palette::text.withAlpha (0.12f));
            g.fillRect (header);
            g.setColour (Palette::text);
            g.drawRect (header, 2);
        }
        if (! line.isEmpty())
        {
            g.setColour (Palette::text);
            g.fillRect (line);
            // tacche alle estremita': la linea si vede anche sopra un effetto chiaro
            g.fillRect (line.withWidth (2).expanded (0, 2));
            g.fillRect (line.withLeft (line.getRight() - 2).expanded (0, 2));
        }
        const auto gb = ghostBounds().toFloat();
        const float a = hasTarget ? 0.85f : 0.5f;
        g.setColour (Palette::panelLight.withAlpha (a));
        g.fillRect (gb);
        g.setColour (Palette::text.withAlpha (a * 0.7f));
        g.drawRect (gb, 1.0f);
        g.setColour (Palette::text.withAlpha (a));
        g.setFont (font());
        g.drawText (label, gb.reduced (8.0f, 0.0f), juce::Justification::centredLeft, true);
    }

private:
    void timerCallback() override { if (onTick) onTick(); }
    static juce::Font font() { return juce::Font (juce::FontOptions (12.0f)); }
    juce::Rectangle<int> ghostBounds() const
    {
        const int w = juce::jmin (240, (int) juce::GlyphArrangement::getStringWidth (font(), label) + 18);
        return { mouse.x + 14, mouse.y - 10, w, 20 };   // a destra del cursore, che resta visibile
    }
    juce::Rectangle<int> dirtyArea() const
    {
        auto r = ghostBounds();
        if (! line.isEmpty())   r = r.getUnion (line.expanded (1, 3));
        if (! header.isEmpty()) r = r.getUnion (header.expanded (2));
        return r.expanded (2);
    }

    juce::String label;
    juce::Point<int> mouse;
    juce::Rectangle<int> line, header;
    bool hasTarget = false;
};

//==============================================================================
class PluginWindow : public juce::DocumentWindow
{
public:
    PluginWindow (PluginSlot& s, const juce::String& title, std::function<void (PluginWindow*)> onCloseIn)
        : DocumentWindow (title, Palette::panel, DocumentWindow::closeButton | DocumentWindow::minimiseButton),
          slot (s), onClose (std::move (onCloseIn))
    {
        setUsingNativeTitleBar (true);

        juce::AudioProcessorEditor* ed = nullptr;
        if (s.instance->hasEditor())
            ed = s.instance->createEditorAndMakeActive();
        if (ed == nullptr)
            ed = new juce::GenericAudioProcessorEditor (*s.instance);

        if (dynamic_cast<AuditionFx::EffectBase*> (s.instance.get()) != nullptr)
        {
            // effetti integrati: finestra ridimensionabile, tutto scala in proporzione
            const int w = ed->getWidth(), h = ed->getHeight();
            setContentOwned (new ScaledContent (ed, w, h, ScaledContent::Mode::fit), true);
            setResizable (true, true);
            getConstrainer()->setFixedAspectRatio ((double) w / (double) h);
            setResizeLimits (w / 2, h / 2, w * 3, h * 3);
        }
        else
        {
            setContentOwned (ed, true);
            setResizable (ed->isResizable(), false);
        }
        setTopLeftPosition (juce::Random::getSystemRandom().nextInt (200) + 120,
                            juce::Random::getSystemRandom().nextInt (150) + 120);
        setVisible (true);
        DarkTitleBar::apply (*this);
    }

    ~PluginWindow() override
    {
        // come fanno gli host: si avvisa il plugin prima di distruggere il suo editor, cosi' alla prossima apertura ne crea uno nuovo
        if (slot.instance != nullptr)
            if (auto* ed = slot.instance->getActiveEditor()) slot.instance->editorBeingDeleted (ed);
        clearContentComponent();
    }

    void closeButtonPressed() override { onClose (this); }

    PluginSlot& slot;

private:
    std::function<void (PluginWindow*)> onClose;
};

//==============================================================================
class PluginManagerPanel : public juce::Component, private juce::Timer
{
public:
    PluginManagerPanel (juce::AudioPluginFormatManager& fmIn, juce::KnownPluginList& list,
                        const juce::File& deadMansPedal, juce::PropertiesFile* propsIn)
        : fm (fmIn), props (propsIn), listComponent (fmIn, list, deadMansPedal, propsIn, true)
    {
        using namespace juce;
        title.setText ("Cartelle da cui leggere i plugin", dontSendNotification);
        title.setFont (FontOptions (16.0f, Font::bold));
        title.setColour (Label::textColourId, Palette::fireYellow);
        addAndMakeVisible (title);

        for (auto* f : fm.getFormats())
        {
            if (f->getName() != "VST3" && f->getName() != "VST") continue;
            auto* e = entries.add (new Entry());
            e->format = f;
            e->label.setText (f->getName() == "VST3" ? "VST3" : "VST2 (.dll)", dontSendNotification);
            e->label.setFont (FontOptions (14.0f, Font::bold));
            e->label.setColour (Label::textColourId, Palette::text);
            e->paths = std::make_unique<FileSearchPathListComponent>();
            e->paths->setPath (props != nullptr ? PluginListComponent::getLastSearchPath (*props, *f) : f->getDefaultLocationsToSearch());
            e->paths->setTooltip ("Aggiungi (+), togli (-) o riordina le cartelle. Le sottocartelle vengono lette automaticamente.");
            e->lastSaved = e->paths->getPath().toString();
            e->scan.setButtonText ("Scansiona " + e->label.getText());
            e->scan.setColour (TextButton::textColourOffId, Palette::accent);
            e->scan.onClick = [this, e]
            {
                save();
                // scansione gia' in corso: si accoda come "Scansiona tutto" (una alla volta)
                if (listComponent.isScanning() || ! queue.isEmpty()) queue.addIfNotAlreadyThere (e);
                else scan (*e);
            };
            e->reset.setButtonText ("Predefinite");
            e->reset.setTooltip ("Ripristina le cartelle standard di Windows per questo formato");
            e->reset.onClick = [e] { e->paths->setPath (e->format->getDefaultLocationsToSearch()); };
            addAndMakeVisible (e->label);
            addAndMakeVisible (*e->paths);
            addAndMakeVisible (e->scan);
            addAndMakeVisible (e->reset);
        }
        scanAll.setColour (TextButton::buttonColourId, Palette::fireRed.darker (0.3f));
        scanAll.onClick = [this] { save(); queue.clear(); for (auto* e : entries) queue.add (e); };   // uno alla volta
        addAndMakeVisible (scanAll);

        info.setText ("Le cartelle vengono salvate da sole. Se un plugin manda in crash la scansione, "
                      "al riavvio viene messo nella lista nera automaticamente.", dontSendNotification);
        info.setColour (Label::textColourId, Palette::textDim);
        info.setFont (FontOptions (13.0f));
        addAndMakeVisible (info);
        addAndMakeVisible (listComponent);
        startTimerHz (4);
        setSize (900, 680);
    }

    ~PluginManagerPanel() override { save(); }

    void resized() override
    {
        auto r = getLocalBounds().reduced (10);
        auto head = r.removeFromTop (26);
        scanAll.setBounds (head.removeFromRight (170));
        title.setBounds (head);
        r.removeFromTop (4);
        auto folders = r.removeFromTop (190);
        const int w = entries.isEmpty() ? folders.getWidth() : (folders.getWidth() - 10 * (entries.size() - 1)) / entries.size();
        for (auto* e : entries)
        {
            auto c = folders.removeFromLeft (w);
            folders.removeFromLeft (10);
            auto top = c.removeFromTop (26);
            e->reset.setBounds (top.removeFromRight (100));
            top.removeFromRight (6);
            e->scan.setBounds (top.removeFromRight (140));
            e->label.setBounds (top);
            c.removeFromTop (4);
            e->paths->setBounds (c);
        }
        r.removeFromTop (6);
        info.setBounds (r.removeFromTop (22));
        r.removeFromTop (4);
        listComponent.setBounds (r);
    }

private:
    struct Entry
    {
        juce::AudioPluginFormat* format = nullptr;
        juce::Label label;
        std::unique_ptr<juce::FileSearchPathListComponent> paths;
        juce::TextButton scan, reset;
        juce::String lastSaved;
    };

    void timerCallback() override
    {
        save();
        if (! queue.isEmpty() && ! listComponent.isScanning())
            scan (*queue.removeAndReturn (0));
    }

    void save()
    {
        if (props == nullptr) return;
        for (auto* e : entries)
        {
            const auto now = e->paths->getPath().toString();
            if (now != e->lastSaved)
            {
                juce::PluginListComponent::setLastSearchPath (*props, *e->format, e->paths->getPath());
                props->saveIfNeeded();
                e->lastSaved = now;
            }
        }
    }

    void scan (Entry& e)
    {
        // scansiona direttamente le cartelle scelte (senza ulteriori finestre di conferma)
        auto files = e.format->searchPathsForPlugins (e.paths->getPath(), true, false);
        if (files.isEmpty())
        {
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Plugin",
                "Nessun plugin " + e.label.getText() + " trovato nelle cartelle indicate.");
            return;
        }
        listComponent.scanFor (*e.format, files);
    }

    juce::AudioPluginFormatManager& fm;
    juce::PropertiesFile* props;
    juce::PluginListComponent listComponent;
    juce::OwnedArray<Entry> entries;
    juce::Array<Entry*> queue;
    juce::TextButton scanAll { "Scansiona tutto" };
    juce::Label title, info;
};

//==============================================================================
class SimpleWindow : public juce::DocumentWindow
{
public:
    SimpleWindow (const juce::String& title, juce::Component* content, std::function<void()> onCloseIn)
        : DocumentWindow (title, Palette::panel, DocumentWindow::closeButton), onClose (std::move (onCloseIn))
    {
        setUsingNativeTitleBar (true);
        const int w = content->getWidth() > 0 ? content->getWidth() : 600, h = content->getHeight() > 0 ? content->getHeight() : 400;
        setContentOwned (new ScaledContent (content, w, h, ScaledContent::Mode::fill), true);
        setResizable (true, false);
        setResizeLimits (w / 3, h / 3, 10000, 10000);
        centreWithSize (w, h);
        setVisible (true);
        DarkTitleBar::apply (*this);
    }

    void closeButtonPressed() override { if (onClose) onClose(); }

private:
    std::function<void()> onClose;
};

//==============================================================================

//==============================================================================
/** Strato sopra tutta l'app (non prende i clic): scintille e onde d'urto quando si clicca o si trascina,
    animazione d'apertura (dissolvenza dal nero e lama di luce). Lavora a 60 fps solo mentre c'e' qualcosa da animare. */
class SparkOverlay : public juce::Component, private juce::Timer
{
public:
    SparkOverlay() { setInterceptsMouseClicks (false, false); setAlwaysOnTop (true); }

    void startIntro() { introT = 0.0f; introOn = true; wake(); }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (! isShowing()) return;
        const auto p = e.getEventRelativeTo (this).position;
        const bool big = dynamic_cast<juce::Button*> (e.eventComponent) != nullptr || dynamic_cast<juce::Slider*> (e.eventComponent) != nullptr
                         || dynamic_cast<juce::ComboBox*> (e.eventComponent) != nullptr;
        burst (p, big ? 16 : 6, big ? 150.0f : 90.0f);
        rings.push_back ({ p, 0.0f, big ? 0.45f : 0.3f, big ? 34.0f : 20.0f });
        wake();
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (! isShowing() || dynamic_cast<juce::Slider*> (e.eventComponent) == nullptr) return;
        const double now = juce::Time::getMillisecondCounterHiRes();
        if (now - lastDrag < 35.0) return;
        lastDrag = now;
        burst (e.getEventRelativeTo (this).position, 3, 70.0f);
        wake();
    }

    void paint (juce::Graphics& g) override
    {
        for (auto& r : rings)
        {
            const float u = r.t / r.life, rad = 4.0f + r.maxR * (1.0f - (1.0f - u) * (1.0f - u));
            g.setColour (Palette::fireYellow.withAlpha (0.7f * (1.0f - u)));
            g.drawEllipse (juce::Rectangle<float> (rad * 2.0f, rad * 2.0f).withCentre (r.p), 2.0f * (1.0f - u) + 0.6f);
        }
        for (auto& s : sparks)
        {
            const float u = s.t / s.life, a = 1.0f - u;
            const auto tail = s.p - s.v * 0.035f;
            g.setColour (Palette::fireOrange.withAlpha (0.55f * a));
            g.drawLine ({ tail, s.p }, 2.2f * a + 0.4f);
            g.setColour (Palette::fireYellow.withAlpha (0.25f * a));
            g.fillEllipse (juce::Rectangle<float> (7.0f, 7.0f).withCentre (s.p));
            g.setColour (juce::Colour (0xfffff2c8).withAlpha (a));
            g.fillEllipse (juce::Rectangle<float> (2.4f, 2.4f).withCentre (s.p));
        }
        if (introOn)
        {
            const auto b = getLocalBounds().toFloat();
            // dissolvenza dal nero nei primi 0,5 s
            if (introT < 0.5f) { g.setColour (juce::Colours::black.withAlpha (1.0f - introT / 0.5f)); g.fillRect (b); }
            // lama di luce diagonale che attraversa tutto
            const float u = juce::jlimit (0.0f, 1.0f, (introT - 0.15f) / 1.0f);
            if (u > 0.0f && u < 1.0f)
            {
                const float x = -b.getWidth() * 0.3f + u * b.getWidth() * 1.6f, w = b.getWidth() * 0.18f;
                juce::ColourGradient lg (juce::Colours::transparentWhite, x - w, 0.0f, juce::Colours::transparentWhite, x + w, 0.0f, false);
                lg.addColour (0.5, juce::Colour (0xffffd9a0).withAlpha (0.16f * std::sin (u * juce::MathConstants<float>::pi)));
                g.setGradientFill (lg);
                juce::Path p;
                p.addQuadrilateral (x - w, 0.0f, x + w, 0.0f, x + w - b.getHeight() * 0.35f, b.getHeight(), x - w - b.getHeight() * 0.35f, b.getHeight());
                g.fillPath (p);
            }
        }
    }

private:
    struct Spark { juce::Point<float> p, v; float t, life; };
    struct Ring { juce::Point<float> p; float t, life, maxR; };
    std::vector<Spark> sparks;
    std::vector<Ring> rings;
    juce::Random rng;
    double lastT = 0.0, lastDrag = 0.0;
    float introT = 0.0f;
    bool introOn = false;

    void burst (juce::Point<float> p, int n, float speed)
    {
        for (int i = 0; i < n && sparks.size() < 300; ++i)
        {
            const float a = rng.nextFloat() * juce::MathConstants<float>::twoPi, sp = speed * (0.4f + 0.8f * rng.nextFloat());
            sparks.push_back ({ p, { std::cos (a) * sp, std::sin (a) * sp - 40.0f }, 0.0f, 0.35f + 0.35f * rng.nextFloat() });
        }
    }
    void wake() { if (! isTimerRunning()) { lastT = juce::Time::getMillisecondCounterHiRes(); startTimerHz (60); } }
    void timerCallback() override
    {
        const double now = juce::Time::getMillisecondCounterHiRes();
        const float dt = (float) juce::jmin (0.05, (now - lastT) * 0.001);
        lastT = now;
        for (auto& s : sparks) { s.t += dt; s.p += s.v * dt; s.v.y += 260.0f * dt; s.v *= 0.97f; }
        for (auto& r : rings) r.t += dt;
        sparks.erase (std::remove_if (sparks.begin(), sparks.end(), [] (const Spark& s) { return s.t >= s.life; }), sparks.end());
        rings.erase (std::remove_if (rings.begin(), rings.end(), [] (const Ring& r) { return r.t >= r.life; }), rings.end());
        if (introOn) { introT += dt; if (introT > 1.3f) introOn = false; }
        repaint();
        if (sparks.empty() && rings.empty() && ! introOn) stopTimer();
    }
};


//==============================================================================
/** Analizzatore al centro: spettro (barre luminose + curva media), curva morbida o forma d'onda della traccia scelta. */
class SpectrumView : public juce::Component, public juce::SettableTooltipClient
{
public:
    static constexpr int fftOrder = 12, fftSize = 1 << fftOrder, numPoints = 220;
    std::function<void (juce::Rectangle<int> screenArea)> onSourceMenu;
    juce::String sourceName { "Master" };
    int mode = 1;   // 0 = onda, 1 = spettro, 2 = curva

    SpectrumView()
    {
        spec.assign (numPoints, -100.0f);
        slow.assign (numPoints, -100.0f);
        setTooltip ("Analizzatore: di base la traccia 1, si cambia dal menu in alto a sinistra");
    }

    void pushFrame (const float* samples, double sr)
    {
        sampleRate = sr > 0.0 ? sr : 48000.0;
        std::fill (fftData.begin(), fftData.end(), 0.0f);
        std::copy (samples, samples + fftSize, fftData.begin());
        // onda: ultimi 2048 campioni, agganciati a uno zero in salita (l'onda resta ferma)
        int start = fftSize - 2048 - 1;
        for (int i = fftSize - 1200; i > fftSize - 2048; --i)
            if (samples[i - 1] < 0.0f && samples[i] >= 0.0f) { start = i - 1024; break; }
        start = juce::jlimit (0, fftSize - 1024, start);
        for (int i = 0; i < 1024; ++i) wave[(size_t) i] = samples[start + i];

        window.multiplyWithWindowingTable (fftData.data(), (size_t) fftSize);
        fft.performFrequencyOnlyForwardTransform (fftData.data(), true);
        // potenza per bin (con inclinazione +3 dB/ottava: voce e musica appaiono "piatte" come negli analizzatori da studio)
        const float norm = 4.0f / (float) fftSize;
        const int half = fftSize / 2;
        if (tiltRate != sampleRate)   // tabella dell'inclinazione: ricalcolata solo se cambia la frequenza di campionamento
        {
            tiltRate = sampleRate;
            for (int k = 1; k < half; ++k)
                tilt[(size_t) k] = std::pow (10.0f, 0.3f * std::log2 ((float) k * (float) sampleRate / (float) fftSize / 1000.0f));   // +3 dB per ottava
        }
        for (int k = 1; k < half; ++k)
        {
            const float m = fftData[(size_t) k] * norm;
            power[(size_t) k] = m * m * tilt[(size_t) k];
        }
        power[0] = power[1];
        // media su una banda in frazioni d'ottava; sotto i due bin si interpola tra i bin vicini (niente gradini nei bassi)
        auto bandDb = [&] (float hz, float octaves)
        {
            const float binHz = (float) sampleRate / (float) fftSize;
            const float lo = hz * std::pow (2.0f, -octaves * 0.5f) / binHz, hi = hz * std::pow (2.0f, octaves * 0.5f) / binHz;
            float p = 0.0f;
            if (hi - lo < 2.0f)
            {
                const float x = juce::jlimit (1.0f, (float) half - 2.0f, hz / binHz);
                const int k = (int) x; const float t = x - (float) k;
                p = power[(size_t) k] * (1.0f - t) + power[(size_t) k + 1] * t;
            }
            else
            {
                const int k0 = juce::jlimit (1, half - 1, (int) std::ceil (lo)), k1 = juce::jlimit (k0, half - 1, (int) std::floor (hi));
                for (int k = k0; k <= k1; ++k) p += power[(size_t) k];
                p /= (float) (k1 - k0 + 1);
            }
            return juce::jmax (-110.0f, 10.0f * std::log10 (p + 1.0e-14f));
        };
        // coefficienti tarati a 60 fotogrammi/s, corretti col tempo reale trascorso (stessa velocita' anche se un fotogramma salta)
        const double nowMs = juce::Time::getMillisecondCounterHiRes();
        const float frames = lastFrameMs > 0.0 ? (float) juce::jlimit (0.25, 6.0, (nowMs - lastFrameMs) * 0.06) : 1.0f;
        lastFrameMs = nowMs;
        const float kUp = 1.0f - std::pow (1.0f - 0.33f, frames), kDown = 1.0f - std::pow (1.0f - 0.083f, frames);
        const float kSlow = 1.0f - std::pow (1.0f - 0.036f, frames);
        for (int i = 0; i < numPoints; ++i)
        {
            const float hz = freqAt ((float) i);
            const float fastT = bandDb (hz, 1.0f / 6.0f), slowT = bandDb (hz, 1.0f);
            auto& s = spec[(size_t) i];
            s += (fastT - s) * (fastT > s ? kUp : kDown);         // sale svelto, scende morbido
            auto& w = slow[(size_t) i];
            w += (slowT - w) * (w < -105.0f ? 1.0f : kSlow);       // media lenta (curva arancio)
        }
        repaint();
    }

    void paint (juce::Graphics& g) override;
    void mouseUp (const juce::MouseEvent& e) override
    {
        for (int k = 0; k < 3; ++k)
            if (modeRect (k).contains (e.position)) { mode = k; repaint(); return; }
        if (sourceRect.contains (e.position) && onSourceMenu)
            onSourceMenu (localAreaToGlobal (sourceRect.toNearestInt()));
    }
    void mouseMove (const juce::MouseEvent& e) override
    {
        const bool over = sourceRect.contains (e.position) || modeRect (0).contains (e.position) || modeRect (1).contains (e.position) || modeRect (2).contains (e.position);
        setMouseCursor (over ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
        hover = e.position;
        repaint (getLocalBounds().removeFromTop (48));
    }
    void mouseExit (const juce::MouseEvent&) override { hover = { -1.0f, -1.0f }; repaint (getLocalBounds().removeFromTop (48)); }

private:
    juce::dsp::FFT fft { fftOrder };
    juce::dsp::WindowingFunction<float> window { (size_t) fftSize, juce::dsp::WindowingFunction<float>::hann };
    std::array<float, fftSize * 2> fftData {};
    std::array<float, 1024> wave {};
    std::vector<float> spec, slow;
    std::array<float, fftSize / 2> power {};
    std::array<float, fftSize / 2> tilt {};   // +3 dB/ottava per bin (dipende solo dalla frequenza di campionamento)
    double tiltRate = 0.0, lastFrameMs = 0.0;
    double sampleRate = 48000.0;
    juce::Rectangle<float> sourceRect;
    juce::Point<float> hover { -1.0f, -1.0f };

    static float freqAt (float i) { return 20.0f * std::pow (1000.0f, i / (float) (numPoints - 1)); }   // 20 Hz .. 20 kHz
    juce::Rectangle<float> modeRect (int k) const
    {
        return { (float) getWidth() - 18.0f - (float) (3 - k) * 50.0f, 16.0f, 44.0f, 30.0f };
    }
};

//==============================================================================
class MainComponent;
/** Riquadro di un effetto nella catena in basso: nome, accensione e un disegno che ricorda cosa fa. */
class FxCard : public juce::Component, public juce::SettableTooltipClient
{
public:
    juce::String name;
    bool bypassed = false;
    int kind = 0;
    std::function<void()> onOpen, onPower, onMenu;
    void paint (juce::Graphics& g) override;
    void mouseUp (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu()) { if (onMenu) onMenu(); return; }
        if (! e.mouseWasClicked()) return;
        if (powerRect().contains (e.position)) { if (onPower) onPower(); }
        else if (onOpen) onOpen();
    }
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override  { repaint(); }
    juce::Rectangle<float> powerRect() const { return { (float) getWidth() - 36.0f, 8.0f, 28.0f, 28.0f }; }
    static int kindFor (const juce::String& n);
};

/** Catena effetti della traccia selezionata, in orizzontale sotto le tracce. */
class ChainStrip : public juce::Component
{
public:
    explicit ChainStrip (MainComponent& o);
    void refresh (Track* t);              // ricostruisce solo se la catena e' cambiata
    void resized() override;
    void paint (juce::Graphics& g) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override
    {
        scrollX = juce::jlimit (0, juce::jmax (0, contentW - cardsArea.getWidth()), scrollX - juce::roundToInt ((w.deltaY + w.deltaX) * 200.0f));
        resized();
    }
private:
    MainComponent& owner;
    Track* track = nullptr;
    juce::String signature;
    juce::TextButton chainButton { "Catena effetti" }, addCard { "Aggiungi effetto" };
    juce::OwnedArray<FxCard> cards;
    juce::Rectangle<int> cardsArea;
    int scrollX = 0, contentW = 0;
};

class MainComponent : public juce::Component,
                      public juce::FileDragAndDropTarget,
                      private juce::ChangeListener,
                      private juce::Timer
{
public:
    MainComponent();
    ~MainComponent() override;

    /** Anteprima per gli autotest grafici: niente scheda audio, impostazioni separate, nessun salvataggio,
        progetto dimostrativo. Va impostata prima di creare il componente. */
    static inline bool previewMode = false;
    void refreshMetersNow() { timerCallback(); }
    juce::String testProgressiveLoad (const juce::File& tmp);
    juce::Component* rowForIndex (int i) { return juce::isPositiveAndBelow (i, rows.size()) ? rows[i] : nullptr; }

    void paint (juce::Graphics&) override;
    void resized() override;
    void showProjectMenu (juce::Point<int> screenPos);
    // usati dalla catena effetti in basso
    bool hasTrack (const Track* t) { return t != nullptr && (t == &engine.getMaster() || trackExists (t)); }
    void refreshTrackFx (Track& t);
    void showSourceMenu (juce::Rectangle<int> screenArea);
    SpectrumView spectrum;
    std::unique_ptr<ChainStrip> chainStrip;
    juce::Rectangle<int> chainArea;
    int analysisTick = 0;
    int lastTapUid = -2, tapFresh = 0, tapStall = 0;   // analizzatore: sorgente e campioni nuovi arrivati dalla presa
    uint32_t lastTapWrite = 0;
    Track* analysisSource = nullptr;   // traccia dell'analizzatore (scelta dal suo menu; di base la traccia 1, mai il master)
    double demoPhase = 0.0;
    void updateAnalysis();
    SparkOverlay sparkLayer;   // scintille ai clic e animazione d'apertura (sopra tutto, non prende i clic)

    // usati dalle TrackRow
    AudioEngine& getEngine()  { return engine; }
    juce::AudioDeviceManager::AudioDeviceSetup getDeviceSetup() const { return deviceManager.getAudioDeviceSetup(); }
    enum class RouteKind { input, trackOutput, masterOutput };
    std::vector<Route> fillRouteBox (juce::ComboBox&, RouteKind);
    juce::Array<juce::AudioIODeviceType*> auxDeviceTypes();
    juce::Array<juce::AudioIODeviceType*> findTypesFor (const juce::String& name, bool input);
    juce::Array<juce::AudioIODeviceType*> scannedTypes;
    void setRoute (Track&, bool input, const Route&);
    void showChainPresetMenu (Track&, juce::Component& target);
    // preset delle tracce: libreria comune (una cartella di .bmfx) che ogni traccia vede in ogni progetto
    enum PresetAction { presetImport = 10001, presetSaveNew, presetUpdate, presetRename, presetRemove, presetOpenFolder };
    /** presetName: nome del preset scelto nel menu (si risolve per nome, non per posizione). */
    void handlePresetAction (Track&, int action, const juce::String& presetName = {});
    void switchTrackPreset (Track&, const juce::File&);
    void importTrackPresets (Track&);
    juce::File getPresetFolder() const;
    juce::Array<juce::File> getLibraryPresets() const;
    juce::File presetFile (const juce::String& name) const;
    juce::String storePreset (const juce::String& wantedName, const juce::XmlElement& chain);
    void migrateLegacyPresets();
    void showPresetMenu();
    void showAddPluginMenu (Track&, juce::Component& target);
    void showSlotMenu (Track&, PluginSlot&, juce::Component& target);
    void removeSlot (Track&, PluginSlot*);
    void importApoInto (Track&);
    void importApoFile (Track&, const juce::File&, bool replaceExisting);
    void showApoPanel();
    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int x, int y) override;
    void openPluginWindow (PluginSlot&, const juce::String& trackName);
    void showLatencyPanel();
    void checkCrashedPlugins();
    bool logoTextVisible = true;
    int currentXRuns();
    /** Registrazione di diagnosi di una traccia (menu della traccia): 20 s, poi i file vanno sul Desktop. */
    void startDiagnosis (Track& t);
    void saveDiagnosisIfReady();
    String diagTrackName;
    int diagXRuns = 0, diagOverloads = 0;
    uint32 diagStartMs = 0;
    PluginSlot* worstSlotForPanel = nullptr;
    const void* worstInstanceForPanel = nullptr;
    juce::String worstTrackForPanel;
    int lastXRunsSeen = 0;
    int xrunBase = 0;                   // interruzioni del driver al momento di "Azzera contatori"
    juce::uint32 lastXRunMs = 0;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void removeTrack (Track&);
    void removeTrackNow (Track&);
    void removeTrackImmediately (Track*);
    void movePluginTo (Track&, PluginSlot*, int newIndex);
    /** Sposta un effetto su un'altra traccia (o sul master) alla posizione indicata, con Annulla/Ripeti. */
    void movePluginToTrack (Track& from, PluginSlot*, Track& to, int index);
    // trascinamento degli effetti (dalle righe dell'elenco o dai chip), posizioni in coordinate dello schermo
    void beginFxDrag (Track&, PluginSlot&, juce::Component& source, juce::Point<int> screenPos);
    void updateFxDrag (juce::Point<int> screenPos);
    void endFxDrag (juce::Point<int> screenPos);
    void cancelFxDrag();
    void markDirty();
    void undoLast();
    /** Elenco dei preset per le righe: durante una ricostruzione di tutte le righe la cartella si legge una volta sola. */
    juce::Array<juce::File> presetsForRows() const { return presetCacheActive ? presetCache : getLibraryPresets(); }
    void selectTrack (Track*);
    bool isSelected (const Track* t) const { return t != nullptr && t == selectedTrack; }
    bool handleShortcut (const juce::KeyPress&);
    void moveTrack (Track&, int delta);
    void addTrack();
    void showPluginManager();
    void showAudioSettings();

    /** Salva la sessione; false se la scrittura non e' riuscita. */
    bool saveSessionOnExit();
    float getSavedZoom();
    void saveZoom (float);
    void showZoomMenu();
    void setNarrowStrips (bool);
    void switchDeviceType (const juce::String& type);
    bool trackExists (const Track*) const;
    void parentHierarchyChanged() override { updateTitle(); }

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void timerCallback() override;
    void updateWatermark (float physicalScale);

    /** Avvisa quando la finestra (o un genitore) torna visibile, per riavviare subito i meter. */
    struct ShowWatcher : juce::ComponentMovementWatcher
    {
        ShowWatcher (juce::Component* c, std::function<void()> f) : juce::ComponentMovementWatcher (c), onShow (std::move (f)) {}
        void componentMovedOrResized (bool, bool) override {}
        void componentPeerChanged() override {}
        void componentVisibilityChanged() override { if (onShow) onShow(); }
        std::function<void()> onShow;
    };
    std::unique_ptr<ShowWatcher> showWatcher;

    void rebuildRows();
    void buildPreviewSession();
    void closeWindowsFor (Track&);
    void closeWindowFor (PluginSlot&);
    void refreshRouting();
    void resolveRouting (bool forceReopen);
    void updateTitle();
    void importAuditionSession (const juce::File&);
    void importChainInto (Track&, const juce::File&);
    void importApoFiles (Track* target, const juce::StringArray& paths);   // .txt / .cfg trascinati
    juce::Array<juce::File> presetCache;
    bool presetCacheActive = false;
    void beginPresetCache()  { presetCache = getLibraryPresets(); presetCacheActive = true; }
    void endPresetCache()    { presetCacheActive = false; presetCache.clear(); }
    std::unique_ptr<juce::XmlElement> buildChain (const std::function<juce::StringArray (Track&)>& load, juce::StringArray& warnings);
    void snapshotActivePreset (Track&);
    void exportChain (Track&, const juce::File&);
    void exportAuditionSession (const juce::File&);
    void launchChooser (const juce::String& title, const juce::String& patterns, bool save,
                        const juce::String& defaultName, std::function<void (const juce::File&)> onChosen);
    void showWarnings (const juce::String& title, const juce::StringArray&);

    void newProject();
    void openProject();
    void saveProject (bool saveAs, std::function<void()> afterSave = {});
    void confirmDiscard (std::function<void()> proceed);
    void setClean();
    TrackRow* rowFor (const Track*) const;
    void clearUndo();
    bool loadFromFile (const juce::File&, bool showErrors, bool progressive = false);
    // avvio progressivo
    std::deque<AudioEngine::PendingPlugin> pendingPlugins;
    int pendingTotal = 0;
    juce::uint32 pendingStartMs = 0;
    juce::StringArray pendingErrors;
    struct PendingLoader : juce::Timer
    {
        explicit PendingLoader (MainComponent& m) : mc (m) {}
        void timerCallback() override { mc.loadNextPending(); }
        MainComponent& mc;
    } pendingLoader { *this };
    void loadNextPending();
    void completePendingLoads();
    void cancelPendingLoads();
    bool saveToFile (const juce::File&);
    juce::PluginDescription resolveDescription (const juce::PluginDescription&) const;

    juce::File getAppDataFolder() const;
    juce::File getSessionFile() const { return getAppDataFolder().getChildFile ("UltimaSessione.bmlive"); }

    //==============================================================================
    StudioLookAndFeel lnf;
    juce::ApplicationProperties appProperties;
    juce::AudioDeviceManager deviceManager;
    juce::AudioPluginFormatManager formatManager;
    juce::KnownPluginList knownPlugins;

    /** Modifiche fatte dentro i plugin (parametri, programmi): segnano il progetto come modificato.
        Dichiarato prima del motore, cosi' vive piu' a lungo dei plugin che lo usano. */
    struct PluginChangeWatcher : juce::AudioProcessorListener
    {
        std::atomic<bool> changed { false };
        void audioProcessorParameterChanged (juce::AudioProcessor*, int, float) override { changed = true; }
        void audioProcessorChanged (juce::AudioProcessor*, const ChangeDetails& d) override
        {
            if (d.programChanged || d.nonParameterStateChanged) changed = true;
        }
    } pluginWatcher;

    /** Tasti senza Ctrl (frecce, M, S, Canc, Esc) per la traccia selezionata: un KeyListener sul viewport
        li riceve prima che il viewport li usi per scorrere. */
    struct ShortcutKeys : juce::KeyListener
    {
        explicit ShortcutKeys (MainComponent& m) : mc (m) {}
        bool keyPressed (const juce::KeyPress& k, juce::Component*) override { return mc.handleShortcut (k); }
        MainComponent& mc;
    } shortcutKeys { *this };

    AudioEngine engine { formatManager };

    juce::TextButton newButton { "Nuovo" }, openButton { "Apri" }, saveButton { "Salva" }, saveAsButton { "Salva come" },
                     addTrackButton { "Traccia" }, audioButton { "Audio" }, pluginsButton { "Plugin" },
                     presetButton { "Preset" }, testButton { "Test L/R" }, zoomButton { "100%" }, lockButton { "Blocca" };
    juce::TextButton projectButton;     // nome del progetto nella barra in alto: clic = menu del progetto
    StudioLookAndFeel::TitleBarButton minButton { 1 }, maxButton { 2 }, closeButton { 4 };   // pulsanti della finestra
    juce::ComponentDragger windowDragger;   // la barra in alto sposta la finestra (niente barra del titolo di Windows)
    bool draggingWindow = false;
    bool locked = false;
    int statusCounter = 0;
    static constexpr int toolbarHeight = 38;
    std::vector<int> toolbarSeparators;   // x dei separatori tra i gruppi della barra (calcolate in resized)
    juce::Rectangle<int> statusBarArea;
    juce::Label statusLabel, titleLabel;
    StatusPills cpuLabel;
    juce::TextButton configureAudioButton { "Configura audio" };
    juce::Rectangle<int> noDeviceArea;
    bool showNoDeviceBanner = false;
    juce::TextButton addRowButton { "Aggiungi traccia" };
    juce::Image logo, watermark, watermarkScaled;   // filigrana gia' alla dimensione di disegno
    juce::Image backdrop;                  // sfondo con le onde, disegnato una volta per dimensione
    float backdropScale = 0.0f;
    juce::Rectangle<int> toolbarGroup;     // riquadro dei pulsanti principali della barra in alto
    void renderBackdrop (float px);
    juce::Rectangle<float> watermarkDest;
    float watermarkScale = 0.0f;
    juce::Path titlePath;                          // titolo "BACKQUALIZER" come tracciato, creato una volta

    juce::Viewport viewport;
    juce::Component trackList;
    juce::OwnedArray<TrackRow> rows;
    std::unique_ptr<TrackRow> masterRow;

    juce::OwnedArray<PluginWindow> pluginWindows;
    std::unique_ptr<SimpleWindow> pluginManagerWindow, audioSettingsWindow, apoWindow;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::TooltipWindow tooltips { this, 600 };

    juce::File currentFile;
    int trackCounter = 0;
    bool dirty = false;                 // modifiche non salvate nel file del progetto
    bool sessionChanged = false;        // da salvare nel salvataggio automatico della sessione
    bool sessionOnDisk = false;         // la sessione in memoria e' quella appena letta dal file di sessione
    juce::uint32 lastAutosave = juce::Time::getMillisecondCounter();
    juce::Label projectLabel;           // nome del progetto nella barra di stato
    Track* selectedTrack = nullptr;

    // "Annulla" dopo l'eliminazione di una traccia o di un effetto: l'oggetto resta vivo per qualche secondo
    // Annulla / Ripeti a piu' livelli. Ogni passo sa annullarsi e rifarsi; gli oggetti tolti dal
    // progetto (tracce, effetti) restano in "keep" finche' il passo esiste, poi vengono liberati.
    // Tracce ed effetti si ritrovano per uid: se nel frattempo sono spariti, il passo non fa nulla.
    struct UndoStep
    {
        juce::String label;
        std::function<bool()> undo, redo;
        std::shared_ptr<void> keep;
        int coalesceKey = 0;           // modifiche continue (fader, pan) dello stesso controllo: un solo passo
        bool valuesOnly = false;       // volume, pan, mute, solo, mono, nome: basta aggiornare i controlli delle righe
        juce::uint32 time = 0;
    };
    std::deque<UndoStep> undoStack, redoStack;
    void pushUndo (UndoStep step, const juce::String& toastMessage = {});
    Track* trackByUid (int uid);
    PluginSlot* slotByUid (int uid, Track** owner = nullptr);
    void afterUndoRedo (bool valuesOnly);
    std::unique_ptr<juce::XmlElement> chainSnapshot (Track&);
    void pushChainChange (Track&, std::unique_ptr<juce::XmlElement> before, const juce::String& presetBefore, bool incompleteBefore, const juce::String& label);
    bool applyChainXml (Track&, const juce::XmlElement&);   // false = alcuni plugin non caricati
public:
    /** Fader, pan, mute, solo, mono (what 0..4): registra il cambio per l'annulla. */
    void recordValue (Track&, int what, float before, float after);
    void recordRename (Track&, const juce::String& before, const juce::String& after);
    void recordPower (Track&, PluginSlot&, bool before);
    void recordPluginMove (Track&, PluginSlot&, int from);
    void showStatus (const juce::String& message);   // messaggio breve nella barra di stato
    bool isLocked() const;
    void setLocked (bool);
    void redoLast();
private:
    void setDeviceStatus (const juce::String&);
    juce::String deviceStatus;
    juce::uint32 statusRestoreAt = 0;
public:
private:
    juce::uint32 undoUntil = 0;
    struct UndoToast : juce::Component
    {
        UndoToast()
        {
            addAndMakeVisible (text);
            addAndMakeVisible (button);
            text.setFont (juce::FontOptions (13.0f));
            text.setColour (juce::Label::textColourId, Palette::text);
            setOpaque (false);
            Ui::style (button, "primary");
            button.setColour (juce::TextButton::textColourOffId, juce::Colours::black);
        }
        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat().reduced (0.5f);
            g.setColour (juce::Colour (0xf0181522));
            g.fillRoundedRectangle (r, 10.0f);
            g.setGradientFill (juce::ColourGradient (Palette::fireOrange, r.getX(), 0.0f, Palette::violet, r.getRight(), 0.0f, false));
            g.drawRoundedRectangle (r, 10.0f, 1.2f);
        }
        void resized() override
        {
            auto r = getLocalBounds().reduced (6, 5);
            button.setBounds (r.removeFromRight (150));
            text.setBounds (r);
        }
        juce::Label text;
        juce::TextButton button { "Annulla (Ctrl+Z)" };
    } undoToast;

    // trascinamento di un effetto in corso
    struct FxDragState
    {
        bool active = false;
        int slotUid = 0, targetUid = 0, targetIndex = -1;
        juce::Component::SafePointer<juce::Component> source;   // riga o chip trascinato (attenuato)
        juce::Point<int> lastScreen;
    } fxDrag;
    FxDragOverlay fxDragOverlay;
    TrackRow* rowAtScreen (juce::Point<int> screenPos) const;
    void finishFxDrag();
    void fxDragTick();
    void retitlePluginWindow (PluginSlot&, const Track&);

    std::vector<std::unique_ptr<AuxDevice>> auxDevices;
    double lastSampleRate = 0.0;
    int lastBlockSize = 0;
    juce::String lastTypeName;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainComponent)
};
