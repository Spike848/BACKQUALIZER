#pragma once

#include "NumberFont.h"
#include "Sangue.h"
#include <JuceHeader.h>

// Tema "sangue": nero quasi pieno, rosso sangue, osso. I nomi vecchi (fire*, violet) restano per non toccare ogni riga.
namespace Palette
{
    // contrasti pensati per la leggibilita' (testo secondario >= 7:1 sul fondo)
    // stile "terminale": nero, testo bianco, bordi sottili grigi, angoli vivi
    const juce::Colour background   { 0xff0a0a0a };
    const juce::Colour panel        { 0xff141313 };
    const juce::Colour panelLight   { 0xff201d1d };
    const juce::Colour outline      { 0xff302b2c };
    const juce::Colour violet       { 0xffe0405a };   // rosso vivo: cio' che si misura e il master
    const juce::Colour text         { 0xffffffff };
    const juce::Colour textDim      { 0xffa0a0a0 };
    const juce::Colour focus        { 0xffffd34d };   // anello di focus da tastiera: giallo, l'unico
    const juce::Colour accent       { 0xffdc1f3a };   // rosso sangue
    const juce::Colour fireRed      { 0xffb8182f };
    const juce::Colour fireOrange   { 0xfff4475f };
    const juce::Colour fireYellow   { 0xffff93ae };
    const juce::Colour warning      { 0xffffc21f };   // avvisi: ambra, per non confonderli con il tema
    const juce::Colour mute         { 0xffff8a1e };   // arancio: traccia muta o errore, si stacca dal rosso del tema
    const juce::Colour solo         { 0xfff5c400 };   // giallo: solo
    const juce::Colour danger       { 0xffff2020 };

    inline juce::Colour trackColour (int i)
    {
        static const juce::uint32 cols[] = { 0xffdc1f3a, 0xffff93ae, 0xfffff3ec, 0xfff4475f,
                                             0xff94142b, 0xffd28995, 0xffb8182f, 0xffffc4cf };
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
    // un solo sistema di misure per la finestra principale: margini, raggi, bordi a riposo
    constexpr float panelRadius = 12.0f, controlRadius = 7.0f;
    constexpr float stripRadius = 9.0f, slotRadius = 5.0f;   // colonne del mixer e righe degli effetti: meno importanti, angoli piu' piccoli
    inline juce::Colour hairline (float a = 0.075f)              { return juce::Colours::white.withAlpha (a); }
    inline juce::Colour controlFill()                            { return juce::Colour (0xff252222); }

    /** Pannello a riposo: superficie scura e bordo sottile neutro (l'alone resta alle cose attive). */
    inline void drawPanel (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour top = juce::Colour (0xf01c1919), juce::Colour bottom = juce::Colour (0xf0110f0f), bool wet = true)
    {
        g.setGradientFill (juce::ColourGradient (top, 0.0f, r.getY(), bottom, 0.0f, r.getBottom(), false));
        g.fillRoundedRectangle (r, panelRadius);
        if (wet) Sangue::dried (g, r, 5.2f, panelRadius, 0.95f, 4.2f);
        g.setColour (hairline());
        g.drawRoundedRectangle (r.reduced (0.5f), panelRadius, 1.0f);
    }

    /** "primary" (azione principale), "ghost" (trasparente, appare al passaggio), "pill" (interruttore tondo), "chip" (effetto). */
    inline void style (juce::Component& c, const char* s)       { c.getProperties().set ("bq.style", s); }
    inline void icon (juce::Component& c, const char* name)     { c.getProperties().set ("bq.icon", name); }
    inline juce::String styleOf (const juce::Component& c)       { return c.getProperties()["bq.style"].toString(); }

    /** Testo con numeri: cifre, unita' e sigle in Bahnschrift (numberFont), parole in Segoe UI. Allineato a sinistra;
        restituisce la larghezza (g nullo: solo misura). Se non ci sta, l'ultima parte finisce con "...". */
    inline float readout (juce::Graphics* g, const juce::String& text, juce::Rectangle<float> r, float h, bool strong = false)
    {
        static const juce::StringArray units { "dB", "Hz", "kHz", "ms", "cent", "CPU", "smp", "semitoni" };
        const juce::Font words (strong ? juce::FontOptions (h, juce::Font::bold) : juce::FontOptions (h)), nums (numberFont (h * 0.92f, strong));   // a pari altezza Bahnschrift e' piu' grande: cosi' cifre e parole si pareggiano
        const auto tokens = juce::StringArray::fromTokens (text, " ", "");
        const float space = h * 0.27f;
        const float drop = (words.getAscent() - words.getDescent() - nums.getAscent() + nums.getDescent()) * 0.5f;   // stessa linea di base
        float x = 0.0f;
        for (int i = 0; i < tokens.size(); ++i)
        {
            const auto& t = tokens[i];
            if (t.isEmpty()) { x += space; continue; }
            const bool num = t.containsAnyOf ("0123456789") || units.contains (t.trimCharactersAtEnd (",:"));
            const auto& f = num ? nums : words;
            const float w = juce::GlyphArrangement::getStringWidth (f, t) + 0.5f;
            if (g != nullptr && x < r.getWidth())
            {
                g->setFont (f);
                g->drawText (t, juce::Rectangle<float> (r.getX() + x, r.getY() + (num ? drop : 0.0f), juce::jmin (w + 1.5f, r.getWidth() - x), r.getHeight()), juce::Justification::centredLeft, w > r.getWidth() - x + 0.5f);
            }
            x += w + (i + 1 < tokens.size() ? space : 0.0f);
        }
        return x;
    }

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
        else if (name == "note")    // nota musicale
        {
            p.addEllipse (Rectangle<float> (P (0.16f, 0.62f), P (0.44f, 0.86f)));
            p.addEllipse (Rectangle<float> (P (0.56f, 0.52f), P (0.84f, 0.76f)));
            line (0.43f, 0.74f, 0.43f, 0.2f); line (0.83f, 0.64f, 0.83f, 0.1f);
            line (0.43f, 0.2f, 0.83f, 0.1f); line (0.43f, 0.32f, 0.83f, 0.22f);
        }
        else if (name == "crown")   // corona (master)
        {
            p.startNewSubPath (P (0.14f, 0.78f)); p.lineTo (P (0.1f, 0.3f)); p.lineTo (P (0.33f, 0.52f)); p.lineTo (P (0.5f, 0.2f));
            p.lineTo (P (0.67f, 0.52f)); p.lineTo (P (0.9f, 0.3f)); p.lineTo (P (0.86f, 0.78f)); p.closeSubPath();
        }
        else if (name == "wave")    // forma d'onda
        {
            p.startNewSubPath (P (0.05f, 0.5f));
            for (int i = 1; i <= 24; ++i)
            {
                const float t = (float) i / 24.0f, env = std::sin (t * MathConstants<float>::pi);
                p.lineTo (P (0.05f + 0.9f * t, 0.5f + 0.36f * env * std::sin (t * 30.0f)));
            }
        }
        else if (name == "bars")    // barre dello spettro
        {
            const float hs[] = { 0.35f, 0.6f, 0.85f, 0.5f, 0.7f };
            for (int i = 0; i < 5; ++i) line (0.18f + 0.16f * (float) i, 0.88f, 0.18f + 0.16f * (float) i, 0.88f - 0.7f * hs[i]);
        }
        else if (name == "curve")   // curva morbida
        {
            p.startNewSubPath (P (0.08f, 0.72f));
            p.cubicTo (P (0.35f, 0.72f), P (0.4f, 0.28f), P (0.62f, 0.3f));
            p.cubicTo (P (0.78f, 0.32f), P (0.82f, 0.5f), P (0.94f, 0.42f));
        }
        else if (name == "power")   // accensione
        {
            p.addCentredArc (P (0.5f, 0.55f).x, P (0.5f, 0.55f).y, s * 0.32f, s * 0.32f, 0.0f, 0.6f, MathConstants<float>::twoPi - 0.6f, true);
            line (0.5f, 0.12f, 0.5f, 0.5f);
        }
        else if (name == "chain")   // anelli di catena
        {
            p.addRoundedRectangle (Rectangle<float> (P (0.08f, 0.36f), P (0.58f, 0.64f)), s * 0.14f);
            p.addRoundedRectangle (Rectangle<float> (P (0.42f, 0.36f), P (0.92f, 0.64f)), s * 0.14f);
        }
        else if (name == "mic")     // microfono: capsula, archetto e asta
        {
            p.addRoundedRectangle (Rectangle<float> (P (0.36f, 0.08f), P (0.64f, 0.58f)), s * 0.14f);
            p.startNewSubPath (P (0.22f, 0.44f));
            p.cubicTo (P (0.22f, 0.82f), P (0.78f, 0.82f), P (0.78f, 0.44f));
            line (0.5f, 0.72f, 0.5f, 0.92f); line (0.34f, 0.92f, 0.66f, 0.92f);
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
        else if (name == "muted")   // altoparlante barrato
        {
            p.startNewSubPath (P (0.1f, 0.38f)); p.lineTo (P (0.28f, 0.38f)); p.lineTo (P (0.5f, 0.18f)); p.lineTo (P (0.5f, 0.82f));
            p.lineTo (P (0.28f, 0.62f)); p.lineTo (P (0.1f, 0.62f)); p.closeSubPath();
            line (0.66f, 0.37f, 0.92f, 0.63f); line (0.92f, 0.37f, 0.66f, 0.63f);
        }
        else if (name == "pause")   { line (0.36f, 0.22f, 0.36f, 0.78f); line (0.64f, 0.22f, 0.64f, 0.78f); }
        else if (name == "warning") // triangolo con punto esclamativo
        {
            p.startNewSubPath (P (0.5f, 0.12f)); p.lineTo (P (0.93f, 0.86f)); p.lineTo (P (0.07f, 0.86f)); p.closeSubPath();
            line (0.5f, 0.4f, 0.5f, 0.6f); line (0.5f, 0.73f, 0.5f, 0.735f);
        }
        else if (name == "chev-right") { p.startNewSubPath (P (0.38f, 0.2f)); p.lineTo (P (0.68f, 0.5f)); p.lineTo (P (0.38f, 0.8f)); }
        else if (name == "chev-down")  { p.startNewSubPath (P (0.2f, 0.36f)); p.lineTo (P (0.5f, 0.66f)); p.lineTo (P (0.8f, 0.36f)); }
        else if (name == "dot")        { p.addEllipse (r.reduced (s * 0.3f)); fill = true; }

        g.setColour (c);
        if (fill) g.fillPath (p);
        else      g.strokePath (p, PathStrokeType (lw, PathStrokeType::curved, PathStrokeType::rounded));
    }
}

bool bqReduceMotion();   // WinUtil.cpp: animazioni disattivate nelle impostazioni di Windows

namespace Ui
{
    /** Passaggi morbidi (circa un decimo di secondo) tra gli stati di un controllo: passaggio del mouse, premuto, acceso.
        Il valore attuale sta nelle proprieta' del componente; il timer gira solo finche' qualcosa sta cambiando.
        Un componente non visibile (foto dei test, finestra nella tray) prende subito il valore finale. */
    class SoftAnimator : private juce::Timer, private juce::DeletedAtShutdown
    {
    public:
        static float value (juce::Component& c, const juce::Identifier& id, float target)
        {
            auto& p = c.getProperties();
            const auto* v = p.getVarPointer (id);
            const float cur = v != nullptr ? (float) (double) *v : target;
            if (v != nullptr && cur == target) return target;
            if (v == nullptr || ! c.isShowing() || bqReduceMotion()) { p.set (id, (double) target); return target; }
            if (instance() == nullptr) instance() = new SoftAnimator();
            instance()->add (c, id, target);
            return cur * cur * (3.0f - 2.0f * cur);
        }
        /** Animazioni in corso (solo per i test). */
        static int numRunning() { return instance() != nullptr && instance()->isTimerRunning() ? (int) instance()->items.size() : 0; }

    private:
        SoftAnimator() = default;
        ~SoftAnimator() override { instance() = nullptr; }
        static SoftAnimator*& instance() { static SoftAnimator* a = nullptr; return a; }

        struct Item { juce::Component::SafePointer<juce::Component> c; juce::Identifier id; float target; };
        std::vector<Item> items;

        void add (juce::Component& c, const juce::Identifier& id, float target)
        {
            for (auto& i : items) if (i.c == &c && i.id == id) { i.target = target; return; }
            items.push_back ({ &c, id, target });
            if (! isTimerRunning()) startTimerHz (60);
        }
        void timerCallback() override
        {
            constexpr float step = 1.0f / 7.0f;
            for (size_t k = 0; k < items.size();)
            {
                auto& i = items[k];
                bool done = i.c == nullptr;
                if (! done)
                {
                    const float cur = (float) (double) i.c->getProperties()[i.id];
                    const float next = cur < i.target ? juce::jmin (i.target, cur + step) : juce::jmax (i.target, cur - step);
                    i.c->getProperties().set (i.id, (double) next);
                    i.c->repaint();
                    done = next == i.target;
                }
                if (done) items.erase (items.begin() + (std::ptrdiff_t) k); else ++k;
            }
            if (items.empty()) stopTimer();
        }
    };

    /** Stato 0..1 di un controllo: sfumato se ha la proprieta' "bq.soft" (colonne del mixer), altrimenti immediato. */
    inline float soft (juce::Component& c, const juce::Identifier& id, bool on)
    {
        static const juce::Identifier flag ("bq.soft");
        return c.getProperties().contains (flag) ? SoftAnimator::value (c, id, on ? 1.0f : 0.0f) : (on ? 1.0f : 0.0f);
    }
    inline const juce::Identifier softHover { "bq.sHover" }, softDown { "bq.sDown" }, softOn { "bq.sOn" };
    inline const juce::Identifier audioLight { "bq.light" };   // 0..1: livello audio che accende un controllo (0 = silenzio, spento)
    inline float lightOf (const juce::Component& c) { const auto* v = c.getProperties().getVarPointer (audioLight); return v != nullptr ? (float) (double) *v : 0.0f; }

    /** Colore di un livello in dB: viola = misura. Calmo nell'uso normale, piu' chiaro verso -6, rosso solo sopra 0. */
    inline juce::Colour levelColour (float db)
    {
        struct Stop { float db; juce::uint32 c; };
        static const Stop s[] = { { -60.0f, 0xff560f20 }, { -36.0f, 0xff94142b }, { -18.0f, 0xffdc1f3a }, { -9.0f, 0xfff4475f }, { -5.0f, 0xffff93ae }, { 0.0f, 0xfffff3ec } };
        if (db >= 0.0f) return Palette::warning;   // sopra lo zero: giallo, l'unico colore che non e' sangue
        if (db <= s[0].db) return juce::Colour (s[0].c);
        for (size_t i = 1; i < std::size (s); ++i)
            if (db < s[i].db) return juce::Colour (s[i - 1].c).interpolatedWith (juce::Colour (s[i].c), (db - s[i - 1].db) / (s[i].db - s[i - 1].db));
        return juce::Colour (s[std::size (s) - 1].c);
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
        setDefaultSansSerifTypefaceName ("Segoe UI");   // stesso carattere degli effetti
        setColour (juce::TextButton::buttonColourId, Palette::panelLight);
        setColour (juce::TextButton::buttonOnColourId, Palette::accent);
        setColour (juce::TextButton::textColourOffId, Palette::text);
        setColour (juce::ComboBox::backgroundColourId, Palette::background);
        setColour (juce::ComboBox::outlineColourId, Palette::outline);
        setColour (juce::ComboBox::arrowColourId, Palette::textDim);
        setColour (juce::Slider::trackColourId, Palette::textDim);
        setColour (juce::Slider::backgroundColourId, juce::Colour (0xff050304));
        setColour (juce::Slider::thumbColourId, juce::Colour (0xfffff3ec));
        setColour (juce::Slider::rotarySliderFillColourId, Palette::text);
        setColour (juce::Slider::rotarySliderOutlineColourId, juce::Colour (0xff050304));
        setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        setColour (juce::Slider::textBoxTextColourId, Palette::text);
        setColour (juce::Label::textColourId, Palette::text);
        setColour (juce::PopupMenu::backgroundColourId, Palette::panel);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, Palette::fireOrange);
        setColour (juce::PopupMenu::highlightedTextColourId, juce::Colours::black);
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
    juce::Font getComboBoxFont (juce::ComboBox& b) override { return juce::Font (juce::FontOptions (juce::jmin (13.0f, (float) b.getHeight() * 0.62f))); }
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
        g.setGradientFill (juce::ColourGradient (Palette::panelLight.brighter (0.1f), 0.0f, 0.0f, Palette::panel, 0.0f, r.getBottom(), false));
        g.fillRoundedRectangle (r, 6.0f);
        g.setColour (Palette::fireOrange.withAlpha (0.85f));
        g.drawRoundedRectangle (r.reduced (0.5f), 6.0f, 1.2f);
        layoutTooltipText (text, Palette::text).draw (g, r.reduced (10.0f, 7.0f));
    }

    void getIdealPopupMenuItemSize (const juce::String& text, bool isSeparator, int standardHeight, int& w, int& h) override
    {
        LookAndFeel_V4::getIdealPopupMenuItemSize (text, isSeparator, standardHeight, w, h);
        if (! isSeparator) h = juce::jmax (h, 28);
    }

    static float jmaxf (float a, float b) { return juce::jmax (a, b); }

    static void drawFocusRing (juce::Graphics& g, juce::Rectangle<float> r, float /*radius*/)
    {
        g.setColour (Palette::focus.withAlpha (0.85f));
        g.drawRoundedRectangle (r.reduced (1.0f), 6.0f, 2.0f);
    }

    void drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool highlighted, bool) override
    {
        const float h = (float) b.getHeight();
        const float box = juce::jmin (18.0f, h - 6.0f);
        auto tick = juce::Rectangle<float> (4.0f, (h - box) * 0.5f, box, box);
        const bool on = b.getToggleState();
        if (on) { g.setGradientFill (Palette::fireGradient (tick, true)); g.fillRoundedRectangle (tick, 4.0f); }
        else    { g.setColour (juce::Colour (0xff0d0a0b)); g.fillRoundedRectangle (tick, 4.0f); }
        g.setColour (on ? b.findColour (juce::ToggleButton::tickColourId).brighter (0.2f)
                        : (highlighted ? Palette::textDim : Palette::outline.brighter (0.4f)));
        g.drawRoundedRectangle (tick, 4.0f, 1.5f);
        if (on)
        {
            juce::Path p;
            p.startNewSubPath (tick.getX() + box * 0.24f, tick.getCentreY());
            p.lineTo (tick.getX() + box * 0.43f, tick.getBottom() - box * 0.27f);
            p.lineTo (tick.getRight() - box * 0.22f, tick.getY() + box * 0.27f);
            g.setColour (juce::Colour (0xff120d0e));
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
        g.setColour (over || down ? Palette::fireOrange.withAlpha (0.8f) : Palette::outline.brighter (0.6f));
        g.fillRoundedRectangle (thumb, juce::jmin (thumb.getWidth(), thumb.getHeight()) * 0.5f);
    }

    //==============================================================================
    // barra del titolo della finestra principale (disegnata da noi): logo, nome, progetto con menu, pulsanti a destra
    struct TitleBarButton : juce::Button
    {
        explicit TitleBarButton (int t) : juce::Button (t == 4 ? "Chiudi" : t == 2 ? "Massimizza" : "Riduci a icona"), type (t) {}
        int type;   // 1 = riduci, 2 = massimizza, 4 = chiudi (come DocumentWindow::TitleBarButtons)
        void paintButton (juce::Graphics& g, bool over, bool down) override
        {
            auto r = getLocalBounds().toFloat().reduced (3.0f, 4.0f);
            if (type == 4 && (over || down))   // a riposo e' neutro come gli altri due: rosso solo al passaggio
            {
                g.setColour (down ? Palette::fireRed.darker (0.2f) : Palette::fireRed);
                g.fillRoundedRectangle (r, 7.0f);
            }
            else if (over || down)
            {
                g.setColour (juce::Colours::white.withAlpha (down ? 0.14f : 0.08f));
                g.fillRoundedRectangle (r, 7.0f);
            }
            const auto c = r.getCentre();
            g.setColour (juce::Colours::white.withAlpha (over ? 1.0f : 0.78f));
            if (type == 1) g.fillRect (juce::Rectangle<float> (12.0f, 1.4f).withCentre (c));
            else if (type == 2)
            {
                auto* tlw = dynamic_cast<juce::ResizableWindow*> (getTopLevelComponent());
                if (tlw != nullptr && (tlw->isFullScreen() || tlw->isKioskMode() || (bool) tlw->getProperties()["bq.maximised"]))
                {
                    g.drawRect (juce::Rectangle<float> (9.0f, 9.0f).withCentre (c.translated (-1.5f, 1.5f)), 1.3f);
                    g.drawLine (c.x - 3.0f + 1.5f, c.y - 6.0f + 1.5f, c.x + 6.0f - 1.5f + 1.5f, c.y - 6.0f + 1.5f, 1.3f);
                    g.drawLine (c.x + 4.5f + 1.5f, c.y - 6.0f + 1.5f, c.x + 4.5f + 1.5f, c.y + 3.0f - 1.5f + 1.5f, 1.3f);
                }
                else g.drawRect (juce::Rectangle<float> (11.0f, 11.0f).withCentre (c), 1.3f);
            }
            else
            {
                g.drawLine (c.x - 5.5f, c.y - 5.5f, c.x + 5.5f, c.y + 5.5f, 1.6f);
                g.drawLine (c.x + 5.5f, c.y - 5.5f, c.x - 5.5f, c.y + 5.5f, 1.6f);
            }
        }
    };
    juce::Button* createDocumentWindowButton (int buttonType) override
    {
        auto* b = new TitleBarButton (buttonType);
        b->setTooltip (b->getName());
        return b;
    }
    void positionDocumentWindowButtons (juce::DocumentWindow&, int titleBarX, int titleBarY, int titleBarW, int titleBarH,
                                        juce::Button* minimiseButton, juce::Button* maximiseButton, juce::Button* closeButton, bool) override
    {
        int x = titleBarX + titleBarW - 4;
        for (auto* b : { closeButton, maximiseButton, minimiseButton })
            if (b != nullptr) { x -= 46; b->setBounds (x, titleBarY, 46, titleBarH); x -= 2; }
    }
    void drawDocumentWindowTitleBar (juce::DocumentWindow& w, juce::Graphics& g, int width, int height,
                                     int, int, const juce::Image* icon, bool) override
    {
        const auto b = juce::Rectangle<float> (0.0f, 0.0f, (float) width, (float) height);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff181516), 0.0f, 0.0f, juce::Colour (0xff0f0d0e), 0.0f, (float) height, false));
        g.fillRect (b);
        g.setGradientFill (juce::ColourGradient (Palette::violet.withAlpha (0.28f), (float) width * 0.8f, 0.0f, Palette::violet.withAlpha (0.0f), (float) width * 0.45f, (float) height * 2.0f, true));
        g.fillRect (b);
        g.setColour (juce::Colours::white.withAlpha (0.06f));
        g.fillRect (b.withTop ((float) height - 1.0f));

        float x = 12.0f;
        static const juce::Image titleLogo = juce::ImageCache::getFromMemory (BinaryData::cuore_png, BinaryData::cuore_pngSize);
        juce::ignoreUnused (icon);
        if (titleLogo.isValid())
        {
            g.setOpacity (1.0f);   // JUCE abbassa l'opacita' quando la finestra non e' attiva
            g.drawImage (titleLogo, juce::Rectangle<float> (x, ((float) height - 22.0f) * 0.5f, 22.0f, 22.0f), juce::RectanglePlacement::centred);
            x += 30.0f;
        }
        // nome finestra: "BACKQUALIZER  -  progetto *"
        const auto full = w.getName();
        const auto app = full.upToFirstOccurrenceOf ("  -  ", false, false);
        const auto proj = full.fromFirstOccurrenceOf ("  -  ", false, false);
        const juce::Font bold (juce::FontOptions (14.0f, juce::Font::bold)), reg (juce::FontOptions (14.0f));
        g.setFont (bold);
        g.setColour (Palette::text);
        const float aw = juce::GlyphArrangement::getStringWidth (bold, app);
        g.drawText (app, juce::Rectangle<float> (x, 0.0f, aw + 2.0f, (float) height), juce::Justification::centredLeft, false);
        x += aw + 8.0f;
        w.getProperties().remove ("bq.menuX0");
        if (proj.isNotEmpty())
        {
            g.setColour (Palette::fireOrange);
            g.fillEllipse (juce::Rectangle<float> (4.0f, 4.0f).withCentre ({ x + 2.0f, (float) height * 0.5f }));
            x += 12.0f;
            const float x0 = x - 4.0f;
            g.setFont (reg);
            g.setColour (Palette::text.withAlpha (0.92f));
            const float pw = juce::jmin ((float) width * 0.4f, juce::GlyphArrangement::getStringWidth (reg, proj) + 2.0f);
            g.drawText (proj, juce::Rectangle<float> (x, 0.0f, pw, (float) height), juce::Justification::centredLeft, true);
            x += pw + 6.0f;
            juce::Path chev;   // freccia: clic = menu del progetto
            chev.startNewSubPath (x, (float) height * 0.5f - 2.0f);
            chev.lineTo (x + 4.0f, (float) height * 0.5f + 2.0f);
            chev.lineTo (x + 8.0f, (float) height * 0.5f - 2.0f);
            g.setColour (Palette::fireOrange);
            g.strokePath (chev, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            w.getProperties().set ("bq.menuX0", (double) x0);
            w.getProperties().set ("bq.menuX1", (double) (x + 14.0f));
        }
    }
    void drawResizableWindowBorder (juce::Graphics& g, int w, int h, const juce::BorderSize<int>&, juce::ResizableWindow& win) override
    {
        if (win.isFullScreen()) return;
        g.setGradientFill (juce::ColourGradient (Palette::fireOrange.withAlpha (0.35f), 0.0f, 0.0f, Palette::violet.withAlpha (0.5f), (float) w, (float) h, false));
        g.drawRect (0, 0, w, h, 1);
    }

    /** Ingresso o uscita accorciati alla larghezza w: si taglia il nome del dispositivo, mai il canale ne' "assente"
        (il nome intero e' nel suggerimento e nel menu). */
    static juce::String routeText (const juce::String& t, const juce::Font& f, float w)
    {
        auto fits = [&] (const juce::String& s) { return juce::GlyphArrangement::getStringWidth (f, s) <= w + 0.5f; };
        if (fits (t)) return t;
        if (t == "Nessun ingresso") return "Nessuno";
        const bool gone = t.endsWith (" assente");
        const auto body = gone ? t.dropLastCharacters (8) : t.upToFirstOccurrenceOf (" (", false, false);
        const bool plain = body.startsWith ("In ") || body.startsWith ("Out ");
        if (plain || ! (gone || body.contains ("  ")))
        {
            juce::StringArray options { gone ? t : t.upToFirstOccurrenceOf (")", true, false), body + (gone ? " assente" : "") };
            if (gone) { options.add (body.fromFirstOccurrenceOf (" ", false, false) + " assente"); options.add ("Assente"); }
            for (auto& o : options) if (fits (o)) return o;
        }
        const auto tail = gone ? juce::String (" assente") : body.contains ("  ") ? "  " + body.fromLastOccurrenceOf ("  ", false, false) : juce::String();
        const auto device = body.contains ("  ") ? body.upToLastOccurrenceOf ("  ", false, false) : body;
        if (fits (device + tail)) return device + tail;
        for (int n = device.length() - 1; n >= 3; --n)
            if (const auto s = device.substring (0, n).trimEnd() + "..." + tail; fits (s)) return s;
        return gone ? juce::String ("Assente") : tail.trim();
    }

    /** Etichette della barra di stato: il testo diviso da "  |  " diventa una fila di voci ben spaziate. */
    void drawLabel (juce::Graphics& g, juce::Label& l) override
    {
        if (auto* box = dynamic_cast<juce::ComboBox*> (l.getParentComponent()); box != nullptr && box->getProperties().contains ("bq.route"))
        {
            const auto r = l.getBorderSize().subtractedFrom (l.getLocalBounds()).toFloat();
            const auto f = l.getFont();
            g.setFont (f);
            g.setColour (l.findColour (juce::Label::textColourId).withMultipliedAlpha (l.isEnabled() ? 1.0f : 0.5f));
            g.drawText (routeText (l.getText(), f, r.getWidth()), r.withWidth (r.getWidth() + 2.0f), juce::Justification::centredLeft, false);
            return;
        }
        if (l.getProperties().contains ("bq.value")) { drawValueLabel (g, l); return; }
        if (! l.getProperties().contains ("bq.pills")) { LookAndFeel_V4::drawLabel (g, l); return; }
        // testo semplice, le voci separate solo dallo spazio
        float x = 0.0f;
        const float h = (float) l.getHeight(), w = (float) l.getWidth();
        const auto col = l.findColour (juce::Label::textColourId);
        if (l.getProperties().contains ("bq.accent") && l.getText().isNotEmpty())
        {
            Ui::drawIcon (g, "save", { 0.0f, (h - 13.0f) * 0.5f, 13.0f, 13.0f }, Palette::fireOrange);
            x = 20.0f;
        }
        for (auto part : juce::StringArray::fromTokens (l.getText(), "|", ""))
        {
            part = part.trim();
            if (part.isEmpty() || w - x < 30.0f) continue;
            g.setColour (col);
            x += Ui::readout (&g, part, { x, 0.0f, w - x, h }, 12.5f) + 22.0f;
        }
    }

    /** Valore di fader e pan: a riposo solo testo, al passaggio si capisce che si puo' scrivere, durante il trascinamento
        diventa piu' grande e acceso; mentre si scrive e' un campo con il bordo arancio. */
    static void drawValueLabel (juce::Graphics& g, juce::Label& l)
    {
        auto r = l.getLocalBounds().toFloat().reduced (0.5f);
        if (l.isBeingEdited())
        {
            g.setColour (juce::Colour (0xff0c0b0b));
            g.fillRoundedRectangle (r, 5.0f);
            g.setColour (Palette::fireOrange);
            g.drawRoundedRectangle (r.reduced (0.5f), 5.0f, 1.2f);
            return;
        }
        auto* s = dynamic_cast<juce::Slider*> (l.getParentComponent());
        const float drag = Ui::soft (l, Ui::softDown, s != nullptr && s->getThumbBeingDragged() >= 0);
        const float over = Ui::soft (l, Ui::softHover, l.isEnabled() && l.isMouseOver());
        const auto f = numberFont (13.0f + 1.0f * drag, drag > 0.5f);
        const auto text = l.getText();
        if (drag > 0.0f || over > 0.0f)
        {
            const float w = juce::jmin (r.getWidth(), juce::GlyphArrangement::getStringWidth (f, text) + 10.0f);
            const auto pill = r.withSizeKeepingCentre (w, r.getHeight());
            g.setColour (juce::Colours::white.withAlpha (0.08f * over * (1.0f - drag)));
            g.fillRoundedRectangle (pill, 5.0f);
            g.setColour (Palette::fireOrange.withAlpha (0.26f * drag));
            g.fillRoundedRectangle (pill, 5.0f);
            g.setColour (Ui::hairline (0.16f * over).interpolatedWith (Palette::fireOrange.withAlpha (0.9f), drag));
            g.drawRoundedRectangle (pill.reduced (0.5f), 5.0f, 1.0f);
        }
        g.setColour (l.findColour (juce::Label::textColourId).withMultipliedAlpha (l.isEnabled() ? 1.0f : 0.6f));
        g.setFont (f);
        g.drawFittedText (text, l.getLocalBounds(), juce::Justification::centred, 1, 0.8f);
    }

    /** Riempimento dei controlli: superficie quasi piatta (sfumatura verticale appena accennata). */
    static void glossyFill (juce::Graphics& g, juce::Rectangle<float> r, float radius, juce::Colour c, float hover, float down)
    {
        const auto base = c.brighter (0.12f * hover * (1.0f - down)).darker (0.12f * down);
        g.setGradientFill (juce::ColourGradient (base.brighter (0.05f), r.getX(), r.getY(), base.darker (0.10f), r.getX(), r.getBottom(), false));
        g.fillRoundedRectangle (r, radius);
    }

    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& bg,
                               bool highlighted, bool down) override
    {
        // un solo sistema: stessa altezza, stesso raggio, superfici piatte e bordo sottile.
        // Il colore pieno e' riservato a cio' che e' acceso; al passaggio il bordo diventa arancio.
        const auto style = Ui::styleOf (b);
        auto r = b.getLocalBounds().toFloat().reduced (0.5f);
        const float radius = style == "chip" ? Ui::slotRadius : juce::jmin (Ui::controlRadius, r.getHeight() * 0.34f);
        const bool on = b.getToggleState();
        const bool en = b.isEnabled();
        const bool hot = (highlighted || down) && en;
        const auto onCol = b.findColour (juce::TextButton::buttonOnColourId);
        const float fHot = Ui::soft (b, Ui::softHover, hot), fDown = Ui::soft (b, Ui::softDown, down && en), fOn = Ui::soft (b, Ui::softOn, on);

        if (style == "primary")
        {
            // azione principale: fuoco pieno, senza riflessi
            const float br = down ? -0.1f : (hot ? 0.18f : 0.0f);
            auto tone = [br] (juce::Colour c) { return br < 0.0f ? c.darker (-br) : c.brighter (br); };
            juce::ColourGradient fg (tone (juce::Colour (0xffdc1f3a)), r.getX(), r.getY(), tone (juce::Colour (0xffa8152b)), r.getRight(), r.getBottom(), false);
            g.setGradientFill (fg);
            g.fillRoundedRectangle (r, radius);
        }
        else if (style == "ghost" || style == "chainhead")
        {
            const float rad = style == "chainhead" ? 10.0f : radius;
            if (on) glossyFill (g, r, radius, bg, highlighted ? 1.0f : 0.0f, down ? 1.0f : 0.0f);
            else if (fHot > 0.0f)
            {
                g.setColour (juce::Colours::white.withAlpha (0.075f * fHot + 0.055f * fDown));
                g.fillRoundedRectangle (r, rad);
                if (b.getProperties().contains ("bq.bar") || style == "chainhead")
                {
                    g.setColour (Ui::hairline (0.13f).withMultipliedAlpha (fHot).interpolatedWith (Palette::fireOrange.withAlpha (0.75f), fDown));
                    g.drawRoundedRectangle (r.reduced (0.5f), rad, 1.0f);
                }
            }
        }
        else if (style == "dashed" || style == "rail")
        {
            // posto libero ("aggiungi"): superficie appena accennata, si accende al passaggio
            const float rad = b.getProperties().contains ("bq.soft") ? Ui::slotRadius : style == "rail" ? Ui::panelRadius : juce::jmin (10.0f, juce::jmax (radius, r.getHeight() * 0.12f));
            if ((b.getProperties().contains ("bq.quiet") || b.getProperties().contains ("bq.soft")) && fHot <= 0.0f) return;   // a riposo solo la scritta
            if (style == "dashed" && b.getProperties().contains ("bq.soft")) r = r.withHeight (juce::jmin (r.getHeight(), 22.0f));   // la riga subito sotto l'ultimo effetto
            g.setColour (juce::Colours::white.withAlpha (0.028f).interpolatedWith (Palette::fireOrange.withAlpha (0.12f + 0.08f * fDown), fHot));
            g.fillRoundedRectangle (r, rad);
            g.setColour (Ui::hairline (0.09f).interpolatedWith (Palette::fireOrange.withAlpha (0.75f), fHot));
            g.drawRoundedRectangle (r.reduced (0.5f), rad, 1.0f);
            if (style == "rail")
            {
                const auto disc = juce::Rectangle<float> (26.0f, 26.0f).withCentre (r.getCentre());
                g.setColour (hot ? Palette::fireOrange : Ui::controlFill().brighter (0.08f));
                g.fillEllipse (disc);
            }
        }
        else
        {
            auto base = Ui::controlFill();
            if (style == "chip") base = bg.interpolatedWith (Ui::controlFill(), 0.7f);
            if (b.getProperties().contains ("bq.tint"))   // spento ma riconoscibile (M viola, S arancio)
                base = base.interpolatedWith (juce::Colour ((juce::uint32) (juce::int64) b.getProperties()["bq.tint"]), 0.16f);
            base = base.interpolatedWith (onCol, fOn);
            if (! en) base = base.withMultipliedAlpha (0.6f);
            glossyFill (g, r, radius, base, fHot, fDown);
            const auto edge = Ui::hairline (0.11f).interpolatedWith (Palette::fireOrange.withAlpha (0.8f), fHot);
            g.setColour (edge.interpolatedWith (onCol.brighter (0.5f + 0.5f * fHot), fOn));
            g.drawRoundedRectangle (r.reduced (0.5f), radius, 1.0f);
            if (fDown > 0.0f)   // premuto: ombra interna in alto, il tasto "scende"
            {
                g.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (0.30f * fDown), 0.0f, r.getY(), juce::Colours::transparentBlack, 0.0f, r.getY() + r.getHeight() * 0.45f, false));
                g.fillRoundedRectangle (r, radius);
            }
        }
        if (b.hasKeyboardFocus (false))
            drawFocusRing (g, r, radius);
    }

    void drawButtonText (juce::Graphics& g, juce::TextButton& b, bool highlighted, bool down) override
    {
        const auto iconName = b.getProperties()["bq.icon"].toString();
        if (const auto sub = b.getProperties()["bq.sub"].toString(); sub.isNotEmpty())
        {
            drawButtonWithHint (g, b, iconName, sub, highlighted || down);
            return;
        }
        if (Ui::styleOf (b) == "chip")
        {
            // chip: punto colorato (se c'e') e testo allineato a sinistra, con "..." se non ci sta; la latenza a destra, attenuata
            auto area = b.getLocalBounds().toFloat().withTrimmedLeft (9.0f).withTrimmedRight ((bool) b.getProperties()["bq.closeShown"] ? 24.0f : 6.0f);
            if (b.getProperties().contains ("bq.dot"))
            {
                const auto dot = juce::Colour ((juce::uint32) (juce::int64) b.getProperties()["bq.dot"]);
                const auto c = juce::Point<float> (area.getX() + 3.0f, area.getCentreY());
                const bool dotHover = (bool) b.getProperties()["bq.dotHover"];
                g.setColour (dot.withAlpha (dotHover ? 0.45f : 0.20f));   // al passaggio l'alone cresce: e' un interruttore
                g.fillEllipse (juce::Rectangle<float> (dotHover ? 16.0f : 11.0f, dotHover ? 16.0f : 11.0f).withCentre (c));
                g.setColour (dotHover ? dot.brighter (0.4f) : dot);
                g.fillEllipse (juce::Rectangle<float> (6.5f, 6.5f).withCentre (c));
                area.removeFromLeft (14.0f);
            }
            const juce::Font f (juce::FontOptions (juce::jmin (12.5f, (float) b.getHeight() * 0.62f)));
            const auto col = b.findColour (juce::TextButton::textColourOffId).withMultipliedAlpha (b.isEnabled() ? 1.0f : 0.7f);
            g.setFont (f);
            const auto full = b.getButtonText();
            const auto lat = full.contains ("   ") ? full.fromLastOccurrenceOf ("   ", false, false) : juce::String();
            // il nome intero se ci sta, altrimenti il piu' lungo dei nomi brevi ("bq.short"): mai una parola tagliata a meta'.
            // Il nome conta piu' della latenza (che resta nel suggerimento); con la X visibile la scelta non cambia: il testo non balla
            juce::StringArray names { lat.isEmpty() ? full : full.upToLastOccurrenceOf ("   ", false, false) };
            names.addTokens (b.getProperties()["bq.short"].toString(), "|", "");
            const bool closing = (bool) b.getProperties()["bq.closeShown"];
            const float room = area.getWidth() + (closing ? 18.0f : 0.0f);
            const auto nf = numberFont (11.5f);
            const float lw = lat.isEmpty() ? 0.0f : juce::GlyphArrangement::getStringWidth (nf, lat) + 5.0f;
            auto pick = [&] (float w) { for (int i = 0; i < names.size(); ++i) if (juce::GlyphArrangement::getStringWidth (f, names[i]) + 1.0f <= w) return i; return -1; };
            int k = pick (room - lw);
            const bool showLat = lat.isNotEmpty() && (k >= 0 || (names.size() == 1 && room > 90.0f));
            if (k < 0 && ! showLat) k = pick (room);
            if (showLat && ! closing)
            {
                g.setColour (col.withMultipliedAlpha (0.65f));
                g.setFont (nf);
                g.drawText (lat, area.removeFromRight (lw), juce::Justification::centredRight, false);
                g.setFont (f);
            }
            g.setColour (col);
            g.drawText (names[k >= 0 ? k : names.size() - 1], area, juce::Justification::centredLeft, true);
            return;
        }
        if (Ui::styleOf (b) == "chainhead")
        {
            // titolo della catena: icona, "Catena effetti" piccolo sopra il nome della traccia
            const bool master = (bool) b.getProperties()["bq.master"];
            const auto tint = master ? Palette::violet.brighter (0.25f) : Palette::fireOrange;
            auto r = b.getLocalBounds().toFloat().reduced (8.0f, 0.0f);
            Ui::drawIcon (g, iconName, r.removeFromLeft (22.0f).withSizeKeepingCentre (22.0f, 22.0f), tint);
            r.removeFromLeft (10.0f);
            Ui::drawIcon (g, "chev-down", r.removeFromRight (13.0f), highlighted ? Palette::fireOrange : Palette::textDim);
            r.removeFromRight (4.0f);
            const auto name = b.getButtonText().fromFirstOccurrenceOf ("  -  ", false, false);
            auto two = r.withSizeKeepingCentre (r.getWidth(), 36.0f);
            g.setColour (Palette::textDim);
            g.setFont (juce::FontOptions (11.5f));
            g.drawText ("Catena effetti", two.removeFromTop (16.0f), juce::Justification::centredLeft, true);
            g.setColour (Palette::text);
            g.setFont (juce::FontOptions (15.0f, juce::Font::bold));
            g.drawText (name.isEmpty() ? juce::String ("Nessuna traccia") : name, two, juce::Justification::centredLeft, true);
            return;
        }
        const float textOn = Ui::soft (b, Ui::softOn, b.getToggleState());
        auto colour = b.findColour (juce::TextButton::textColourOffId).interpolatedWith (b.findColour (juce::TextButton::textColourOnId), textOn)
                          .withMultipliedAlpha (b.isEnabled() ? 1.0f : 0.65f);
        if (Ui::styleOf (b) == "rail" && (highlighted || down)) colour = juce::Colours::black;
        if (! b.getToggleState() && b.getProperties().contains ("bq.tint"))
            colour = colour.interpolatedWith (juce::Colour ((juce::uint32) (juce::int64) b.getProperties()["bq.tint"]).brighter (0.5f), 0.55f);
        if (Ui::styleOf (b) == "ghost" && ! b.getToggleState() && ! highlighted && ! down)
            colour = colour.withMultipliedAlpha (0.92f);
        if ((highlighted || down) && b.getProperties().contains ("bq.hover"))   // colore al passaggio del mouse
            colour = juce::Colour ((juce::uint32) (juce::int64) b.getProperties()["bq.hover"]);
        if (iconName.isEmpty())
        {
            if (b.getProperties().contains ("bq.soft"))   // colonne: il colore segue il passaggio acceso/spento, il testo non si schiaccia
            {
                g.setFont (getTextButtonFont (b, b.getHeight()));
                g.setColour (colour);
                const bool left = b.getProperties().contains ("bq.left");
                g.drawText (b.getButtonText(), b.getLocalBounds().withTrimmedLeft (left ? 7 : 0), left ? juce::Justification::centredLeft : juce::Justification::centred, false);
                return;
            }
            LookAndFeel_V4::drawButtonText (g, b, highlighted, down);
            return;
        }
        // "Aggiungi effetto" delle colonne: si clicca in tutto lo spazio libero, ma si legge nella prima riga, in asse con i nomi degli effetti
        const bool slotRow = Ui::styleOf (b) == "dashed" && b.getProperties().contains ("bq.soft");
        const int unit = slotRow ? juce::jmin (22, b.getHeight()) : b.getHeight();
        const auto text = b.getButtonText();
        const auto font = text.containsOnly ("0123456789%") && text.isNotEmpty() ? numberFont (14.0f) : getTextButtonFont (b, unit);
        const float h = (float) unit;
        const float is = juce::jmin (18.0f, (float) unit * 0.52f);
        auto area = b.getLocalBounds().toFloat().reduced (8.0f, 0.0f);
        if (text.isEmpty())
        {
            const float is2 = juce::jmin (is, 14.0f + (Ui::styleOf (b) == "ghost" ? 3.0f : 0.0f));
            Ui::drawIcon (g, iconName, b.getLocalBounds().toFloat().withSizeKeepingCentre (is2, is2), colour);
            return;
        }
        const float tw = juce::jmin (area.getWidth() - is - 6.0f, juce::GlyphArrangement::getStringWidth (font, text) + 2.0f);
        const float x = slotRow ? 6.0f : b.getProperties().contains ("bq.left") ? 1.0f : area.getCentreX() - (is + 6.0f + tw) * 0.5f;
        g.setFont (font);
        if (b.getProperties().contains ("bq.bar"))   // barra in alto: icona arancio al passaggio (non sui pulsanti gia' pieni di colore)
        {
            const bool hotIcon = (highlighted || down) && b.isEnabled() && Ui::styleOf (b) == "ghost";
            const auto ic = hotIcon ? Palette::fireOrange : colour;
            if (b.getProperties().contains ("bq.iconRight"))   // nome e poi la freccia del menu
            {
                g.setColour (colour);
                g.drawText (text, juce::Rectangle<float> (area.getX() + 2.0f, 0.0f, tw, h), juce::Justification::centredLeft, true);
                Ui::drawIcon (g, iconName, { area.getX() + tw + 8.0f, (h - 12.0f) * 0.5f, 12.0f, 12.0f }, Palette::fireOrange);
                return;
            }
            Ui::drawIcon (g, iconName, { x, (h - is) * 0.5f, is, is }, ic);
        }
        else Ui::drawIcon (g, iconName, { x, (h - is) * 0.5f, is, is }, colour);
        g.setColour (colour);
        g.drawText (text, juce::Rectangle<float> (x + is + 6.0f, 0.0f, tw, h), juce::Justification::centredLeft, true);
    }

    /** Pulsante largo con una riga di spiegazione sotto il nome ("bq.sub"): posto libero della catena effetti. */
    static void drawButtonWithHint (juce::Graphics& g, juce::TextButton& b, const juce::String& icon, const juce::String& sub, bool hot)
    {
        const juce::Font f (juce::FontOptions (14.5f, juce::Font::bold)), fs (juce::FontOptions (12.5f));
        auto r = b.getLocalBounds().toFloat().reduced (14.0f, 0.0f);
        const float want = juce::jmax (juce::GlyphArrangement::getStringWidth (f, b.getButtonText()), juce::GlyphArrangement::getStringWidth (fs, sub)) + 54.0f;
        r = r.withSizeKeepingCentre (r.getWidth(), 40.0f).withWidth (juce::jmin (r.getWidth(), want));   // a sinistra, dove comparira' il primo effetto
        const auto tile = r.removeFromLeft (40.0f);
        r.removeFromLeft (12.0f);
        g.setColour (hot && b.isEnabled() ? Palette::fireOrange : Palette::fireOrange.withAlpha (0.14f));
        g.fillRoundedRectangle (tile, 10.0f);
        Ui::drawIcon (g, icon, tile.reduced (11.0f), hot && b.isEnabled() ? juce::Colours::black : Palette::fireOrange);
        g.setColour (Palette::text);
        g.setFont (f);
        g.drawText (b.getButtonText(), r.removeFromTop (20.0f), juce::Justification::centredLeft, true);
        g.setColour (Palette::textDim);
        g.setFont (fs);
        g.drawText (sub, r, juce::Justification::centredLeft, true);
    }

    /** Cursore verticale basso: la corsa del fader coincide con l'altezza delle barre del meter accanto. */
    static constexpr int faderEnd = 8;
    int getSliderThumbRadius (juce::Slider& s) override
    {
        return s.getSliderStyle() == juce::Slider::LinearVertical ? faderEnd : LookAndFeel_V4::getSliderThumbRadius (s);
    }
    /** Pan delle colonne ("bq.pan" = larghezza della colonna del fader): manopola sopra il fader, valore sopra il meter. */
    juce::Slider::SliderLayout getSliderLayout (juce::Slider& s) override
    {
        if (! s.getProperties().contains ("bq.pan")) return LookAndFeel_V4::getSliderLayout (s);
        juce::Slider::SliderLayout l;
        auto b = s.getLocalBounds();
        l.sliderBounds = b.removeFromLeft ((int) s.getProperties()["bq.pan"]);
        b.removeFromLeft (4);
        if (s.getProperties().contains ("bq.panText")) b = b.withWidth ((int) s.getProperties()["bq.panText"]);
        l.textBoxBounds = b.withTop (b.getCentreY()).withHeight (18);
        return l;
    }
    juce::Label* createSliderTextBox (juce::Slider& s) override
    {
        auto* l = LookAndFeel_V4::createSliderTextBox (s);
        const bool pan = s.getProperties().contains ("bq.pan");
        if (! pan && s.getSliderStyle() != juce::Slider::LinearVertical) return l;   // solo fader e pan delle colonne
        l->setFont (numberFont (13.0f));
        l->setBorderSize (juce::BorderSize<int> (0));
        l->setMinimumHorizontalScale (0.85f);
        l->getProperties().set ("bq.value", true);
        l->getProperties().set ("bq.soft", true);
        l->setRepaintsOnMouseActivity (true);
        l->setMouseCursor (juce::MouseCursor::IBeamCursor);
        // mentre si scrive: il campo lo disegna drawValueLabel, l'editor e' trasparente
        for (int id : { (int) juce::TextEditor::backgroundColourId, (int) juce::TextEditor::outlineColourId, (int) juce::TextEditor::focusedOutlineColourId })
            l->setColour (id, juce::Colours::transparentBlack);
        l->setColour (juce::TextEditor::highlightColourId, Palette::fireOrange.withAlpha (0.45f));
        l->onEditorShow = [l]
        {
            if (auto* ed = l->getCurrentTextEditor())   // numero al centro del campo, dove stava il valore
            {
                ed->setBorder (juce::BorderSize<int> (0));
                ed->setIndents (2, 0);
                ed->setJustification (juce::Justification::centred);
            }
        };
        return l;
    }

    void drawLinearSlider (juce::Graphics& g, int x, int y, int width, int height,
                           float sliderPos, float, float, const juce::Slider::SliderStyle style, juce::Slider& s) override
    {
        if (style == juce::Slider::LinearVertical)
        {
            // fader: scanalatura sottile, colonna di luce calma fino al cursore, segno dello 0 dB sempre visibile ai lati del cursore
            const auto bounds = juce::Rectangle<float> ((float) x, (float) y, (float) width, (float) height);
            const auto track = bounds.withSizeKeepingCentre (5.0f, bounds.getHeight());
            const bool en = s.isEnabled(), dragging = s.getThumbBeingDragged() >= 0;
            const float hot = Ui::soft (s, Ui::softHover, en && (dragging || s.isMouseOverOrDragging()));
            const float press = Ui::soft (s, Ui::softDown, dragging);
            const float capW = width < 48 ? 22.0f : 26.0f, cx = track.getCentreX();
            g.setColour (juce::Colour (0xff070606));
            g.fillRoundedRectangle (track, 2.5f);
            g.setColour (Ui::hairline (0.11f));
            g.drawRoundedRectangle (track.expanded (0.5f), 3.0f, 1.0f);
            const auto fill = track.withTop (juce::jmin (sliderPos, track.getBottom())).reduced (1.0f, 0.0f);
            if (fill.getHeight() > 0.5f)
            {
                const float light = Ui::lightOf (s);   // in silenzio la colonna e' spenta: si accende con l'audio
                if (light > 0.0f || hot > 0.0f)
                {
                    g.setColour (Palette::fireOrange.withAlpha (jmaxf (0.20f * light, 0.16f * hot + 0.10f * press)));
                    g.fillRoundedRectangle (fill.expanded (3.0f, 0.0f), 4.0f);
                }
                const float lum = 0.62f + 0.38f * jmaxf (light, hot);
                juce::ColourGradient cg (juce::Colour (0xff8a1428).withMultipliedBrightness (lum), 0.0f, track.getBottom(), Palette::fireOrange.interpolatedWith (juce::Colour (0xfff3637b), light).withMultipliedBrightness (lum), 0.0f, track.getY(), false);
                cg.addColour (0.5, Palette::fireOrange.withMultipliedBrightness (lum));
                g.setGradientFill (cg);
                g.fillRoundedRectangle (fill, 1.5f);
            }
            if (s.getMinimum() < 0.0 && s.getMaximum() > 0.0)   // segno 0 dB solo se lo 0 e' nel range
            {
                const bool atZero = std::abs (s.getValue()) < 0.05;
                const float zy = std::floor ((float) s.getPositionOfValue (0.0)), d = capW * 0.5f + 1.0f;
                g.setColour (atZero ? Palette::fireOrange : juce::Colours::white.withAlpha (0.55f));
                g.fillRect (juce::Rectangle<float> (cx - d - 4.0f, zy, 4.0f, 1.0f));
                g.fillRect (juce::Rectangle<float> (cx + d, zy, 4.0f, 1.0f));
                if (cx - d - 6.0f - bounds.getX() >= 7.0f)
                {
                    g.setFont (numberFont (11.5f));
                    g.drawText ("0", juce::Rectangle<float> (cx - d - 17.0f, zy - 7.0f, 11.0f, 14.0f), juce::Justification::centredRight, false);
                }
            }
            // cursore: tappo scuro satinato come quello delle manopole, con ombra e riga di luce
            const auto cap = juce::Rectangle<float> (capW, 16.0f).withCentre ({ cx, sliderPos });
            for (int k = 2; k > 0; --k)
            {
                g.setColour (juce::Colours::black.withAlpha (0.20f));
                g.fillRoundedRectangle (cap.expanded ((float) k * 0.8f).translated (0.0f, 1.0f), 4.0f + (float) k);
            }
            g.setGradientFill (juce::ColourGradient (juce::Colour (0xff867e80).brighter (0.12f * hot), 0.0f, cap.getY(), juce::Colour (0xff2c2829), 0.0f, cap.getBottom(), false));
            g.fillRoundedRectangle (cap, 4.0f);
            juce::ColourGradient face (juce::Colour (0xff554f50).brighter (0.10f * hot), 0.0f, cap.getY(), juce::Colour (0xff3f3a3b).brighter (0.10f * hot), 0.0f, cap.getBottom(), false);
            face.addColour (0.5, juce::Colour (0xff2d292a));   // conca al centro, dove si appoggia il dito
            g.setGradientFill (face);
            g.fillRoundedRectangle (cap.reduced (1.0f), 3.2f);
            const auto line = cap.withSizeKeepingCentre (capW - 7.0f, 2.0f);
            if (en && hot > 0.0f)
            {
                g.setColour (Palette::fireOrange.withAlpha (0.55f * hot));
                g.fillRoundedRectangle (line.expanded (1.5f), 2.5f);
            }
            g.setColour (en ? juce::Colour (0xfffff3ec) : Palette::textDim);
            g.fillRoundedRectangle (line, 1.0f);
            if (hot > 0.0f)
            {
                g.setColour (Palette::fireOrange.withAlpha (0.75f * hot));
                g.drawRoundedRectangle (cap.reduced (0.5f), 3.6f, 1.0f + 0.3f * press);
            }
            if (s.hasKeyboardFocus (false))
            {
                g.setColour (Palette::focus);
                g.drawRoundedRectangle (cap.expanded (3.0f), 5.0f, 2.0f);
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
        // stessa manopola degli effetti (PluginLook): canale scuro, arco continuo dallo zero, punta di luce, tappo satinato
        const auto b = juce::Rectangle<int> (x, y, width, height).toFloat();
        const float R = juce::jmax (10.0f, juce::jmin (b.getWidth(), b.getHeight()) * 0.5f - 1.0f), rr = R * 0.87f, tw = juce::jmax (3.0f, R * 0.12f);
        const auto c = b.getCentre();
        const float ang = startAngle + pos * (endAngle - startAngle);
        const bool on = slider.isEnabled(), dragging = slider.getThumbBeingDragged() >= 0;
        const float hot = Ui::soft (slider, Ui::softHover, on && (dragging || slider.isMouseOverOrDragging()));
        const float press = Ui::soft (slider, Ui::softDown, dragging);
        auto pt = [&] (float r, float a) { return juce::Point<float> (c.x + r * std::sin (a), c.y - r * std::cos (a)); };
        auto arc = [&] (float f, float t) { juce::Path p; p.addCentredArc (c.x, c.y, rr, rr, 0.0f, f, t, true); return p; };
        auto pen = [] (float t) { return juce::PathStrokeType (t, juce::PathStrokeType::curved, juce::PathStrokeType::rounded); };

        if (hot > 0.0f)
        {
            const float a = 0.16f * hot + 0.16f * press;
            juce::ColourGradient halo (Palette::fireOrange.withAlpha (a), c.x, c.y, Palette::fireOrange.withAlpha (0.0f), c.x + R, c.y, true);
            halo.addColour (0.6, Palette::fireOrange.withAlpha (a * 0.7f));
            g.setGradientFill (halo);
            g.fillEllipse (juce::Rectangle<float> (R * 2.0f, R * 2.0f).withCentre (c));
        }
        const float glow = jmaxf (Ui::lightOf (slider), hot);   // la luce segue l'audio, o la mano
        const auto full = arc (startAngle, endAngle);
        g.setColour (juce::Colour (0xff060506)); g.strokePath (full, pen (tw + 2.0f));
        g.setColour (juce::Colour (0xff322c2d)); g.strokePath (full, pen (tw));
        const bool bipolar = slider.getMinimum() < 0.0 && slider.getMaximum() > 0.0;
        const float from = bipolar ? startAngle + (float) slider.valueToProportionOfLength (0.0) * (endAngle - startAngle) : startAngle;
        const float lo = juce::jmin (from, ang), hi = juce::jmax (from, ang);
        if (hi - lo > 0.004f)
        {
            const auto lit = arc (lo, hi);
            if (on)
            {
                if (glow > 0.0f) { g.setColour (Palette::fireOrange.withAlpha (0.20f * glow)); g.strokePath (lit, pen (tw * 2.2f)); }
                juce::ColourGradient grad (juce::Colour (bipolar ? 0xfff47187 : 0xffd91435), c.x - rr, 0.0f, juce::Colour (0xfff47187), c.x + rr, 0.0f, false);   // stesso arancio a sinistra e a destra
                grad.addColour (0.5, Palette::fireOrange);
                g.setGradientFill (grad);
            }
            else g.setColour (Palette::textDim.withAlpha (0.45f));
            g.strokePath (lit, pen (tw));
        }
        if (bipolar && std::abs (ang - from) > 0.12f)
        {
            g.setColour (juce::Colours::white.withAlpha (0.4f));   // centro
            g.drawLine ({ pt (rr - tw * 0.5f, from), pt (rr + tw * 0.5f, from) }, 1.2f);
        }
        if (on)
        {
            const auto tp = pt (rr, ang);   // punta dell'arco: un punto di luce
            const float bs = juce::jmin (R + 1.0f - rr, tw * 1.6f);
            if (glow > 0.0f)
            {
                g.setGradientFill (juce::ColourGradient (juce::Colour (0xfffff3ec).withAlpha (0.85f * glow), tp.x, tp.y, Palette::fireOrange.withAlpha (0.0f), tp.x + bs, tp.y, true));
                g.fillEllipse (juce::Rectangle<float> (bs * 2.0f, bs * 2.0f).withCentre (tp));
            }
            g.setColour (juce::Colour (0xfffff3ec));
            g.fillEllipse (juce::Rectangle<float> (tw * 0.75f, tw * 0.75f).withCentre (tp));
        }
        const float rc = R * 0.66f;
        const auto cap = juce::Rectangle<float> (rc * 2.0f, rc * 2.0f).withCentre (c);
        for (int k = 2; k > 0; --k)
        {
            g.setColour (juce::Colours::black.withAlpha (0.18f));
            g.fillEllipse (cap.expanded ((float) k * 0.9f).translated (0.0f, R * 0.035f * (float) k));
        }
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff67595b), c.x, cap.getY(), juce::Colour (0xff141112), c.x, cap.getBottom(), false));
        g.fillEllipse (cap);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff353132).brighter (0.10f * hot), c.x, cap.getY(), juce::Colour (0xff181616), c.x, cap.getBottom(), false));
        g.fillEllipse (cap.reduced (1.1f));
        if (hot > 0.0f) { g.setColour (Palette::fireOrange.withAlpha (0.55f * hot)); g.drawEllipse (cap.reduced (0.6f), 1.2f); }
        {
            juce::Path hand; hand.startNewSubPath (pt (rc * 0.42f, ang)); hand.lineTo (pt (rc * 0.80f, ang));
            g.setColour (on ? juce::Colour (0xfff3637b).brighter (0.3f * hot) : Palette::textDim.withAlpha (0.6f));
            g.strokePath (hand, pen (juce::jmax (2.0f, R * 0.09f)));
        }
        if (slider.hasKeyboardFocus (false))
        {
            g.setColour (Palette::focus.withAlpha (0.8f));
            g.drawEllipse (cap.expanded (1.5f), 1.4f);
        }
    }

    // testo dei menu a tendina: se non ci sta finisce con "..." invece di venire schiacciato
    void positionComboBoxText (juce::ComboBox& box, juce::Label& label) override
    {
        label.setBounds (3, 1, juce::jmax (1, box.getWidth() - 24), box.getHeight() - 2);
        label.setBorderSize (juce::BorderSize<int> (1, 5, 1, 0));   // il testo arriva fino alla freccia
        label.setFont (getComboBoxFont (box));
        label.setMinimumHorizontalScale (1.0f);
    }

    void drawComboBoxTextWhenNothingSelected (juce::Graphics& g, juce::ComboBox& box, juce::Label& label) override
    {
        g.setColour (Palette::textDim.withMultipliedAlpha (box.isEnabled() ? 1.0f : 0.65f));
        g.setFont (label.getFont());
        g.drawText (box.getTextWhenNothingSelected(), label.getBounds().withTrimmedLeft (5), juce::Justification::centredLeft, true);
    }

    void drawComboBox (juce::Graphics& g, int width, int height, bool, int, int, int, int, juce::ComboBox& box) override
    {
        auto r = juce::Rectangle<int> (0, 0, width, height).toFloat().reduced (0.5f);
        const bool hot = box.isMouseOver (true) && box.isEnabled();
        const float rad = juce::jmin (Ui::controlRadius, r.getHeight() * 0.34f);
        const float fHot = Ui::soft (box, Ui::softHover, hot);
        glossyFill (g, r, rad, juce::Colour (0xff161414).withMultipliedAlpha (box.isEnabled() ? 1.0f : 0.6f), fHot, 0.0f);
        g.setColour (Ui::hairline (0.11f).interpolatedWith (Palette::fireOrange.withAlpha (0.8f), fHot));
        g.drawRoundedRectangle (r.reduced (0.5f), rad, 1.0f);
        if (box.hasKeyboardFocus (true))
            drawFocusRing (g, r, 6.0f);

        // freccia a V arancio
        juce::Path arrow;
        auto ax = (float) width - 13.0f, ay = (float) height * 0.5f;
        arrow.startNewSubPath (ax - 4.0f, ay - 2.0f);
        arrow.lineTo (ax, ay + 2.5f);
        arrow.lineTo (ax + 4.0f, ay - 2.0f);
        g.setColour (hot ? Palette::fireYellow : Palette::fireOrange.withAlpha (0.85f));
        g.strokePath (arrow, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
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
