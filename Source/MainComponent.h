#pragma once
#include <deque>

#include <JuceHeader.h>
#include "AudioEngine.h"
#include "LookAndFeel.h"
#include "SecondaryLook.h"
#include "PresetIO.h"
#include "ScaledContent.h"
#include "DarkTitleBar.h"
#include "Autostart.h"
#include "WindowActivity.h"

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
        g.setColour (juce::Colour (0xe6070606));
        g.fillRoundedRectangle (area, 3.0f);

        auto clip = area.removeFromTop (4.0f);
        g.setColour (clipHold > 0 ? Palette::danger : juce::Colour (0xff241215));
        g.fillRect (clip.reduced (1.0f, 0.0f));
        area.removeFromTop (1.0f);

        auto w = (area.getWidth() - 3.0f) / 2.0f;
        drawBar (g, { area.getX() + 1.0f, area.getY(), w, area.getHeight() }, levelL);
        drawBar (g, { area.getX() + 2.0f + w, area.getY(), w, area.getHeight() }, levelR);
    }

private:
    // meter: sangue scuro in basso, rosso, osso in alto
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
            juce::ColourGradient cg (Sangue::deep, 0.0f, r.getBottom(), Sangue::pale, 0.0f, r.getY(), false);
            cg.addColour (0.6, Sangue::blood);
            g.setGradientFill (cg);
            g.fillRect (bar);
            g.setColour (juce::Colour (0xfffff3ec));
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
    /** Chiamata a ogni giro. meanSqL/R: energia media dall'ultima chiamata (-1 = nessun dato nuovo).
        ticks: tempo passato in sessantesimi di secondo (le discese non dipendono da quanti fotogrammi si disegnano). */
    void setLevels (float l, float r, float meanSqL = -1.0f, float meanSqR = -1.0f, float ticks = 1.0f)
    {
        const float fall = std::pow (0.922f, ticks), holdFall = std::pow (0.959f, ticks);
        // valori non finiti (plugin difettoso): scartati, altrimenti resterebbero nel meter per sempre
        if (! std::isfinite (l)) l = 0.0f;
        if (! std::isfinite (r)) r = 0.0f;
        if (! std::isfinite (meanSqL) || ! std::isfinite (meanSqR)) meanSqL = meanSqR = -1.0f;
        // picco: sale subito, scende di circa 40 dB al secondo
        levelL = juce::jmax (l, levelL * fall);
        levelR = juce::jmax (r, levelR * fall);
        // RMS: media di circa 300 ms (come un VU veloce)
        if (meanSqL >= 0.0f) { const float k = 1.0f - std::pow (0.946f, ticks); energyL += k * (meanSqL - energyL); energyR += k * (meanSqR - energyR); noDataFrames = 0.0f; }
        else if ((noDataFrames += ticks) > 15.0f) { const float k = std::pow (0.9f, ticks); energyL *= k; energyR *= k; }   // audio fermo: la linea scende invece di restare appesa
        const float pk = juce::jmax (l, r);
        if (pk >= hold) { hold = pk; holdFrames = 90.0f; }
        else
        {
            holdFrames = juce::jmax (0.0f, holdFrames - ticks);
            if (holdFrames <= 0.0f) hold *= holdFall;
        }
        const float in[2] = { l, r };   // linea di tenuta di ogni canale, con la stessa regola del numero
        for (int c = 0; c < 2; ++c)
        {
            if (in[c] >= chHold[c]) { chHold[c] = in[c]; chFrames[c] = 90.0f; }
            else if (chFrames[c] > 0.0f) chFrames[c] -= ticks;
            else chHold[c] *= holdFall;
        }
        // ridisegna solo se cambia cio' che si vede: segmenti accesi e numero del picco (0,1 dB)
        const auto bar = vertical ? vBars() : barArea();
        const float holdDb = juce::Decibels::gainToDecibels (hold, -60.0f);
        const int holdKey = holdDb <= -60.0f ? 0 : juce::roundToInt (holdDb * 10.0f) + 1001;   // 0 = "-inf", come in paint
        auto lit = [&] (float lv) { return vertical ? litCountV (lv, bar) : litCount (lv, bar); };
        auto rp  = [&] (float e)  { return vertical ? rmsY (e, bar) : rmsX (e, bar); };
        const MeterKey key { lit (levelL), lit (levelR), rp (std::sqrt (energyL)), rp (std::sqrt (energyR)), holdKey,
                             vertical ? lit (chHold[0]) : 0, vertical ? lit (chHold[1]) : 0, holdDb >= 0.0f };
        if (! keyValid || ! (key == lastKey)) { lastKey = key; keyValid = true; repaint(); }
    }

    DbMeter() { setOpaque (false); }
    float levelDb() const { return juce::Decibels::gainToDecibels (juce::jmax (levelL, levelR), -60.0f); }

    /** Verticale: picco in alto, due barre che salgono e scala a destra (per le colonne del mixer). */
    void setVertical (bool v) { vertical = v; resized(); repaint(); }

    void mouseDown (const juce::MouseEvent&) override { hold = chHold[0] = chHold[1] = 0.0f; keyValid = false; repaint(); }

    void resized() override
    {
        // la scala non cambia mai: tacche e numeri si calcolano qui, non a ogni disegno
        ticks.clear();
        labels.clear();
        keyValid = false;
        scaleCache = {};
        litCache = {};
        if (vertical)
        {
            const auto b = vBars();
            if (b.getHeight() < 12.0f) return;   // troppo piccolo (o dimensione 0): niente scala
            const float sx = b.getRight();
            std::vector<juce::Range<float>> used;
            for (int db : { 0, -12, -24, -48, 6, -6, -36, -18, -3 })
            {
                const float y = juce::jlimit (b.getY() - 7.0f, b.getBottom() - 11.0f, yFor ((float) db, b) - 7.0f);
                const juce::Range<float> span (y, y + 14.0f);
                bool overlaps = false;
                for (auto& u : used) if (u.intersects (span)) { overlaps = true; break; }
                if (overlaps) continue;
                used.push_back (span);
                labels.push_back ({ db > 0 ? "+" + juce::String (db) : juce::String (db), juce::Rectangle<float> (sx + 5.0f, y, (float) getWidth() - sx - 5.0f, 14.0f),
                                    db == 0 ? Palette::text : Palette::textDim });
                ticks.push_back ({ juce::roundToInt (yFor ((float) db, b)), juce::Colours::white.withAlpha (db == 0 ? 0.42f : 0.10f) });   // una linea solo dove c'e' il numero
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
        if (! scaleCache.isValid() || cacheLost (scaleCache) || scaleCacheScale != scale)
        {
            scaleCacheScale = scale;
            scaleCache = cachedImage (juce::Image::ARGB, juce::jmax (1, juce::roundToInt ((float) getWidth() * scale)),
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
public:
    static constexpr float vScaleW = 27.0f;   // colonna dei numeri a destra delle barre
private:

    /** Verticale: area delle due barre, alta quanto la corsa del fader accanto; il numero del picco sta sotto,
        sulla stessa riga del valore del fader. */
    juce::Rectangle<float> vBars() const
    {
        return getLocalBounds().toFloat().withTrimmedTop ((float) StudioLookAndFeel::faderEnd)
                   .withTrimmedBottom ((float) StudioLookAndFeel::faderEnd + 18.0f).withTrimmedRight (vScaleW);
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
    /** In mezzi pixel, come litCountV. */
    static int rmsY (float rms, juce::Rectangle<float> r) { return juce::roundToInt (yFor (juce::Decibels::gainToDecibels (rms, -60.0f), r) * 2.0f); }

    /** Fondo delle barre: vasca scura arrotondata con un velo caldo. */
    static void paintTrough (juce::Graphics& g, juce::Rectangle<float> r, bool vert)
    {
        g.setColour (juce::Colour (0xe6070606));
        g.fillRoundedRectangle (r.expanded (1.0f), 3.0f);
        g.setGradientFill (juce::ColourGradient (Palette::fireOrange.withAlpha (0.07f), vert ? 0.0f : r.getX(), vert ? r.getBottom() : 0.0f,
                                                 Palette::violet.withAlpha (0.05f), vert ? 0.0f : r.getRight(), vert ? r.getY() : 0.0f, false));
        g.fillRoundedRectangle (r, 2.0f);
        g.setColour (juce::Colours::white.withAlpha (0.06f));
        g.drawRoundedRectangle (r.expanded (1.0f), 3.0f, 1.0f);
    }

    /** Le due barre verticali dentro vBars(), con un filo di spazio in mezzo. */
    static juce::Rectangle<float> channelBar (juce::Rectangle<float> bars, int ch)
    {
        const float w = std::floor ((bars.getWidth() - 2.0f) * 0.5f);
        return ch == 0 ? bars.withWidth (w) : bars.withLeft (bars.getRight() - w);
    }

    /** Parti che non cambiano, disegnate una volta per dimensione e scala. */
    void renderVerticalCaches (float scale)
    {
        scaleCacheScale = scale;
        const int iw = juce::jmax (1, juce::roundToInt ((float) getWidth() * scale)), ih = juce::jmax (1, juce::roundToInt ((float) getHeight() * scale));
        scaleCache = cachedImage (juce::Image::ARGB, iw, ih, true);
        litCache   = cachedImage (juce::Image::ARGB, iw, ih, true);
        juce::Graphics sg (scaleCache), lg (litCache);
        sg.addTransform (juce::AffineTransform::scale (scale));
        lg.addTransform (juce::AffineTransform::scale (scale));
        const auto bars = vBars();
        // colore fisso per altezza: sangue scuro in basso, vivo, osso vicino allo 0, giallo solo sopra lo 0
        juce::ColourGradient cg (Ui::levelColour (-60.0f), 0.0f, bars.getBottom(), Ui::levelColour (6.0f), 0.0f, bars.getY(), false);
        for (float db : { -36.0f, -18.0f, -9.0f, -5.0f, -0.05f, 0.0f }) cg.addColour ((db + 60.0f) / 66.0f, Ui::levelColour (db));
        for (int ch = 0; ch < 2; ++ch)
        {
            const auto b = channelBar (bars, ch);
            sg.setColour (juce::Colour (0xff080707));
            sg.fillRoundedRectangle (b.expanded (0.0f, 1.0f), 2.5f);
            sg.setGradientFill (cg);   // ombra dei colori: si vede dove stanno la zona chiara e quella rossa anche a barre spente
            sg.setOpacity (0.07f);
            sg.fillRoundedRectangle (b, 2.5f);
            lg.setGradientFill (cg);
            lg.fillRoundedRectangle (b, 2.0f);
            lg.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.14f), b.getX(), 0.0f, juce::Colours::white.withAlpha (0.0f), b.getCentreX(), 0.0f, false));
            lg.fillRoundedRectangle (b, 2.0f);
        }
        for (auto& t : ticks)   // linee della scala, dietro al livello: la barra resta continua
        {
            sg.setColour (t.colour);
            sg.fillRect (juce::Rectangle<float> (bars.getX(), (float) t.x, bars.getWidth() + 3.0f, 1.0f));
        }
        sg.setFont (numberFont (11.5f));
        for (auto& l : labels)
        {
            sg.setColour (l.colour);
            sg.drawText (l.text, l.area, juce::Justification::centredLeft, false);
        }
    }

    void paintVertical (juce::Graphics& g)
    {
        const auto bars = vBars();
        const float holdDb = juce::Decibels::gainToDecibels (hold, -60.0f);
        const bool clipping = holdDb >= 0.0f, silent = holdDb <= -60.0f;
        const auto text = getLocalBounds().toFloat().removeFromBottom (18.0f).withWidth (juce::jmax (32.0f, bars.getWidth())).reduced (0.0f, 0.5f);
        if (g.clipRegionIntersects (text.getSmallestIntegerContainer()))
        {
            if (clipping) { g.setColour (Palette::danger); g.fillRoundedRectangle (text, 5.0f); }
            g.setColour (clipping ? juce::Colours::white : silent ? Palette::textDim : Ui::levelColour (juce::jlimit (-12.0f, -0.1f, holdDb)).brighter (0.15f));
            g.setFont (numberFont (13.0f, clipping));
            g.drawText (silent ? juce::String ("-inf") : juce::String (holdDb, 1), text, juce::Justification::centred, false);
        }
        if (bars.getHeight() < 12.0f || bars.getWidth() < 6.0f) return;

        const float scale = g.getInternalContext().getPhysicalPixelScaleFactor();
        if (! scaleCache.isValid() || cacheLost (scaleCache) || scaleCacheScale != scale) renderVerticalCaches (scale);
        const auto toLogical = juce::AffineTransform::scale (1.0f / scale);
        if (scale == 1.0f) g.drawImageAt (scaleCache, 0, 0);
        else g.drawImageTransformed (scaleCache, toLogical);

        const float level[2] = { levelL, levelR }, energy[2] = { energyL, energyR };
        for (int ch = 0; ch < 2; ++ch)
        {
            const auto b = channelBar (bars, ch);
            const float y = yFor (juce::Decibels::gainToDecibels (level[ch], -60.0f), b);
            if (y < b.getBottom() - 0.25f)
            {
                g.setFillType (juce::FillType (litCache, toLogical));
                g.fillRect (b.withTop (y));
            }
            if (energy[ch] > 1.0e-6f)   // livello medio (RMS)
            {
                g.setColour (juce::Colours::white.withAlpha (0.9f));
                g.fillRect (b.withTop ((float) rmsY (std::sqrt (energy[ch]), b) * 0.5f - 0.75f).withHeight (1.5f));
            }
            const float hdb = juce::Decibels::gainToDecibels (chHold[ch], -60.0f);
            if (hdb > -59.0f)   // picco tenuto
            {
                g.setColour (Ui::levelColour (juce::jmin (6.0f, hdb)).brighter (0.35f));
                g.fillRect (b.withTop (juce::jmax (b.getY(), yFor (hdb, b) - 0.5f)).withHeight (2.0f));
            }
        }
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

    juce::Image scaleCache;   // parti fisse (vasche, linee, numeri)
    juce::Image litCache;     // verticale: barre tutte accese, se ne copia la parte sotto il livello
    float scaleCacheScale = 0.0f;

    /** Segmenti da 3 px (passo 4) con il colore della loro posizione (dal sangue scuro all'osso).
        Coordinate intere e colori precalcolati: riempimenti pieni, senza bordi sfumati da calcolare. */
    void drawBar (juce::Graphics& g, juce::Rectangle<float> rf, float level)
    {
        const float litX = juce::jmin (rf.getRight(), xFor (juce::Decibels::gainToDecibels (level, -60.0f), rf));
        if (litX <= rf.getX() + 0.25f) return;
        auto lit = rf.withRight (litX);
        juce::ColourGradient cg (Sangue::deep, rf.getX(), 0.0f, Sangue::pale, rf.getRight(), 0.0f, false);
        cg.addColour (0.7, Sangue::blood);
        g.setGradientFill (cg);
        g.fillRect (lit);
        g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.28f), 0.0f, lit.getY(), juce::Colours::white.withAlpha (0.0f), 0.0f, lit.getCentreY(), false));
        g.fillRect (lit);
        g.setColour (juce::Colour (0xfffff3ec));
        g.fillRect (lit.withLeft (litX - 1.5f));
    }
    float levelL = 0.0f, levelR = 0.0f, hold = 0.0f, energyL = 0.0f, energyR = 0.0f;
    float holdFrames = 0.0f, noDataFrames = 0.0f;
    float chHold[2] {};   // picco tenuto di ogni canale (linea sopra la barra)
    float chFrames[2] {};
    // ultimo stato disegnato: campi separati (una chiave unica combinata poteva collidere)
    struct MeterKey
    {
        int litL = 0, litR = 0, rmsL = 0, rmsR = 0, hold = 0, holdL = 0, holdR = 0;
        bool clip = false;
        bool operator== (const MeterKey& o) const { return litL == o.litL && litR == o.litR && rmsL == o.rmsL && rmsR == o.rmsR && hold == o.hold && holdL == o.holdL && holdR == o.holdR && clip == o.clip; }
    };
    MeterKey lastKey;
    bool keyValid = false;
};

//==============================================================================
/** Barra di stato: CPU (con una barretta fluida), latenza e controllo L/R in fila. Cliccabile: si illumina al passaggio. */
class StatusPills : public juce::Component, public juce::SettableTooltipClient
{
public:
    struct Pill { juce::String text; juce::Colour dot; float level = -1.0f; };   // dot trasparente: tutto a posto, niente punto; level 0..1: barretta

    void set (std::vector<Pill> p)
    {
        bool same = p.size() == pills.size();
        for (size_t i = 0; same && i < p.size(); ++i) same = p[i].text == pills[i].text && p[i].dot == pills[i].dot;
        pills = std::move (p);
        if (! same) { layout(); repaint(); }
    }

    /** Un giro del timer: la barretta scorre verso il valore nuovo; si ridisegna solo lei e solo se si e' mossa. */
    void animate (float ticks)
    {
        for (auto& p : pills)
            if (p.level >= 0.0f)
            {
                level += (juce::jlimit (0.0f, 1.0f, p.level) - level) * (1.0f - std::pow (0.88f, ticks));
                if (std::abs (level - shown) * barW > 0.25f) { shown = level; repaint (barArea.expanded (2.0f).getSmallestIntegerContainer()); }
            }
    }

    void resized() override { layout(); }
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override  { repaint(); }
    void mouseDown (const juce::MouseEvent&) override  { repaint(); }
    void mouseUp (const juce::MouseEvent&) override    { repaint(); }

    void paint (juce::Graphics& g) override
    {
        const float h = (float) getHeight(), cy = h * 0.5f;
        if (isMouseOver() && ! places.empty())
        {
            const auto hot = juce::Rectangle<float>::leftTopRightBottom (juce::jmax (0.0f, places.front().x - 9.0f), 4.0f, (float) getWidth(), h - 4.0f);
            g.setColour (juce::Colours::white.withAlpha (isMouseButtonDown() ? 0.13f : 0.065f));
            g.fillRoundedRectangle (hot, 6.0f);
        }
        for (size_t i = 0; i < places.size(); ++i)
        {
            const auto& p = pills[places[i].index];
            const float x = places[i].x;
            float tx = x + dotW;
            if (p.level >= 0.0f)
            {
                g.setColour (juce::Colour (0xff050406));
                g.fillRoundedRectangle (barArea, 3.0f);
                g.setColour (Ui::hairline (0.14f));
                g.drawRoundedRectangle (barArea, 3.0f, 1.0f);
                const auto in = barArea.reduced (1.0f);
                const float w = juce::jmax (4.0f, in.getWidth() * shown);
                g.setGradientFill (juce::ColourGradient (p.dot.brighter (0.25f), in.getX(), 0.0f, p.dot, in.getX() + w, 0.0f, false));
                g.fillRoundedRectangle (in.withWidth (w), 2.0f);
                tx = x + barW + 8.0f;
            }
            else if (! p.dot.isTransparent())   // solo cio' che chiede attenzione ha il punto
            {
                const juce::Point<float> c (x + 4.0f, cy);
                g.setColour (p.dot);
                g.fillEllipse (juce::Rectangle<float> (7.0f, 7.0f).withCentre (c));
            }
            // il numero della CPU prende il colore dell'avviso quando e' alta
            g.setColour (p.level >= 0.5f || (p.level >= 0.0f && p.dot == Palette::danger) ? p.dot.brighter (0.25f) : Palette::text.withAlpha (0.88f));
            Ui::readout (&g, p.text, juce::Rectangle<float> (tx, 0.0f, places[i].right - tx + 2.0f, h), textH);
        }
    }

    /** Larghezza occupata dalle voci (allineate a destra). */
    int usedWidth() const { return places.empty() ? 0 : juce::roundToInt ((float) getWidth() - places.front().x + 9.0f); }
    /** Larghezza che servirebbe per mostrare tutte le voci. */
    int wantedWidth() const
    {
        float w = 18.0f;
        for (auto& p : pills) w += widthOf (p) + gap;
        return juce::roundToInt (w - gap);
    }

private:
    static constexpr float dotW = 14.0f, gap = 14.0f, barW = 54.0f, rightPad = 9.0f, textH = 13.0f;
    static float widthOf (const Pill& p)
    {
        // la CPU cambia di continuo: spazio fisso per il numero, le altre voci non ballano
        const float tw = Ui::readout (nullptr, p.text, {}, textH) + 2.0f;
        return p.level >= 0.0f ? barW + 8.0f + juce::jmax (tw, Ui::readout (nullptr, "CPU 88.8%", {}, textH) + 2.0f) : dotW + tw;
    }
    struct Place { size_t index; float x, right; };
    void layout()
    {
        places.clear();
        // da destra; se non ci stanno tutte resta fuori l'ultima (L/R), mai la CPU
        size_t n = pills.size();
        auto total = [this] (size_t count) { float w = rightPad * 2.0f; for (size_t i = 0; i < count; ++i) w += widthOf (pills[i]) + (i > 0 ? gap : 0.0f); return w; };
        while (n > 1 && total (n) > (float) getWidth()) --n;
        float x = (float) getWidth() - rightPad;
        for (size_t i = n; i-- > 0;)
        {
            const float w = widthOf (pills[i]);
            places.insert (places.begin(), { i, x - w, x });
            if (pills[i].level >= 0.0f) barArea = { x - w, (float) getHeight() * 0.5f - 3.0f, barW, 6.0f };
            x -= w + gap;
        }
    }
    std::vector<Pill> pills;
    std::vector<Place> places;
    juce::Rectangle<float> barArea;
    float level = 0.0f, shown = 0.0f;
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
    void mouseEnter (const juce::MouseEvent&) override { showRemove (true); }
    void mouseExit (const juce::MouseEvent&) override { showRemove (isMouseOver (true)); }
    /** La X prende il posto della latenza: il testo del nome si ferma prima, niente scritte sovrapposte. */
    void showRemove (bool b)
    {
        if (remove.isVisible() == b) return;
        remove.setVisible (b);
        name.getProperties().set ("bq.closeShown", b);
        name.repaint();
    }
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
        // barra di scorrimento sottile: si capisce che c'e' altro sopra o sotto
        const float h = (float) getHeight(), frac = h / (float) contentH;
        const float th = juce::jmax (16.0f, h * frac), ty = (h - th) * (float) scroll / (float) juce::jmax (1, contentH - getHeight());
        g.setColour (Ui::hairline (0.07f));
        g.fillRoundedRectangle (juce::Rectangle<float> ((float) getWidth() - 3.0f, 0.0f, 3.0f, h), 1.5f);
        g.setColour (Palette::fireOrange.withAlpha (0.85f));
        g.fillRoundedRectangle (juce::Rectangle<float> ((float) getWidth() - 3.0f, ty, 3.0f, th), 1.5f);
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
    static int stripWidth() { return narrowStrips ? 116 : 160; }
    static constexpr int inset = 3;   // margine del pannello dentro il componente (ci sta l'alone della selezione)
    void updateMeter (float ticks)
    {
        const float l = track.peakL.exchange (0.0f);
        const float r = track.peakR.exchange (0.0f);
        const int ns = track.energySamples.exchange (0);
        const float eL = track.energyL.exchange (0.0f), eR = track.energyR.exchange (0.0f);
        dbMeter.setLevels (l, r, ns > 0 ? eL / (float) ns : -1.0f, ns > 0 ? eR / (float) ns : -1.0f, ticks);
        if (track.isMaster) Sangue::pulse() = juce::jlimit (0.0f, 1.0f, (dbMeter.levelDb() + 48.0f) / 48.0f);   // i cuori sentono l'uscita
        if (track.asleep.load() != shownAsleep) { shownAsleep = ! shownAsleep; repaint(); }
        // la luce di fader e pan segue il livello vero, a scatti piccoli e al massimo 15 volte al secondo
        if ((lightTicks += ticks) < 3.5f) return;
        lightTicks = 0.0f;
        const int step = juce::roundToInt (juce::jlimit (0.0f, 1.0f, (dbMeter.levelDb() + 48.0f) / 42.0f) * 8.0f);
        if (step == lightStep) return;
        lightStep = step;
        for (auto* s : { &fader, &panKnob }) { s->getProperties().set (Ui::audioLight, step / 8.0); s->repaint(); }
    }

    Track& track;

private:
    friend struct DialogsTest;
    friend struct StripTest;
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
    juce::TextButton addSlotButton { "Aggiungi effetto" };   // posto libero sotto l'ultimo effetto, quando c'e' spazio
    juce::Rectangle<int> inCaption, outCaption, panCaption;
    bool inMissing = false, outMissing = false;   // dispositivo scelto non collegato: icona e nome in ambra
    juce::Rectangle<int> headIcon;          // icona accanto al nome (diventa "muta" o "in pausa")
    float lightTicks = 0.0f;
    int lightStep = -1;      // livello mostrato dalla luce di fader e pan
    int fxRowH = 22, fxGap = 3;
    bool silenced = false, shownAsleep = false, hovered = false;
    void updateHover();
    void paintVeil (juce::Graphics&, float amount);
    void paintColumn (juce::Graphics&);
    Sangue::Ready column;   // il fondo gia' dipinto
    /** Clic in qualsiasi punto della riga (anche sui controlli): la traccia diventa quella selezionata. */
    struct SelectOnClick : juce::MouseListener
    {
        explicit SelectOnClick (TrackRow& r) : row (r) {}
        void mouseDown (const juce::MouseEvent&) override;
        void mouseEnter (const juce::MouseEvent&) override { row.updateHover(); }
        void mouseExit (const juce::MouseEvent&) override  { row.updateHover(); }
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
            const auto hr = header.toFloat();
            g.setColour (Palette::fireOrange.withAlpha (0.18f));
            g.fillRoundedRectangle (hr, Ui::controlRadius);
            g.setColour (Palette::fireOrange);
            g.drawRoundedRectangle (hr.reduced (0.75f), Ui::controlRadius, 1.5f);
        }
        if (! line.isEmpty())
        {
            g.setColour (Palette::fireYellow);
            g.fillRoundedRectangle (line.toFloat(), 1.0f);
            // punti alle estremita': la linea si vede anche sopra un effetto chiaro
            for (int x : { line.getX() + 2, line.getRight() - 2 })
                g.fillEllipse (juce::Rectangle<float> (6.0f, 6.0f).withCentre ({ (float) x, line.toFloat().getCentreY() }));
        }
        const auto gb = ghostBounds().toFloat();
        const float a = hasTarget ? 0.85f : 0.5f;
        g.setColour (Ui::controlFill().brighter (0.1f).withAlpha (a));
        g.fillRoundedRectangle (gb, Ui::controlRadius);
        g.setColour (Palette::fireOrange.withAlpha (a));
        g.drawRoundedRectangle (gb.reduced (0.5f), Ui::controlRadius, 1.0f);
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
/** Posizione e misura delle finestre degli effetti, nelle impostazioni del programma (mai nella sessione):
    una voce per effetto e traccia, le piu' recenti in fondo. */
struct WindowMemory
{
    static constexpr int maxEntries = 300;
    static constexpr const char* setting = "pluginWindows";
    struct Entry { juce::Rectangle<int> bounds; bool samePlace = false; };

    /** La voce di questa chiave; se non c'e', l'ultima misura usata per lo stesso effetto (samePlace = false). */
    static std::optional<Entry> find (juce::PropertiesFile& props, const juce::String& key, const juce::String& effect)
    {
        const auto xml = props.getXmlValue (setting);
        std::optional<Entry> found;
        if (xml != nullptr)
            for (auto* e : xml->getChildWithTagNameIterator ("W"))
            {
                const bool same = e->getStringAttribute ("key") == key;
                if (! same && e->getStringAttribute ("fx") != effect) continue;
                const juce::Rectangle<int> r (e->getIntAttribute ("x"), e->getIntAttribute ("y"), e->getIntAttribute ("w"), e->getIntAttribute ("h"));
                if (r.getWidth() < 40 || r.getHeight() < 40) continue;
                found = Entry { r, same };
                if (same) break;
            }
        return found;
    }
    static void store (juce::PropertiesFile& props, const juce::String& key, const juce::String& effect, juce::Rectangle<int> r)
    {
        auto xml = props.getXmlValue (setting);
        if (xml == nullptr) xml = std::make_unique<juce::XmlElement> ("PLUGINWINDOWS");
        if (auto* old = xml->getChildByAttribute ("key", key)) xml->removeChildElement (old, true);
        while (xml->getNumChildElements() >= maxEntries) xml->removeChildElement (xml->getChildElement (0), true);
        auto* e = xml->createNewChildElement ("W");
        e->setAttribute ("key", key); e->setAttribute ("fx", effect);
        e->setAttribute ("x", r.getX()); e->setAttribute ("y", r.getY());
        e->setAttribute ("w", r.getWidth()); e->setAttribute ("h", r.getHeight());
        props.setValue (setting, xml.get());
    }
    /** Lascia la finestra dov'e' se la barra del titolo si puo' ancora prendere; altrimenti la riporta tutta sullo schermo piu' vicino. */
    static juce::Rectangle<int> onScreen (juce::Rectangle<int> r, int titleH, const juce::Array<juce::Rectangle<int>>& screens)
    {
        if (screens.isEmpty()) return r;
        const auto bar = r.withY (r.getY() - titleH).withHeight (titleH);
        for (auto& s : screens)
        {
            const auto seen = s.getIntersection (bar);
            if (seen.getHeight() >= titleH - 2 && seen.getWidth() >= juce::jmin (160, r.getWidth())) return r;
        }
        const auto* best = &screens.getReference (0);
        double bestDist = 1.0e12;
        for (auto& s : screens)
            if (const double d = s.getConstrainedPoint (r.getCentre()).toDouble().getDistanceFrom (r.getCentre().toDouble()); d < bestDist) { bestDist = d; best = &s; }
        return r.withPosition (juce::jlimit (best->getX(), juce::jmax (best->getX(), best->getRight() - r.getWidth()), r.getX()),
                               juce::jlimit (best->getY() + titleH, juce::jmax (best->getY() + titleH, best->getBottom() - r.getHeight()), r.getY()));
    }
    static juce::Array<juce::Rectangle<int>> screens()
    {
        juce::Array<juce::Rectangle<int>> a;
        for (auto& d : juce::Desktop::getInstance().getDisplays().displays) a.add (d.userBounds.toNearestInt());
        return a;
    }
};

class PluginWindow : public juce::DocumentWindow
{
public:
    /** Dove aprire la finestra. Senza impostazioni (prove) si apre al centro e non ricorda niente. */
    struct Placement
    {
        juce::PropertiesFile* props = nullptr;
        juce::String key, effect;
        juce::Component* near = nullptr;   // finestra del programma: la prima volta si apre qui sopra
        int alreadyOpen = 0;               // finestre gia' aperte: ognuna un po' piu' in basso a destra
    };

    PluginWindow (PluginSlot& s, const juce::String& title, std::function<void (PluginWindow*)> onCloseIn, Placement where = {})
        : DocumentWindow (title, Dlg::bg, DocumentWindow::closeButton | DocumentWindow::minimiseButton),
          slot (s), onClose (std::move (onCloseIn)), place (std::move (where))
    {
        getProperties().set ("bq.secondary", true);
        setUsingNativeTitleBar (true);

        juce::AudioProcessorEditor* ed = nullptr;
        if (s.instance->hasEditor())
            ed = s.instance->createEditorAndMakeActive();
        if (ed == nullptr)
            ed = makeGenericEditor (*s.instance);

        if (dynamic_cast<AuditionFx::EffectBase*> (s.instance.get()) != nullptr)
        {
            // effetti integrati: finestra ridimensionabile, tutto scala in proporzione
            const int w = ed->getWidth(), h = ed->getHeight();
            designW = w; designH = h;
            fxEditor = dynamic_cast<AuditionFx::EditorBase*> (ed);
            if (fxEditor != nullptr) fxEditor->setCompareState (compareFor (s.uid));
            setContentOwned (new ScaledContent (ed, w, h, ScaledContent::Mode::fit), true);
            setResizable (true, true);
            aspect.setFixedAspectRatio ((double) w / (double) h);
            aspect.setSizeLimits (w / 2, h / 2, w * 3, h * 3);
            setConstrainer (&aspect);
        }
        else
        {
            setContentOwned (ed, true);
            setResizable (ed->isResizable(), false);
        }
        openAtPlace (ed);
        setVisible (true);
        DarkTitleBar::applySecondary (*this);
        saver.action = [this] { savePlace(); };
        remembering = place.props != nullptr;
    }

    /** Pulsante di accensione nella testata degli effetti integrati: stesso bypass e stesso annulla della finestra principale. */
    void linkPower (std::function<void()> toggle, std::function<bool()> allowed)
    {
        if (fxEditor != nullptr)
            fxEditor->setPowerLink ({ [this] { return ! slot.bypassed.load() && ! slot.crashed.load(); }, std::move (allowed), std::move (toggle) });
    }
    /** La traccia ha cambiato nome o l'effetto ha cambiato traccia: da qui in poi si ricorda con la chiave nuova. */
    void setPlaceKey (const juce::String& key) { if (key != place.key) { place.key = key; if (remembering) savePlace(); } }

    void moved() override   { DocumentWindow::moved();   if (remembering) saver.startTimer (600); }
    void resized() override { DocumentWindow::resized(); if (remembering) saver.startTimer (600); }

    ~PluginWindow() override
    {
        if (saver.isTimerRunning()) savePlace();
        saver.stopTimer();
        remembering = false;
        // come fanno gli host: si avvisa il plugin prima di distruggere il suo editor, cosi' alla prossima apertura ne crea uno nuovo
        if (slot.instance != nullptr)
            if (auto* ed = slot.instance->getActiveEditor()) slot.instance->editorBeingDeleted (ed);
        clearContentComponent();
        setConstrainer (nullptr);
    }

    void closeButtonPressed() override { onClose (this); }

    PluginSlot& slot;

private:
    struct Saver : public juce::Timer
    {
        std::function<void()> action;
        void timerCallback() override { stopTimer(); if (action) action(); }
    };
    /** Le impostazioni A/B di ogni effetto restano finche' il programma e' aperto (l'uid non viene mai riusato). */
    static std::shared_ptr<AuditionFx::CompareState> compareFor (int uid)
    {
        static std::map<int, std::shared_ptr<AuditionFx::CompareState>> all;
        auto& c = all[uid];
        if (c == nullptr) c = std::make_shared<AuditionFx::CompareState>();
        return c;
    }
    void savePlace()
    {
        if (place.props == nullptr || isMinimised() || getWidth() < 40) return;
        WindowMemory::store (*place.props, place.key, place.effect, getBounds());
    }
    void openAtPlace (juce::AudioProcessorEditor* ed)
    {
        const auto screens = WindowMemory::screens();
        int titleH = 32;
        if (auto* peer = getPeer()) if (const auto f = peer->getFrameSizeIfPresent()) titleH = juce::jmax (24, f->getTop());
        const auto known = place.props != nullptr ? WindowMemory::find (*place.props, place.key, place.effect) : std::nullopt;

        // schermo dove si apre: quello ricordato, altrimenti quello della finestra principale
        auto* top = place.near != nullptr ? place.near->getTopLevelComponent() : nullptr;
        const auto home = top != nullptr && top->isShowing() ? top->getScreenBounds() : screens.isEmpty() ? juce::Rectangle<int> (0, 0, 1280, 720) : screens[0];
        const auto target = known && known->samePlace ? known->bounds : home;
        juce::Rectangle<int> area = screens.isEmpty() ? home : screens[0];
        int bestSeen = -1;
        for (auto& s : screens)
            if (const auto i = s.getIntersection (target); i.getWidth() * i.getHeight() > bestSeen) { bestSeen = i.getWidth() * i.getHeight(); area = s; }

        if (designW > 0)
        {
            // misura ricordata, sempre nelle proporzioni dell'effetto; mai piu' grande dello schermo
            double k = known ? (double) known->bounds.getWidth() / designW : 1.0;
            k = juce::jlimit (0.5, 3.0, juce::jmin (k, (double) area.getWidth() / designW, (double) (area.getHeight() - titleH) / designH));
            setSize (juce::roundToInt (designW * k), juce::roundToInt (designH * k));
        }
        else if (known && ed->isResizable())
            ed->setBoundsConstrained (ed->getBounds().withSize (known->bounds.getWidth(), known->bounds.getHeight()));   // la finestra segue l'editor

        auto r = getBounds();
        if (known && known->samePlace) r.setPosition (known->bounds.getPosition());
        else
        {
            const int step = 30 * (place.alreadyOpen % 8);
            r = r.withCentre (home.getCentre()).translated (step, step);
            r.setPosition (juce::jlimit (area.getX(), juce::jmax (area.getX(), area.getRight() - r.getWidth()), r.getX()),
                           juce::jlimit (area.getY() + titleH, juce::jmax (area.getY() + titleH, area.getBottom() - r.getHeight()), r.getY()));
        }
        setTopLeftPosition (WindowMemory::onScreen (r, titleH, screens).getPosition());
    }

    ContentAspectConstrainer aspect { *this };
    std::function<void (PluginWindow*)> onClose;
    Placement place;
    Saver saver;
    AuditionFx::EditorBase* fxEditor = nullptr;   // solo effetti integrati
    int designW = 0, designH = 0;
    bool remembering = false;
};

//==============================================================================
class PluginManagerPanel : public juce::Component, private juce::Timer
{
public:
    PluginManagerPanel (juce::AudioPluginFormatManager& fmIn, juce::KnownPluginList& list,
                        const juce::File& deadMansPedal, juce::PropertiesFile* propsIn)
        : fm (fmIn), props (propsIn), listComponent (fmIn, list, deadMansPedal, propsIn)
    {
        using namespace juce;
        Dlg::heading (title, "Cartelle da cui leggere i plugin", 17.0f);
        addAndMakeVisible (title);

        for (auto* f : fm.getFormats())
        {
            if (f->getName() != "VST3" && f->getName() != "VST") continue;
            auto* e = entries.add (new Entry());
            e->format = f;
            e->label.setText (f->getName() == "VST3" ? "VST3" : "VST2 (.dll)", dontSendNotification);
            Dlg::heading (e->label, e->label.getText());
            e->paths = std::make_unique<FolderList>();
            e->paths->setPath (props != nullptr ? PluginListComponent::getLastSearchPath (*props, *f) : f->getDefaultLocationsToSearch());
            e->paths->setTooltip ("Aggiungi (+), togli (-) o riordina le cartelle. Le sottocartelle vengono lette automaticamente.");
            e->lastSaved = e->paths->getPath().toString();
            e->scan.setButtonText ("Scansiona " + e->label.getText());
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
        Ui::style (scanAll, "primary");
        scanAll.onClick = [this] { save(); queue.clear(); for (auto* e : entries) queue.add (e); };   // uno alla volta
        addAndMakeVisible (scanAll);

        info.setText ("Le cartelle vengono salvate da sole. Se un plugin manda in crash la scansione, "
                      "al riavvio viene messo nella lista nera automaticamente.", dontSendNotification);
        Dlg::note (info, info.getText());
        addAndMakeVisible (info);
        addAndMakeVisible (listComponent);
        startTimerHz (4);
        setSize (900, 680);
    }

    ~PluginManagerPanel() override { save(); }

    void paint (juce::Graphics& g) override
    {
        for (auto* e : entries) Dlg::drawCard (g, e->card);
        Dlg::drawCard (g, tableCard);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (Dlg::margin);
        auto head = r.removeFromTop (34);
        scanAll.setBounds (head.removeFromRight (150));
        title.setBounds (head);
        r.removeFromTop (Dlg::gap);
        auto folders = r.removeFromTop (198);
        const int n = entries.size(), w = n == 0 ? folders.getWidth() : (folders.getWidth() - Dlg::gap * (n - 1)) / n;
        for (auto* e : entries)
        {
            e->card = e == entries.getLast() ? folders : folders.removeFromLeft (w);
            folders.removeFromLeft (Dlg::gap);
            auto c = e->card.reduced (Dlg::gap);
            auto top = c.removeFromTop (Dlg::buttonH);
            e->scan.setBounds (top.removeFromRight (148));
            top.removeFromRight (8);
            e->reset.setBounds (top.removeFromRight (100));
            e->label.setBounds (top.withTrimmedLeft (2));
            c.removeFromTop (8);
            e->paths->setBounds (c);
        }
        r.removeFromTop (6);
        info.setBounds (r.removeFromTop (24).withTrimmedLeft (2));
        r.removeFromTop (6);
        tableCard = r;
        listComponent.setBounds (r.reduced (Dlg::gap).withTrimmedTop (-6));
    }

private:
    struct Entry
    {
        juce::AudioPluginFormat* format = nullptr;
        juce::Label label;
        std::unique_ptr<juce::FileSearchPathListComponent> paths;
        juce::TextButton scan, reset;
        juce::String lastSaved;
        juce::Rectangle<int> card;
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
    PluginTable listComponent;
    juce::Rectangle<int> tableCard;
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
        : DocumentWindow (title, Dlg::bg, DocumentWindow::closeButton), onClose (std::move (onCloseIn))
    {
        getProperties().set ("bq.secondary", true);
        setLookAndFeel (&look.get());
        setUsingNativeTitleBar (true);
        const int w = content->getWidth() > 0 ? content->getWidth() : 600, h = content->getHeight() > 0 ? content->getHeight() : 400;
        setContentOwned (new ScaledContent (content, w, h, ScaledContent::Mode::fill), true);
        setResizable (true, false);
        setResizeLimits (w / 3, h / 3, 10000, 10000);
        centreWithSize (w, h);
        setWantsKeyboardFocus (true);
        setVisible (true);
        DarkTitleBar::applySecondary (*this);
    }
    ~SimpleWindow() override { clearContentComponent(); setLookAndFeel (nullptr); }

    void paint (juce::Graphics& g) override { Dlg::drawWindow (g, getLocalBounds()); }

    void closeButtonPressed() override { if (onClose) onClose(); }
    /** Esc chiude, come la X. Rimandato: chiudere distrugge la finestra che sta ancora gestendo il tasto. */
    bool keyPressed (const juce::KeyPress& k) override
    {
        if (k != juce::KeyPress::escapeKey) return DocumentWindow::keyPressed (k);
        juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<SimpleWindow> (this)] { if (safe != nullptr) safe->closeButtonPressed(); });
        return true;
    }

private:
    juce::SharedResourcePointer<DialogLookAndFeel> look;
    std::function<void()> onClose;
};

//==============================================================================

//==============================================================================
/** Strato sopra tutta l'app (non prende i clic): gocce e onde d'urto quando si clicca o si trascina,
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
        for (auto& s : sparks)   // gocce: tonde, tirate dalla velocita', che si assottigliano
        {
            const float a = 1.0f - s.t / s.life, d = (1.6f + 3.2f * a) * (0.6f + s.life);
            g.setColour (Sangue::blood);
            g.drawLine ({ s.p - s.v * 0.03f, s.p }, d * 0.45f);
            g.fillEllipse (juce::Rectangle<float> (d, d).withCentre (s.p));
            g.setColour (Sangue::bone.withAlpha (0.8f * a));
            g.fillEllipse (juce::Rectangle<float> (d * 0.3f, d * 0.3f).withCentre (s.p - juce::Point<float> (d, d) * 0.18f));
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
                lg.addColour (0.5, juce::Colour (0xfff8a7b4).withAlpha (0.16f * std::sin (u * juce::MathConstants<float>::pi)));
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
            sparks.push_back ({ p, { std::cos (a) * sp, std::sin (a) * sp - 90.0f }, 0.0f, 0.35f + 0.35f * rng.nextFloat() });
        }
    }
    void wake() { if (! isTimerRunning()) { lastT = juce::Time::getMillisecondCounterHiRes(); startTimerHz (60); } }
    void timerCallback() override
    {
        const double now = juce::Time::getMillisecondCounterHiRes();
        const float dt = (float) juce::jmin (0.05, (now - lastT) * 0.001);
        lastT = now;
        for (auto& s : sparks) { s.t += dt; s.p += s.v * dt; s.v.y += 620.0f * dt; s.v *= 0.97f; }
        for (auto& r : rings) r.t += dt;
        sparks.erase (std::remove_if (sparks.begin(), sparks.end(), [] (const Spark& s) { return s.t >= s.life; }), sparks.end());
        rings.erase (std::remove_if (rings.begin(), rings.end(), [] (const Ring& r) { return r.t >= r.life; }), rings.end());
        if (introOn) { introT += dt; if (introT > 1.3f) introOn = false; }
        repaint();
        if (sparks.empty() && rings.empty() && ! introOn) stopTimer();
    }
};


//==============================================================================
/** Analizzatore al centro: spettro (istantaneo + media), curva morbida o forma d'onda della traccia scelta.
    Passandoci sopra: frequenza, nota e livello. "Picchi": linea dei massimi che scende piano. */
class SpectrumView : public juce::Component, public juce::SettableTooltipClient
{
public:
    static constexpr int fftOrder = 12, fftSize = 1 << fftOrder, numPoints = 220, waveSize = 1024;
    std::function<void (juce::Rectangle<int> screenArea)> onSourceMenu;
    std::function<void (bool)> onPeaksChanged;
    juce::String sourceName { "Master" };
    bool hasSource = true;      // false: non c'e' nessuna traccia da mostrare
    int mode = 1;               // 0 = onda, 1 = spettro, 2 = curva
    bool showPeaks = true;

    SpectrumView()
    {
        spec.assign (numPoints, -110.0f);
        slow.assign (numPoints, -110.0f);
        hold.assign (numPoints, -110.0f);
        holdMs.assign (numPoints, 0.0f);
        setTooltip ("Analizzatore: di base la traccia 1, si cambia dal menu in alto a sinistra");
    }

    void pushFrame (const float* samples, double sr);
    /** Cambio di vista con dissolvenza breve tra i due disegni. */
    void setMode (int m);
    void setPeaks (bool on)
    {
        showPeaks = on;
        std::fill (hold.begin(), hold.end(), -110.0f);
        repaint();
    }

    void paint (juce::Graphics& g) override;
    void resized() override { cross = { -1.0f, -1.0f }; }
    void mouseUp (const juce::MouseEvent& e) override
    {
        for (int k = 0; k < 3; ++k)
            if (modeRect (k).contains (e.position)) { setMode (k); return; }
        if (peaksRect().contains (e.position)) { setPeaks (! showPeaks); if (onPeaksChanged) onPeaksChanged (showPeaks); return; }
        if (sourceRect.contains (e.position) && onSourceMenu)
            onSourceMenu (localAreaToGlobal (sourceRect.toNearestInt()));
    }
    void mouseMove (const juce::MouseEvent& e) override { pointAt (e.position); }
    void mouseDrag (const juce::MouseEvent& e) override { pointAt (e.position); }
    void mouseExit (const juce::MouseEvent&) override   { pointAt ({ -1.0f, -1.0f }); }
    /** Posizione del mouse (anche dagli autotest): comandi in alto o mirino sul grafico. */
    void pointAt (juce::Point<float> p)
    {
        hover = p;
        const int h = hoverIndex();
        setMouseCursor (h >= 0 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
        if (h != hoverShown) { hoverShown = h; repaint (getLocalBounds().removeFromTop (48)); }
        const auto c = plotArea (mode).contains (p) ? p : juce::Point<float> (-1.0f, -1.0f);
        if (c != cross) { cross = c; repaint(); }
    }
    juce::String getTooltip() override
    {
        if (cross.x >= 0.0f) return {};   // sul grafico parla il mirino
        if (hoverIndex() == 4) return "Picchi: linea dei livelli massimi, scende piano";
        return juce::SettableTooltipClient::getTooltip();
    }

private:
    juce::dsp::FFT fft { fftOrder };
    juce::dsp::WindowingFunction<float> window { (size_t) fftSize, juce::dsp::WindowingFunction<float>::hann };
    std::array<float, fftSize * 2> fftData {};
    std::array<float, waveSize> wave {};
    std::vector<float> spec, slow, hold, holdMs;
    std::array<float, fftSize / 2> power {};
    std::array<float, fftSize / 2> tilt {};   // +3 dB/ottava per bin (dipende solo dalla frequenza di campionamento)
    double tiltRate = 0.0, lastFrameMs = 0.0;
    double sampleRate = 48000.0;
    float waveGain = 1.0f;                    // ingrandimento dell'onda (segue il volume con calma)
    bool resting = false;                     // silenzio e curve gia' a fondo scala: niente calcoli ne' ridisegni
    std::array<float, numPoints> shownDb {};  // curva istantanea come disegnata (il punto del mirino ci sta sopra)
    juce::Rectangle<float> sourceRect;
    juce::Point<float> hover { -1.0f, -1.0f }, cross { -1.0f, -1.0f };
    juce::Path line, area;                    // riusati a ogni fotogramma

    static float freqAt (float i) { return 20.0f * std::pow (1000.0f, i / (float) (numPoints - 1)); }   // 20 Hz .. 20 kHz
    juce::Rectangle<float> modeRect (int k) const
    {
        return { (float) getWidth() - 12.0f - (float) (3 - k) * 40.0f, 12.0f, 40.0f, 28.0f };   // un solo controllo a tre posizioni
    }
    juce::Rectangle<float> peaksRect() const   // interruttore dei picchi: non serve nell'onda e non c'e' se manca il posto
    {
        return mode == 0 || getWidth() < 350 ? juce::Rectangle<float>() : juce::Rectangle<float> (modeRect (0).getX() - 8.0f - 62.0f, 12.0f, 62.0f, 28.0f);
    }
    /** Cio' che sta sotto il mouse nell'intestazione: 0..2 modalita', 3 sorgente, 4 picchi, -1 niente. */
    int hoverIndex() const
    {
        for (int k = 0; k < 3; ++k) if (modeRect (k).contains (hover)) return k;
        if (peaksRect().contains (hover)) return 4;
        return sourceRect.contains (hover) ? 3 : -1;
    }
    juce::Rectangle<float> plotArea (int m) const
    {
        return getLocalBounds().toFloat().withTrimmedTop (54.0f).withTrimmedBottom (28.0f).withTrimmedLeft (m == 0 ? 18.0f : 42.0f).withTrimmedRight (18.0f);
    }
    // pannello, intestazione, griglia e scale: disegnati una volta in un'immagine, si rifanno solo se cambia qualcosa
    void renderStatic (float px);
    void drawMode (juce::Graphics& g, int m, float alpha);
    void drawCross (juce::Graphics& g);
    void drawSilence (juce::Graphics& g);
    juce::Image staticLayer, previousLayer;   // previousLayer: solo durante la dissolvenza tra due viste
    float staticScale = 0.0f;
    int staticMode = -1, staticHover = -2, hoverShown = -1, previousMode = 1;
    bool staticPeaks = false;
    double modeChangedMs = 0.0, staticRate = 0.0;
    juce::String staticName;
    static constexpr float floorDb = -96.0f, topDb = 6.0f;
    static constexpr double fadeMs = 140.0;
    float glow = 0.0f;                        // 0..1: livello vero, smussato (alone delle curve)
    static inline const juce::Colour peakColour { 0xffe7bec5 }, averageColour { 0xfff7f1f2 };   // tutto cio' che si misura e' nella famiglia del viola
};

//==============================================================================
class MainComponent;
#include "ChainCard.h"   // FxCard: riquadro di un effetto, disegnato dai suoi dati veri

/** Catena effetti della traccia selezionata, in orizzontale sotto le tracce. */
class ChainStrip : public juce::Component
{
public:
    explicit ChainStrip (MainComponent& o);
    void refresh (Track* t);              // ricostruisce solo se la catena e' cambiata
    void tick (bool running);             // subito dopo refresh: aggiorna i riquadri con i dati degli effetti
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
    juce::int64 signature = 0;
    juce::TextButton chainButton { "Catena effetti" }, addCard { "Aggiungi effetto" };
    /** Contenitore dei riquadri: li ritaglia (scorrendo non passano sopra il titolo) e li unisce con una freccia. */
    struct CardRow : juce::Component
    {
        CardRow() { setInterceptsMouseClicks (false, true); }
        void paint (juce::Graphics& g) override
        {
            for (auto& l : links) Ui::drawIcon (g, "chev-right", l, Palette::textDim.withAlpha (0.7f));
        }
        void paintOverChildren (juce::Graphics& g) override
        {
            // catena piu' lunga dello spazio: barra sottile, si capisce che si scorre con la rotella
            if (contentW <= getWidth()) return;
            const float w = (float) getWidth(), tw = juce::jmax (30.0f, w * w / (float) contentW), x = (w - tw) * (float) scroll / (float) juce::jmax (1, contentW - getWidth());
            g.setColour (Palette::fireOrange.withAlpha (0.85f));
            g.fillRoundedRectangle (juce::Rectangle<float> (x, (float) getHeight() - 3.0f, tw, 3.0f), 1.5f);
        }
        int scroll = 0, contentW = 0;
        std::vector<juce::Rectangle<float>> links;
    } cardRow;
    juce::OwnedArray<FxCard> cards;
    juce::Rectangle<int> cardsArea;
    int scrollX = 0, contentW = 0, tickCount = 0;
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
    static inline bool benchLive = false;     // --test-background: anteprima, ma con i tempi e i segnali del programma vero
    friend struct StripTest;     // foto e prove delle colonne (--test-strips)
    friend struct DialogsTest;   // foto delle finestre secondarie (--test-dialogs)
    void refreshMetersNow() { runFrame (1.0f); }   // prove: un giro da un sessantesimo di secondo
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
    int lastTapUid = -2, tapFresh = 0;
    float tapStall = 0.0f;   // analizzatore: sorgente e campioni nuovi arrivati dalla presa
    uint32_t lastTapWrite = 0;
    Track* analysisSource = nullptr;   // traccia dell'analizzatore (scelta dal suo menu; di base la traccia 1, mai il master)
    double demoPhase = 0.0;
    void updateAnalysis (float ticks);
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
    /** Accende/spegne un effetto dalla sua finestra: stesso passo di annulla dei pulsanti della traccia. */
    void toggleSlotPower (int slotUid);
    juce::String windowPlaceKey (const PluginSlot&, const Track&) const;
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
    void runFrame (float ticks);        // ticks: tempo dall'ultimo giro, in sessantesimi di secondo
    double lastFrameAt = 0.0;
    void updateWatermark (float physicalScale);

    /** Avvisa quando la finestra (o un genitore) torna visibile, per riavviare subito i meter. */
    /** La finestra torna a vedersi: subito a piena velocita', anche se si sta usando altro. Quando sparisce ci pensa il giro dopo. */
    void followWindow() { if (! activity.hidden()) startTimer (16); }
    WindowActivity::Watch activity { *this, [this] { followWindow(); } };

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
    AppLookAndFeel lnf;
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
                     addTrackButton { "Aggiungi traccia" }, audioButton { "Audio" }, pluginsButton { "Plugin" },
                     presetButton { "Preset" }, testButton { "Test L/R" }, zoomButton { "100%" }, lockButton { "Blocca" };
    juce::TextButton projectButton;     // nome del progetto nella barra in alto: clic = menu del progetto
    StudioLookAndFeel::TitleBarButton minButton { 1 }, maxButton { 2 }, closeButton { 4 };   // pulsanti della finestra
    juce::ComponentDragger windowDragger;   // la barra in alto sposta la finestra (niente barra del titolo di Windows)
    bool draggingWindow = false;
    bool locked = false;
    float statusTicks = 30.0f;   // il primo giro aggiorna subito la barra di stato
    static constexpr int toolbarHeight = 40, statusBarHeight = 30;
    static constexpr int addRowW = 34;               // colonna "aggiungi traccia"
    static constexpr int margin = 8, panelGap = 6;   // bordo della finestra e spazio tra i pannelli
    std::vector<int> toolbarSeparators;   // x dei separatori tra i gruppi della barra (calcolate in resized)
    juce::Rectangle<int> statusBarArea;
    juce::Label statusLabel, titleLabel;
    StatusPills cpuLabel;
    juce::TextButton configureAudioButton { "Configura audio" };
    juce::TextButton emptyAddButton { "Aggiungi traccia" }, emptyOpenButton { "Apri un progetto" };   // progetto senza tracce
    juce::Rectangle<int> emptyArea;
    void paintEmptyProject (juce::Graphics&);
    void paintEmptyText (juce::Graphics&);
    void updatePrimary();   // un solo pulsante pieno per volta: quello del prossimo passo da fare
    juce::Rectangle<int> noDeviceArea;
    bool showNoDeviceBanner = false;
    juce::TextButton addRowButton { "Aggiungi traccia" };
    Sangue::Ready emptyUnder, emptyAbove;
    Sangue::Vita vein { *this }, emptyVein { *this };   // sangue della barra in alto (con il cuore al posto del logo) e del progetto vuoto
    juce::Image watermark, watermarkScaled;   // filigrana gia' alla dimensione di disegno
    juce::Image backdrop;                  // sfondo con le onde, disegnato una volta per dimensione
    float backdropScale = 0.0f;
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
    RoundTooltipWindow tooltips { this, 600 };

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
    /** Effetti della traccia che ne ha di piu' (master compreso): da qui dipende quanto spazio va ai fader di tutte le colonne. */
    int maxFxCount() const;
    void fxCountChanged (const TrackRow& changed);
    void redoLast();
private:
    void setDeviceStatus (const juce::String&);
    juce::String deviceStatus;
    juce::uint32 statusRestoreAt = 0;
public:
private:
    juce::uint32 undoUntil = 0;
    void showToast (bool);   // nella barra di stato, al posto del messaggio del dispositivo: non copre fader ne' catena
    struct UndoToast : juce::Component
    {
        UndoToast()
        {
            addAndMakeVisible (text);
            addAndMakeVisible (button);
            text.setFont (juce::FontOptions (13.0f));
            text.setColour (juce::Label::textColourId, Palette::text);
            setOpaque (false);
            button.setColour (juce::TextButton::textColourOffId, Palette::fireOrange.brighter (0.25f));   // un solo pulsante pieno per volta: non e' questo
        }
        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat().reduced (0.5f);
            g.setColour (juce::Colour (0xff232021));
            g.fillRoundedRectangle (r, Ui::controlRadius);
            g.setColour (Ui::hairline (0.16f));
            g.drawRoundedRectangle (r, Ui::controlRadius, 1.0f);
        }
        void resized() override
        {
            auto r = getLocalBounds().reduced (2, 2);
            button.setBounds (r.removeFromRight (124));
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
    int shownMaxFx = -1;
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
