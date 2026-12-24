#pragma once
#include "MainComponent.h"
#include "ApoImportPanel.h"
#include "AudioSettingsPanel.h"
#include "DialogsTest.h"
#include <typeinfo>

/** Prova dell'interfaccia con mouse e tastiera sintetici, dentro il programma: nessun evento di Windows, il mouse vero non si muove.
    Uso: BACKQUALIZER.exe --test-interaction "risultato.txt" ["parti"]
    parti (separate da virgola, di base tutte): editor, misure, apri, perdite, principale (con le finestre secondarie), oppure fx0..fx19 per un solo effetto (ed0..ed19: solo al 100%, mi0..mi19: solo le altre misure).

    Il contenuto vive in un componente con una finestra finta (FakePeer): gli eventi passano dallo smistamento vero di JUCE
    (componente sotto il puntatore, trascinamento, doppio clic, rotella, fuoco), e le zone segnate con repaint() vengono
    raccolte e ridisegnate su un'immagine, come farebbe Windows. Confrontandola con un ridisegno completo si trovano i pixel vecchi.
    Il puntatore e' di tipo "penna": con il tipo "mouse" JUCE chiederebbe a Windows la posizione vera del cursore. */
bool processUsage (juce::int64& privateBytes, int& gdi, int& user, int& handles);   // in fondo a Main.cpp (serve windows.h)

/** Accesso in sola lettura a pochi campi privati degli editor, senza toccare le loro classi. */
namespace InteractionPeek
{
    template <typename Tag, typename Tag::type M> struct Open { friend constexpr typename Tag::type peek (Tag) { return M; } };
    struct EqNode   { using type = juce::Point<float> (AuditionFx::EQEditor::*) (int, float) const; friend constexpr type peek (EqNode); };
    struct RetroRow { using type = juce::Rectangle<int> AuditionFx::RetroColorEditor::*; friend constexpr type peek (RetroRow); };
    struct RetroSel { using type = int AuditionFx::RetroColorEditor::*; friend constexpr type peek (RetroSel); };
    template struct Open<EqNode, &AuditionFx::EQEditor::nodePos>;
    template struct Open<RetroRow, &AuditionFx::RetroColorEditor::modRow>;
    template struct Open<RetroSel, &AuditionFx::RetroColorEditor::sel>;
}

struct InteractionTest
{
    using String = juce::String;
    using Component = juce::Component;
    using Pt = juce::Point<float>;
    using Rect = juce::Rectangle<int>;
    using Params = std::vector<float>;

    //============================================================================== finestra finta
    struct FakePeer : juce::ComponentPeer
    {
        FakePeer (Component& c, int flags) : ComponentPeer (c, flags) {}
        void* getNativeHandle() const override { return nullptr; }
        void setVisible (bool) override {}
        void setTitle (const String&) override {}
        void setBounds (const Rect& b, bool) override { area = b; handleMovedOrResized(); }
        Rect getBounds() const override { return area; }
        using ComponentPeer::localToGlobal;
        using ComponentPeer::globalToLocal;
        Pt localToGlobal (Pt p) override { return p + area.getPosition().toFloat(); }
        Pt globalToLocal (Pt p) override { return p - area.getPosition().toFloat(); }
        void setMinimised (bool) override {}
        bool isMinimised() const override { return false; }
        bool isShowing() const override { return true; }
        void setFullScreen (bool) override {}
        bool isFullScreen() const override { return false; }
        void setIcon (const juce::Image&) override {}
        bool contains (juce::Point<int> p, bool) const override { return area.withZeroOrigin().contains (p); }
        OptionalBorderSize getFrameSizeIfPresent() const override { return OptionalBorderSize (juce::BorderSize<int>()); }
        juce::BorderSize<int> getFrameSize() const override { return {}; }
        bool setAlwaysOnTop (bool) override { return true; }
        void toFront (bool) override {}
        void toBehind (ComponentPeer*) override {}
        bool isFocused() const override { return focused; }
        void grabFocus() override { if (! focused) { focused = true; handleFocusGain(); } }
        void repaint (const Rect& r) override { dirty.add (r.getIntersection (area.withZeroOrigin())); }
        void performAnyPendingRepaintsNow() override {}
        void setAlpha (float) override {}
        juce::StringArray getAvailableRenderingEngines() override { return { "Prova" }; }
        void textInputRequired (juce::Point<int>, juce::TextInputTarget&) override {}
        void vblank() { callVBlankListeners (juce::Time::getMillisecondCounterHiRes() * 0.001); }

        Rect area;
        bool focused = false;
        juce::RectangleList<int> dirty;
    };

    /** Finestra di prova: tiene lo schermo (canvas) aggiornato solo con le zone segnate. */
    struct Host : Component
    {
        Host()
        {
            setOpaque (true);
            setAccessible (false);
            setBounds (-60000, -60000, 100, 100);   // lontano dal mouse vero
            addToDesktop (0);
            setVisible (true);
        }
        ~Host() override { removeFromDesktop(); }
        juce::ComponentPeer* createNewPeer (const juce::DesktopWindowOptions& o) override { return peer = new FakePeer (*this, o.getStyleFlags()); }
        void paint (juce::Graphics& g) override { g.fillAll (juce::Colours::black); }
        bool keyPressed (const juce::KeyPress& k) override { return onKey != nullptr && onKey (k); }

        juce::Image render (juce::Image img, const juce::RectangleList<int>* only)
        {
            if (! img.isValid() || img.getWidth() != getWidth() || img.getHeight() != getHeight())
                img = juce::Image (juce::Image::ARGB, getWidth(), getHeight(), true);
            juce::Graphics g (img);
            if (only != nullptr) g.reduceClipRegion (*only);
            peer->handlePaint (g.getInternalContext());
            return img;
        }
        void flush()
        {
            if (peer->dirty.isEmpty()) return;
            const auto d = peer->dirty;
            peer->dirty.clear();
            lastDirty = d.getBounds();
            canvas = render (canvas, &d);
        }

        FakePeer* peer = nullptr;
        juce::Image canvas, full;
        Rect lastDirty;
        std::function<bool (const juce::KeyPress&)> onKey;
    };

    /** Menu dentro la finestra di prova (niente finestre vere sullo schermo). */
    struct FxLook : AuditionFx::PluginLook
    {
        explicit FxLook (Component& h) : host (h) {}
        Component* getParentComponentForMenuOptions (const juce::PopupMenu::Options&) override { return &host; }
        Component& host;
    };
    struct MainLook : AppLookAndFeel
    {
        explicit MainLook (Component& h) : host (h) {}
        Component* getParentComponentForMenuOptions (const juce::PopupMenu::Options&) override { return &host; }
        Component& host;
    };

    //============================================================================== resoconto
    juce::File out;
    std::map<String, std::pair<int, int>> counts;
    int defects = 0;
    String area;

    void line (const String& s) { out.appendText (s + "\n", false, false, "\n"); }
    bool check (bool ok, const String& kind, const String& what)
    {
        auto& c = counts[kind];
        if (ok) ++c.first;
        else { ++c.second; ++defects; line ("DIFETTO [" + kind + "] " + area + ": " + what); }
        return ok;
    }
    static String nameOf (Component* c)
    {
        if (c == nullptr) return "niente";
        String n (typeid (*c).name());
        n = n.fromLastOccurrenceOf (" ", false, false).fromLastOccurrenceOf ("::", false, false);
        String t = c->getTitle();
        if (auto* b = dynamic_cast<juce::Button*> (c); b != nullptr && b->getButtonText().isNotEmpty()) t = b->getButtonText();
        if (auto* cb = dynamic_cast<juce::ComboBox*> (c); cb != nullptr && t.isEmpty()) t = cb->getText();
        if (t.isEmpty()) t = c->getName();
        return n + (t.isNotEmpty() ? " '" + t + "'" : String()) + " (" + c->getBounds().toString() + ")";
    }

    //============================================================================== tempo, puntatore, tasti
    Host* host = nullptr;
    juce::int64 clock = juce::Time::currentTimeMillis();
    static constexpr auto pen = juce::MouseInputSource::InputSourceType::pen;

    static void pump (int ms) { DialogsTest::pump (ms); }
    void frames (int n) { for (int i = 0; i < n; ++i) { pump (13); host->peer->vblank(); host->flush(); } }
    void framesMs (int ms) { const auto end = juce::Time::getMillisecondCounter() + (juce::uint32) ms; while (juce::Time::getMillisecondCounter() < end) frames (1); }

    static juce::ModifierKeys left (int extra = 0) { return juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier | extra); }
    static juce::ModifierKeys right() { return juce::ModifierKeys (juce::ModifierKeys::rightButtonModifier); }
    void send (juce::ComponentPeer& p, Pt at, juce::ModifierKeys m)
    {
        clock += 10;
        juce::ModifierKeys::currentModifiers = m;
        p.handleMouseEvent (pen, at, m, 0.0f, 0.0f, clock);
    }
    void move (Pt at)                               { send (*host->peer, at, {}); }
    void press (Pt at, juce::ModifierKeys m)        { move (at); send (*host->peer, at, m); }
    void release (Pt at)                            { send (*host->peer, at, {}); }
    void click (Pt at, juce::ModifierKeys m)        { clock += 1000; press (at, m); release (at); }
    void click (Pt at)                              { click (at, left()); }
    void doubleClick (Pt at)                        { click (at); clock += 60; send (*host->peer, at, left()); release (at); clock += 1000; }
    void drag (Pt a, Pt b, juce::ModifierKeys m, const std::function<void()>& mid = {})
    {
        clock += 1000;
        press (a, m);
        for (int i = 1; i <= 6; ++i) send (*host->peer, a + (b - a) * ((float) i / 6.0f), m);
        if (mid) { mid(); send (*host->peer, b, m); }   // fermandosi JUCE richiede la posizione del mouse vero: si rimette quella di prova
        release (b);
    }
    void wheel (Pt at, float dy, int mods = 0)
    {
        clock += 1000;
        move (at);
        juce::ModifierKeys::currentModifiers = juce::ModifierKeys (mods);
        juce::MouseWheelDetails w; w.deltaX = 0.0f; w.deltaY = dy; w.isReversed = false; w.isSmooth = false; w.isInertial = false;
        host->peer->handleMouseWheel (pen, at, clock, w);
        juce::ModifierKeys::currentModifiers = {};
    }
    bool key (int code, int mods = 0, juce::juce_wchar ch = 0)
    {
        juce::ModifierKeys::currentModifiers = juce::ModifierKeys (mods);
        const bool used = host->peer->handleKeyPress (juce::KeyPress (code, juce::ModifierKeys (mods), ch));
        juce::ModifierKeys::currentModifiers = {};
        return used;
    }
    bool ctrl (char c, bool shift = false) { return key (c, juce::ModifierKeys::commandModifier | (shift ? juce::ModifierKeys::shiftModifier : 0)); }

    Pt at (Component& c, Pt local) const { return host->getLocalPoint (&c, local); }
    Pt centre (Component& c) const { return at (c, c.getLocalBounds().toFloat().getCentre()); }
    static Component* modal() { return juce::ModalComponentManager::getInstance()->getModalComponent (0); }
    /** I menu si dispongono dentro lo schermo: mentre sono aperti la finestra di prova (invisibile) sta su quello principale. */
    void menuPlace (bool on) { host->setTopLeftPosition (on ? 0 : -60000, on ? 0 : -60000); }
    bool menuFits (Component& m) const
    {
        const auto screen = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay()->userBounds;
        const auto b = host->getLocalArea (&m, m.getLocalBounds());
        return ! b.isEmpty() && (host->getLocalBounds().contains (b) || host->getHeight() > screen.getHeight() || host->getWidth() > screen.getWidth());
    }
    void closeMenus()
    {
        juce::PopupMenu::dismissAllActiveMenus();
        for (int i = 0; i < 4 && modal() != nullptr; ++i) { modal()->exitModalState (0); pump (20); }
        pump (30);
        if (host->getX() == 0) menuPlace (false);
    }

    //============================================================================== ridisegni parziali contro ridisegno completo
    /** Lo stesso colore a un pixel di distanza: bordo spostato di una frazione, non un disegno vecchio. */
    static bool nearby (const juce::Image::BitmapData& a, const juce::Image::BitmapData& b, int x, int y)
    {
        auto* p = a.getPixelPointer (x, y);
        for (int v = juce::jmax (0, y - 1); v <= juce::jmin (b.height - 1, y + 1); ++v)
            for (int u = juce::jmax (0, x - 1); u <= juce::jmin (b.width - 1, x + 1); ++u)
            {
                auto* q = b.getPixelPointer (u, v);
                if (std::abs (p[0] - q[0]) < 24 && std::abs (p[1] - q[1]) < 24 && std::abs (p[2] - q[2]) < 24) return true;
            }
        return false;
    }
    struct Diff { int px = 0, clear = 0, most = 0; Rect box; };   // px: oltre 8 livelli; clear: oltre 64, si vede a occhio
    Diff difference()
    {
        host->flush();
        host->full = host->render (host->full, nullptr);
        Diff d;
        juce::Image::BitmapData a (host->canvas, juce::Image::BitmapData::readOnly), b (host->full, juce::Image::BitmapData::readOnly);
        int x0 = 1 << 30, y0 = x0, x1 = -1, y1 = -1;
        for (int y = 0; y < a.height; ++y)
        {
            auto* p = a.getLinePointer (y); auto* q = b.getLinePointer (y);
            if (std::memcmp (p, q, (size_t) (a.width * a.pixelStride)) == 0) continue;
            for (int x = 0; x < a.width; ++x)
            {
                int m = 0;
                for (int c = 0; c < 3; ++c) m = juce::jmax (m, std::abs ((int) p[x * a.pixelStride + c] - (int) q[x * b.pixelStride + c]));
                if (m <= 8) continue;
                ++d.px; if (m > 64 && ! nearby (a, b, x, y)) ++d.clear; d.most = juce::jmax (d.most, m);
                x0 = juce::jmin (x0, x); x1 = juce::jmax (x1, x); y0 = juce::jmin (y0, y); y1 = juce::jmax (y1, y);
            }
        }
        if (d.px > 0) d.box = Rect::leftTopRightBottom (x0, y0, x1 + 1, y1 + 1);
        return d;
    }
    /** Accanto al resoconto: schermo aggiornato a pezzi, ridisegno completo, differenza (amplificata). */
    int pairs = 0, slight = 0, slightMost = 0;
    String slightWhere;
    int animated = 0;
    juce::StringArray animatedWhere;
    void savePair (Rect r, const String& after)
    {
        if (++pairs > 80) return;
        r = r.getIntersection (host->getLocalBounds());
        juce::Image img (juce::Image::ARGB, r.getWidth() * 3 + 8, r.getHeight(), true);
        for (int y = 0; y < r.getHeight(); ++y)
            for (int x = 0; x < r.getWidth(); ++x)
            {
                const auto a = host->canvas.getPixelAt (r.getX() + x, r.getY() + y), b = host->full.getPixelAt (r.getX() + x, r.getY() + y);
                img.setPixelAt (x, y, a);
                img.setPixelAt (r.getWidth() + 4 + x, y, b);
                auto d = [] (int p, int q) { return (juce::uint8) juce::jmin (255, std::abs (p - q) * 8); };
                img.setPixelAt (2 * r.getWidth() + 8 + x, y, juce::Colour (d (a.getRed(), b.getRed()), d (a.getGreen(), b.getGreen()), d (a.getBlue(), b.getBlue())));
            }
        const auto f = out.getSiblingFile (out.getFileNameWithoutExtension() + "_diff" + String (pairs) + ".png");
        f.deleteFile();
        juce::FileOutputStream os (f);
        juce::PNGImageFormat().writeImageToStream (img, os);
        line ("    immagine " + f.getFileName() + " (" + after + ")");
    }
    /** A cose ferme non devono restare pixel vecchi (o mancare pixel nuovi). */
    void checkPixels (const String& after)
    {
        auto d = difference();
        for (int i = 0; i < 6 && d.px > 3; ++i) { framesMs (200); d = difference(); }
        if (d.clear > 3)   // animazione continua (polvere, sfera): due ridisegni completi in momenti diversi cambiano nello stesso posto
        {
            const auto one = host->full.createCopy();
            frames (6);
            host->full = host->render (host->full, nullptr);
            int moving = 0;
            for (int y = d.box.getY(); y < d.box.getBottom(); ++y)
                for (int x = d.box.getX(); x < d.box.getRight(); ++x)
                    { const auto a = one.getPixelAt (x, y), b = host->full.getPixelAt (x, y); moving += std::abs (a.getRed() - b.getRed()) + std::abs (a.getGreen() - b.getGreen()) + std::abs (a.getBlue() - b.getBlue()) > 24 ? 1 : 0; }
            d = difference();
            if (moving > d.px / 2) { ++animated; animatedWhere.addIfNotAlreadyThere (area); check (true, "ridisegni", {}); return; }
        }
        if (d.px > 3 && d.clear <= 3) { ++slight; if (d.px > slightMost) { slightMost = d.px; slightWhere = area + ", " + after; } }   // solo sfumature dei bordi
        if (d.clear <= 3) { check (true, "ridisegni", {}); if (d.px > 3) { host->repaint(); host->flush(); } return; }
        check (false, "ridisegni", "dopo " + after + " restano " + String (d.px) + " pixel diversi dal ridisegno completo (max " + String (d.most) + ") in "
                                           + d.box.toString() + ", sopra " + nameOf (host->getComponentAt (d.box.getCentre())));
        savePair (d.box.expanded (12), after); host->repaint(); host->flush();
    }

    //============================================================================== raccolta e copertura dei comandi
    template <typename T> static void collect (Component& c, std::vector<T*>& v, bool onlyVisible = true)
    {
        for (auto* k : c.getChildren())
        {
            if (onlyVisible && ! k->isVisible()) continue;
            if (auto* t = dynamic_cast<T*> (k)) v.push_back (t);
            collect (*k, v, onlyVisible);
        }
    }
    template <typename T> static std::vector<T*> all (Component& c, bool onlyVisible = true) { std::vector<T*> v; collect (c, v, onlyVisible); return v; }
    static bool isControl (Component* c)
    {
        return dynamic_cast<juce::Slider*> (c) != nullptr || dynamic_cast<juce::Button*> (c) != nullptr || dynamic_cast<juce::ComboBox*> (c) != nullptr
            || dynamic_cast<juce::TextEditor*> (c) != nullptr || dynamic_cast<AuditionFx::EditorBase::LevelMeter*> (c) != nullptr
            || dynamic_cast<FxCard*> (c) != nullptr || dynamic_cast<DbMeter*> (c) != nullptr;
    }
    static void controls (Component& c, std::vector<Component*>& v)
    {
        for (auto* k : c.getChildren())
        {
            if (! k->isVisible() || k->getWidth() < 1 || k->getHeight() < 1) continue;
            if (isControl (k)) v.push_back (k); else controls (*k, v);
        }
    }
    /** Parte del contenuto dentro la vista scorrevole di ScaledContent (senza le barre di scorrimento). */
    static Rect visibleArea (Component& root)
    {
        auto r = root.getLocalBounds();
        for (auto* p = root.getParentComponent(); p != nullptr; p = p->getParentComponent())
            for (auto* k : p->getChildren())
                if (auto* bar = dynamic_cast<juce::ScrollBar*> (k); bar != nullptr && bar->isVisible())
                {
                    const auto b = root.getLocalArea (p, bar->getBounds());
                    if (bar->isVertical()) r = r.withRight (juce::jmin (r.getRight(), b.getX())); else r = r.withBottom (juce::jmin (r.getBottom(), b.getY()));
                }
        return r;
    }
    /** Ogni comando visibile riceve davvero il puntatore in tutta la sua area ed e' dentro la finestra.
        scrolls: contenuto che puo' stare in parte fuori vista (elenchi scorrevoli): si controlla solo la parte visibile. */
    void checkCoverage (Component& root, const String& when, bool scrolls)
    {
        std::vector<Component*> v;
        controls (root, v);
        for (auto* c : v)
        {
            auto b = root.getLocalArea (c, c->getLocalBounds());
            check (scrolls || root.getLocalBounds().contains (b), "dentro la finestra", nameOf (c) + " esce dalla finestra " + when);
            for (auto* p = c->getParentComponent(); p != nullptr; p = p->getParentComponent())
            {
                b = b.getIntersection (root.getLocalArea (p, p->getLocalBounds()));
                if (p == &root) break;
            }
            if (scrolls) b = b.getIntersection (root.getLocalArea (host, host->getLocalBounds())).getIntersection (visibleArea (root));
            if (b.getWidth() < 4 || b.getHeight() < 4) { check (scrolls, "coperti", nameOf (c) + " non si vede " + when); continue; }
            int bad = 0, n = 0;
            Component* over = nullptr; Pt where;
            for (int iy = 0; iy < 5; ++iy)
                for (int ix = 0; ix < 7; ++ix)
                {
                    const Pt p ((float) b.getX() + 2.5f + ((float) b.getWidth() - 5.0f) * (float) ix / 6.0f, (float) b.getY() + 2.5f + ((float) b.getHeight() - 5.0f) * (float) iy / 4.0f);
                    if (auto* s = dynamic_cast<juce::Slider*> (c); s != nullptr && s->isRotary() && dynamic_cast<AuditionFx::EditorBase*> (&root) != nullptr
                        && ! AuditionFx::PluginLook::knobCircle (s->getLocalBounds().toFloat(), *s).contains (c->getLocalPoint (&root, p))) continue;   // angoli vuoti
                    if (! c->hitTest ((int) c->getLocalPoint (&root, p).x, (int) c->getLocalPoint (&root, p).y)) continue;
                    auto* hit = host->getComponentAt (host->getLocalPoint (&root, p));
                    ++n;
                    if (hit != c && ! c->isParentOf (hit)) { ++bad; over = hit; where = p; }
                }
            check (bad == 0, "coperti", nameOf (c) + " e' coperto per " + String (bad) + " punti su " + String (n) + " da " + nameOf (over) + " in " + where.toString() + " (finestra " + host->getLocalPoint (&root, where).toString() + " di " + String (host->getWidth()) + "x" + String (host->getHeight()) + ") " + when);
        }
    }

    //============================================================================== editor degli effetti
    struct Stage
    {
        std::unique_ptr<juce::AudioPluginInstance> fx;
        std::unique_ptr<ScaledContent> sc;
        juce::AudioProcessorEditor* ed = nullptr;
        int w = 0, h = 0;
    };
    std::unique_ptr<FxLook> fxLook;

    void createFx (Stage& s, int k)
    {
        s.fx = AuditionFx::create (AuditionFx::describe (AuditionFx::infos()[(size_t) k]));
        s.fx->setRateAndBufferSizeDetails (48000.0, 480);
        s.fx->prepareToPlay (48000.0, 480);
    }
    void openEditor (Stage& s, float scale)   // come PluginWindow
    {
        s.ed = s.fx->createEditorAndMakeActive();
        s.w = s.ed->getWidth(); s.h = s.ed->getHeight();
        s.ed->setLookAndFeel (fxLook.get());
        s.sc = std::make_unique<ScaledContent> (s.ed, s.w, s.h, ScaledContent::Mode::fit);
        setScale (s, scale);
        host->addAndMakeVisible (*s.sc);
    }
    void setScale (Stage& s, float scale)
    {
        const int w = juce::roundToInt ((float) s.w * scale), h = juce::roundToInt ((float) s.h * scale);
        host->setSize (w, h);
        s.sc->setBounds (0, 0, w, h);
    }
    void closeEditor (Stage& s)
    {
        if (auto* e = s.fx->getActiveEditor()) s.fx->editorBeingDeleted (e);
        s.sc.reset();
        s.ed = nullptr;
    }
    static Params values (juce::AudioProcessor& p) { Params v; for (auto* q : p.getParameters()) v.push_back (q->getValue()); return v; }
    static std::vector<int> changed (const Params& a, const Params& b)
    {
        std::vector<int> r;
        for (size_t i = 0; i < a.size(); ++i) if (std::abs (a[i] - b[i]) > 1.0e-6f) r.push_back ((int) i);
        return r;
    }
    static String names (juce::AudioProcessor& p, const std::vector<int>& idx)
    {
        juce::StringArray s;
        for (int i : idx) s.add (p.getParameters()[i]->getName (64));
        return s.isEmpty() ? String ("nessuno") : s.joinIntoString (", ");
    }
    static juce::RangedAudioParameter& param (juce::AudioProcessor& p, int i) { return *dynamic_cast<juce::RangedAudioParameter*> (p.getParameters()[i]); }
    static void setReal (juce::RangedAudioParameter& p, float v) { p.setValueNotifyingHost (p.convertTo0to1 (v)); }

    /** Punto da afferrare: centro dell'anello (manopole) o il cursore disegnato (barre). */
    Pt grip (juce::Slider& s) const
    {
        if (s.isRotary()) return at (s, AuditionFx::PluginLook::knobCircle (s.getLocalBounds().toFloat(), s).getCentre());
        const float pos = s.getPositionOfValue (s.getValue());
        return at (s, s.isVertical() ? Pt ((float) s.getWidth() * 0.5f, pos) : Pt (pos, (float) (s.getSliderStyle() == juce::Slider::LinearHorizontal ? s.getHeight() / 2 : s.getHeight() / 2)));
    }
    static double prop (juce::Slider& s) { return s.valueToProportionOfLength (s.getValue()); }
    static bool nearProp (juce::Slider& s, double got, double want)
    {
        const double v = s.proportionOfLengthToValue (juce::jlimit (0.0, 1.0, want)), step = s.getInterval();
        const double lo = s.valueToProportionOfLength (juce::jmax (s.getMinimum(), v - step)), hi = s.valueToProportionOfLength (juce::jmin (s.getMaximum(), v + step));
        return got >= lo - 0.012 && got <= hi + 0.012;
    }

    /** Prova ogni voce delle scelte e gli estremi delle manopole finche' il comando si accende. */
    void enableByChoice (Stage& s, Component& c)
    {
        for (auto* q : s.fx->getParameters())
        {
            if (c.isEnabled()) return;
            const float old = q->getValue();
            for (float v : { 0.0f, 0.5f, 1.0f }) { q->setValueNotifyingHost (v); frames (5); if (c.isEnabled()) return; }
            q->setValueNotifyingHost (old); frames (3);
        }
    }
    /** Clic sul numero della manopola: campo per scrivere il valore. Invio conferma, Esc annulla, un clic altrove conferma. */
    void typeValue (Stage& s, juce::Slider& sl, const String& who, int idx)
    {
        auto* v = dynamic_cast<AuditionFx::ValueSlider*> (&sl);
        if (v == nullptr || ! v->isRotary()) return;
        const auto p0 = values (*s.fx);
        auto open = [&]
        {
            click (at (sl, v->numberArea().getCentre()));
            framesMs (juce::MouseEvent::getDoubleClickTimeout() + 60);
            for (int i = 0; i < 100 && ! v->isEditing(); ++i) frames (1);   // computer carico: il timer puo' arrivare tardi
            return check (v->isEditing() && v->getField() != nullptr && v->getField()->hasKeyboardFocus (true), "valori scritti", who + ": il clic sul numero non apre il campo");
        };
        if (! open()) return;
        check (changed (p0, values (*s.fx)).empty(), "valori scritti", who + ": aprire il campo cambia " + names (*s.fx, changed (p0, values (*s.fx))));
        const auto fb = s.ed->getLocalArea (v->getField(), v->getField()->getLocalBounds());
        check (s.ed->getLocalBounds().contains (fb), "valori scritti", who + ": il campo esce dalla finestra");
        const double target = sl.snapValue (sl.proportionOfLengthToValue (0.7), juce::Slider::notDragging);
        const auto text = sl.getTextFromValue (target).trim();   // come lo mostra la manopola, unita' compresa
        v->getField()->setText (text, false);
        key (juce::KeyPress::returnKey); frames (3);
        const double shown = sl.getTextFromValue (sl.getValue()).trim() == text ? 0.7 : prop (sl);
        check (! v->isEditing() && nearProp (sl, shown, 0.7), "valori scritti", who + ": scritto '" + text + "', mostra '" + sl.getTextFromValue (sl.getValue()).trim() + "'");
        const auto ch = changed (p0, values (*s.fx));
        check (ch.size() == 1 && ch[0] == idx, "un solo parametro", who + ": scrivendo cambiano " + names (*s.fx, ch));
        const double kept = sl.getValue();
        if (! open()) return;
        v->getField()->setText ("1", false);
        key (juce::KeyPress::escapeKey); frames (2);
        check (! v->isEditing() && sl.getValue() == kept, "valori scritti", who + ": Esc non annulla");
        if (! open()) return;
        v->getField()->setText ("ciao", false);
        click (at (*s.ed, { 200.0f, 4.0f })); frames (2);
        check (! v->isEditing() && sl.getValue() == kept, "valori scritti", who + ": testo non valido, il valore passa a " + String (sl.getValue()));
        frames (2); checkPixels ("campo del valore, " + who);
    }
    std::map<int, String> owners;   // parametro -> manopola che lo comanda
    void own (int idx, const String& who)
    {
        const auto it = owners.find (idx);
        const String other = it != owners.end() ? it->second : String();
        check (other.isEmpty() || other == who, "un solo parametro", who + " comanda lo stesso parametro di " + other);
        owners[idx] = who;
    }
    void testSlider (Stage& s, juce::Slider& sl, bool deep)
    {
        auto& p = *s.fx;
        const auto who = nameOf (&sl);
        if (! sl.isEnabled())   // spenta da un interruttore: si prova ad accenderlo
        {
            for (auto* q : p.getParameters())
                if (auto* b = dynamic_cast<juce::AudioParameterBool*> (q))
                {
                    const float old = b->get() ? 1.0f : 0.0f;
                    b->setValueNotifyingHost (1.0f - old); frames (5);
                    if (sl.isEnabled()) break;
                    b->setValueNotifyingHost (old);
                }
            enableByChoice (s, sl);
            frames (4);
            if (! check (sl.isEnabled(), "manopole", who + " resta sempre disattivata")) return;
        }
        sl.setValue (sl.proportionOfLengthToValue (0.4), juce::sendNotificationSync);
        const float px = (float) s.sc->getWidth() / (float) s.w;
        const auto p0 = values (p);
        const double from = prop (sl);
        auto g = grip (sl);
        auto* hit = host->getComponentAt (g);
        if (! check (hit == &sl || sl.isParentOf (hit), "coperti", who + ": nel punto disegnato risponde " + nameOf (hit))) return;
        if (deep) check (sl.getTooltip().isNotEmpty(), "suggerimenti", who + " senza suggerimento");

        // trascinamento: verso l'alto (manopole e barre verticali) o a destra
        const bool rotary = sl.isRotary(), vert = sl.isVertical();
        double want = from + 0.2;
        Pt d (0.0f, -44.0f * px);
        if (! rotary)
        {
            const double a = sl.getPositionOfValue (sl.proportionOfLengthToValue (0.4)), b = sl.getPositionOfValue (sl.proportionOfLengthToValue (0.6));
            d = vert ? Pt (0.0f, (float) (b - a) * px) : Pt ((float) (b - a) * px, 0.0f);
        }
        drag (g, g + d, left(), [&] { if (deep) { frames (2); checkPixels ("aver trascinato (tasto ancora premuto) " + who); } });
        const auto p1 = values (p);
        const auto ch = changed (p0, p1);
        check (nearProp (sl, prop (sl), want), "manopole", who + ": trascinata da " + String (from, 3) + " doveva arrivare a " + String (want, 3) + ", e' a " + String (prop (sl), 3));
        if (! check (ch.size() == 1, "un solo parametro", who + ": trascinando cambiano: " + names (p, ch))) return;
        const int idx = ch[0];
        check (std::abs (param (p, idx).convertFrom0to1 (p1[(size_t) idx]) - (float) sl.getValue()) <= 1.0e-3f * (float) (sl.getMaximum() - sl.getMinimum()), "manopole",
               who + ": il parametro " + param (p, idx).getName (64) + " non ha il valore mostrato");
        if (deep)
        {
            own (idx, who);
            line ("  " + who + " -> " + param (p, idx).getName (64));
        }
        // in basso
        g = grip (sl);
        const double hi = prop (sl);
        drag (g, g - d, left());
        check (nearProp (sl, prop (sl), hi - 0.2), "manopole", who + ": trascinata indietro da " + String (hi, 3) + " e' a " + String (prop (sl), 3));
        // rotella
        g = grip (sl);
        double was = prop (sl);
        const auto pw = values (p);
        wheel (g, 0.3f);
        check (prop (sl) > was, "rotella", who + ": rotella in su non alza il valore");
        const auto cw = changed (pw, values (p));
        check (cw.size() == 1 && cw[0] == idx, "un solo parametro", who + ": con la rotella cambiano: " + names (p, cw));
        was = prop (sl);
        wheel (grip (sl), -0.3f);
        check (prop (sl) < was, "rotella", who + ": rotella in giu' non abbassa il valore");
        if (deep) typeValue (s, sl, who, idx);
        // doppio clic: valore di partenza del parametro
        doubleClick (grip (sl));
        pump (5);
        const float def = static_cast<juce::AudioProcessorParameter&> (param (p, idx)).getDefaultValue();
        const bool textBar = sl.getSliderStyle() == juce::Slider::LinearBar;   // tabella dell'equalizzatore: il clic scrive il numero
        if (! textBar)
            check (std::abs (param (p, idx).getValue() - def) < 2.0e-3f, "doppio clic", who + ": dopo il doppio clic vale " + String (sl.getValue()) + ", il valore di partenza e' "
                                                                                  + String (param (p, idx).convertFrom0to1 (def)));
        else if (auto eds = all<juce::TextEditor> (sl); check (! eds.empty(), "testo", who + ": il clic non apre la casella di testo"))
        {
            const double target = sl.snapValue (sl.proportionOfLengthToValue (0.7), juce::Slider::notDragging);
            eds[0]->setText (String (target, 2), false);
            key (juce::KeyPress::returnKey);
            pump (10);
            check (nearProp (sl, prop (sl), 0.7), "testo", who + ": scritto " + String (target, 2) + ", vale " + String (sl.getValue()));
        }
        const auto cd = changed (p0, values (p));
        check (cd.empty() || (cd.size() == 1 && cd[0] == idx), "un solo parametro", who + ": alla fine sono cambiati anche: " + names (p, cd));
        if (deep) { frames (3); checkPixels ("rotella e doppio clic su " + who); }
    }

    void testToggle (Stage& s, juce::ToggleButton& b, bool deep)
    {
        auto& p = *s.fx;
        const auto who = nameOf (&b);
        enableByChoice (s, b);
        if (! check (b.isEnabled(), "interruttori", who + " resta sempre disattivato")) return;
        // centro della pillola disegnata (con "bq.left" sta a sinistra nella sua cella)
        const auto r = b.getLocalBounds().toFloat().reduced (3.0f);
        const float pw = juce::jmin (r.getWidth(), juce::GlyphArrangement::getStringWidth (juce::Font (AuditionFx::uiFont (13.5f)), b.getButtonText()) + 42.0f);
        const auto g = at (b, { b.getProperties().contains ("bq.left") ? r.getX() + pw * 0.5f : r.getCentreX(), r.getCentreY() });
        auto* hit = host->getComponentAt (g);
        if (! check (hit == &b, "coperti", who + ": nel punto disegnato risponde " + nameOf (hit))) return;
        if (deep) check (b.getTooltip().isNotEmpty(), "suggerimenti", who + " senza suggerimento");
        const bool radio = b.getRadioGroupId() != 0, was = b.getToggleState();
        const auto p0 = values (p);
        click (g); frames (4);
        const auto ch = changed (p0, values (p));
        if (radio)
        {
            check (b.getToggleState() && ch.size() == (was ? 0u : 1u), "interruttori", who + ": clic, cambiano " + names (p, ch));
            if (was) return;
        }
        else
        {
            check (b.getToggleState() != was, "interruttori", who + ": il clic non cambia lo stato");
            check (ch.size() == 1, "un solo parametro", who + ": clic, cambiano " + names (p, ch));
            if (ch.size() == 1 && deep) { own (ch[0], who); line ("  " + who + " -> " + param (p, ch[0]).getName (64)); }
            if (deep) checkPixels ("clic su " + who);
            click (g); frames (4);
            check (changed (p0, values (p)).empty(), "interruttori", who + ": il secondo clic non torna allo stato di prima");
        }
        if (deep) checkPixels ("secondo clic su " + who);
    }

    void testCombo (Stage& s, juce::ComboBox& c, bool deep)
    {
        auto& p = *s.fx;
        const auto who = nameOf (&c);
        auto* hit = host->getComponentAt (centre (c));
        if (! check (hit == &c || c.isParentOf (hit), "coperti", who + ": nel punto disegnato risponde " + nameOf (hit))) return;
        if (deep) check (c.getTooltip().isNotEmpty(), "suggerimenti", who + " senza suggerimento");
        const auto p0 = values (p);
        menuPlace (true);
        click (centre (c)); frames (4);
        auto* m = modal();
        if (! check (m != nullptr, "menu", who + ": il clic non apre il menu")) { menuPlace (false); return; }
        check (menuFits (*m), "menu", who + ": il menu esce dalla finestra: " + host->getLocalArea (m, m->getLocalBounds()).toString());
        m->keyPressed (juce::KeyPress (juce::KeyPress::escapeKey)); frames (6);
        check (modal() == nullptr, "menu", who + ": Esc non chiude il menu");
        closeMenus();
        check (changed (p0, values (p)).empty(), "menu", who + ": aprire e chiudere il menu cambia " + names (p, changed (p0, values (p))));
        if (deep) checkPixels ("menu aperto e chiuso su " + who);
        const int before = c.getSelectedItemIndex();
        menuPlace (true);
        click (centre (c)); frames (12);
        if (m = modal(); m != nullptr)
        {
            m->keyPressed (juce::KeyPress (juce::KeyPress::downKey));
            m->keyPressed (juce::KeyPress (juce::KeyPress::returnKey));
        }
        for (int i = 0; i < 40 && modal() != nullptr; ++i) frames (1);
        frames (4);
        if (c.getSelectedItemIndex() == before)   // menu chiuso da solo (programma in secondo piano, computer carico): si riprova una volta
        {
            closeMenus(); menuPlace (true);
            click (centre (c)); frames (20);
            if (m = modal(); m != nullptr) { m->keyPressed (juce::KeyPress (juce::KeyPress::downKey)); m->keyPressed (juce::KeyPress (juce::KeyPress::returnKey)); }
            for (int i = 0; i < 40 && modal() != nullptr; ++i) frames (1);
            frames (4);
        }
        const auto ch = changed (p0, values (p));
        check (c.getSelectedItemIndex() != before, "menu", who + ": scegliere la voce successiva non cambia nulla");
        if (deep) line ("  " + who + " -> " + names (p, ch));
        check (! ch.empty(), "un solo parametro", who + ": la scelta non cambia nessun parametro");
        if (deep && ch.size() == 1) { own (ch[0], who); }
        closeMenus();
        if (deep) checkPixels ("scelta nel menu " + who);
    }

    void testEq (Stage& s)
    {
        auto& e = dynamic_cast<AuditionFx::ParametricEQ&> (*s.fx);
        auto& ed = dynamic_cast<AuditionFx::EQEditor&> (*s.ed);
        constexpr int B = AuditionFx::ParametricEQ::numBands, n = B + 4;
        std::vector<juce::AudioParameterBool*> on { e.hpOn, e.lsOn };
        std::vector<juce::AudioParameterFloat*> f { e.hpFreq, e.lsFreq }, g { nullptr, e.lsGain }, q { nullptr, nullptr };
        for (int b = 0; b < B; ++b) { on.push_back (e.bOn[b]); f.push_back (e.bFreq[b]); g.push_back (e.bGain[b]); q.push_back (e.bQ[b]); }
        on.push_back (e.hsOn); f.push_back (e.hsFreq); g.push_back (e.hsGain); q.push_back (nullptr);
        on.push_back (e.lpOn); f.push_back (e.lpFreq); g.push_back (nullptr); q.push_back (nullptr);
        const float freqs[] = { 35, 80, 180, 400, 900, 2000, 4500, 9500, 17000 };
        for (int range = 0; range < 2; ++range)
        {
            *e.range30 = range == 0;
            const float span = range == 0 ? 15.0f : 48.0f;
            const String r = range == 0 ? " (scala 30 dB)" : " (scala 96 dB)";
            for (int i = 0; i < n; ++i) { *on[(size_t) i] = i % 2 == 0; setReal (*f[(size_t) i], freqs[i]); if (g[(size_t) i] != nullptr) setReal (*g[(size_t) i], i % 2 ? span * 0.3f : -span * 0.3f); }
            frames (4);
            auto node = [&] (int i) { return (ed.*peek (InteractionPeek::EqNode())) (i, span); };
            for (int i = 0; i < n; ++i)
            {
                const String who = "punto " + on[(size_t) i]->getName (64).upToLastOccurrenceOf (" ", false, false) + r;
                const float px = (float) s.sc->getWidth() / (float) s.w;
                const auto c = node (i);
                auto* hit = host->getComponentAt (at (ed, c));
                if (! check (hit == &ed, "coperti", who + " coperto da " + nameOf (hit))) continue;
                const auto p0 = values (e);
                const bool wasOn = on[(size_t) i]->get();
                const float x1 = c.x + 24.0f, y1 = c.y + (c.y > 220.0f ? -30.0f : 30.0f);
                drag (at (ed, c), at (ed, { x1, y1 }), left(), [&] { if (range == 0) { frames (3); checkPixels ("trascinamento del " + who); } });
                frames (3);
                const auto now = node (i);
                check (std::abs (now.x - x1) < 1.5f && (g[(size_t) i] == nullptr || std::abs (now.y - y1) < 1.5f), "nodi EQ", who + ": trascinato a " + Pt (x1, y1).toString() + ", e' a " + now.toString());
                check (on[(size_t) i]->get(), "nodi EQ", who + ": trascinandolo non si accende");
                std::vector<int> extra;
                for (int k : changed (p0, values (e)))
                {
                    auto* prm = e.getParameters()[k];
                    if (prm != f[(size_t) i] && prm != g[(size_t) i] && ! (prm == on[(size_t) i] && ! wasOn)) extra.push_back (k);
                }
                check (extra.empty(), "un solo parametro", who + ": trascinandolo cambiano anche " + names (e, extra));
                // un clic fermo non sposta il punto
                const auto pc = values (e);
                click (at (ed, node (i) + Pt (5.0f, 4.0f))); frames (2);
                check (changed (pc, values (e)).empty(), "nodi EQ", who + ": un clic senza muovere cambia " + names (e, changed (pc, values (e))));
                // preso di lato e mosso di un pixel: si sposta di un pixel, non salta sotto il puntatore
                const auto before = node (i);
                drag (at (ed, before + Pt (8.0f, 0.0f)), at (ed, before + Pt (9.0f, 0.0f)), left());
                check (std::abs (node (i).x - before.x - 1.0f) < 2.5f, "nodi EQ (presa)", who + ": preso 8 px a lato e mosso di 1 px, salta di " + String (node (i).x - before.x, 1) + " px");
                // rotella
                if (q[(size_t) i] != nullptr)
                {
                    const auto pq = values (e);
                    const float q0 = q[(size_t) i]->get();
                    wheel (at (ed, node (i)), 0.3f);
                    const auto cq = changed (pq, values (e));
                    check (cq.size() == 1 && q[(size_t) i]->get() > q0, "rotella", who + ": rotella, cambiano " + names (e, cq));
                }
                // doppio clic: accende e spegne
                const bool st = on[(size_t) i]->get();
                doubleClick (at (ed, node (i))); frames (4);
                check (on[(size_t) i]->get() != st, "doppio clic", who + ": il doppio clic non spegne la banda");
                doubleClick (at (ed, node (i))); frames (4);
                check (on[(size_t) i]->get() == st, "doppio clic", who + ": il doppio clic su una banda spenta non la accende");
                juce::ignoreUnused (px);
            }
            checkPixels ("prove dei punti" + r);
        }
        // fuori dal grafico: resta ai bordi
        *e.range30 = true; *e.bOn[0] = true; setReal (*e.bFreq[0], 1000.0f); setReal (*e.bGain[0], 0.0f);
        frames (3);
        const auto c = (ed.*peek (InteractionPeek::EqNode())) (2, 15.0f);
        drag (at (ed, c), at (ed, { -50.0f, -50.0f }), left());
        check (e.bFreq[0]->get() <= 20.5f && e.bGain[0]->get() >= 14.9f, "nodi EQ", "trascinato fuori in alto a sinistra: " + String (e.bFreq[0]->get()) + " Hz, " + String (e.bGain[0]->get()) + " dB");
        frames (3); checkPixels ("punto trascinato fuori dal grafico");
    }

    void testMultiband (Stage& s)
    {
        auto& m = dynamic_cast<AuditionFx::MultibandCompressor&> (*s.fx);
        Component* disp = nullptr;
        for (auto* c : s.ed->getChildren()) if (c->isVisible() && String (typeid (*c).name()).contains ("Display")) disp = c;
        if (! check (disp != nullptr, "multibanda", "spettro non trovato")) return;
        const auto r = AuditionFx::GraphFace::plotOf (disp->getLocalBounds()).toFloat();   // zona del disegno: spettro da 0 a -72 dB
        auto x = [&] (float hz) { return r.getX() + r.getWidth() * std::log (hz / 20.0f) / std::log (22000.0f / 20.0f); };
        auto P = [&] (float px, float py) { return at (*disp, { px, py }); };
        const float my = r.getCentreY();
        setReal (*m.xLow, 200.0f); setReal (*m.xHigh, 3000.0f); frames (3);
        for (int i = 0; i < 2; ++i)
        {
            auto* prm = i == 0 ? m.xLow : m.xHigh;
            const auto p0 = values (m);
            const float x0 = x (prm->get());
            drag (P (x0, my), P (x0 + 40.0f, my), left(), [&] { frames (3); checkPixels ("trascinamento dell'incrocio"); });
            const auto ch = changed (p0, values (m));
            check (ch.size() == 1 && std::abs (x (prm->get()) - x0 - 40.0f) < 2.0f, "multibanda", "incrocio " + String (i + 1) + ": spostato di " + String (x (prm->get()) - x0, 1) + " px invece di 40; cambiano " + names (m, ch));
        }
        // incroci uno contro l'altro: restano in ordine
        drag (P (x (m.xLow->get()), my), P (r.getRight() - 5.0f, my), left());
        check (m.xLow->get() < m.xHigh->get(), "multibanda", "l'incrocio basso supera quello alto: " + String (m.xLow->get()) + " / " + String (m.xHigh->get()));
        setReal (*m.xLow, 200.0f); setReal (*m.xHigh, 3000.0f); frames (3);
        const float bx[] = { x (70.0f), x (800.0f), x (8000.0f) };
        for (int k = 0; k < 3; ++k)
        {
            auto& b = m.band[k];
            const String who = "banda " + String (k + 1);
            setReal (*b.threshold, -30.0f); setReal (*b.gain, 0.0f); frames (2);
            auto p0 = values (m);
            drag (P (bx[k], my), P (bx[k], my + 40.0f), left(), [&] { frames (3); checkPixels ("trascinamento della soglia, " + who); });
            check (std::abs (b.threshold->get() - (-30.0f - 40.0f * 72.0f / r.getHeight())) < 0.6f && changed (p0, values (m)).size() == 1, "multibanda",
                   who + ": soglia " + String (b.threshold->get(), 1) + " dopo 40 px in giu' (attesa " + String (-30.0f - 40.0f * 72.0f / r.getHeight(), 1) + "); cambiano " + names (m, changed (p0, values (m))));
            p0 = values (m);
            drag (P (bx[k], my), P (bx[k], my - 40.0f), left (juce::ModifierKeys::ctrlModifier));
            check (std::abs (b.gain->get() - 40.0f * 36.0f / r.getHeight()) < 0.6f && changed (p0, values (m)).size() == 1, "multibanda", who + ": Ctrl + trascina, guadagno " + String (b.gain->get(), 1) + "; cambiano " + names (m, changed (p0, values (m))));
            p0 = values (m);
            const float r0 = b.ratio->get();
            wheel (P (bx[k], my), 0.3f);
            check (b.ratio->get() > r0 && changed (p0, values (m)).size() == 1, "rotella", who + ": rotella sullo spettro, cambiano " + names (m, changed (p0, values (m))));
            p0 = values (m);
            doubleClick (P (bx[k], my)); frames (4);
            check (b.bypass->get() && changed (p0, values (m)).size() == 1, "doppio clic", who + ": doppio clic, cambiano " + names (m, changed (p0, values (m))));
            checkPixels (who + " esclusa");
            doubleClick (P (bx[k], my)); frames (4);
            move (P (bx[k], my)); frames (3); checkPixels ("puntatore sulla " + who);
            move ({ 5.0f, 5.0f }); frames (3); checkPixels ("puntatore uscito dalla " + who);
        }
    }

    /** Equilibrio tonale: zone, bordi della zona d'azione e limite della correzione si muovono sul grafico; obiettivi. */
    void testTonal (Stage& s)
    {
        auto& t = dynamic_cast<AuditionFx::TonalBalance&> (*s.fx);
        auto& ed = dynamic_cast<AuditionFx::TonalBalanceEditor&> (*s.ed);
        for (auto* q : t.getParameters()) q->setValueNotifyingHost (q->getDefaultValue());
        auto atDefault = [] (juce::AudioProcessorParameter& q) { return std::abs (q.getValue() - q.getDefaultValue()) < 1.0e-3f; };
        for (bool open : { false, true })
        {
            if (t.expertOpen != open) { const auto p0 = values (t); click (centre (ed.expertButton())); frames (4); check (t.expertOpen == open && changed (p0, values (t)).empty(), "sezione esperta", "il pulsante non la apre o cambia un parametro"); }
            checkPixels (open ? "sezione esperta aperta" : "sezione esperta chiusa");
            Component* disp = nullptr;
            for (auto* c : s.ed->getChildren()) if (c->isVisible() && String (typeid (*c).name()).contains ("Display")) disp = c;
            if (! check (disp != nullptr, "equilibrio", "grafico non trovato")) return;
            const auto r = AuditionFx::GraphFace::plotOf (disp->getLocalBounds()).toFloat();
            auto P = [&] (Pt p) { return at (*disp, p); };
            const String where = open ? " (esperti aperti)" : "";
            const float dy = r.getHeight() * 0.12f;
            for (int b = 0; b < 4; ++b)
            {
                const String who = "zona " + String (b + 1) + where;
                setReal (*t.level[b], 0.0f); frames (2);
                auto p0 = values (t);
                const auto h = ed.handleAt (b, r);
                const Pt to (h.x + 20.0f, h.y - dy);
                drag (P (h), P (to), left(), [&] { frames (3); checkPixels ("trascinamento della " + who); });
                const auto now = ed.handleAt (b, r);
                auto ch = changed (p0, values (t));
                check (now.getDistanceFrom (to) < 2.0f && ch.size() == 2, "equilibrio", who + ": trascinata a " + to.toString() + ", e' a " + now.toString() + "; cambiano " + names (t, ch));
                p0 = values (t);
                click (P (now + Pt (6.0f, 4.0f))); frames (2);
                check (changed (p0, values (t)).empty(), "equilibrio", who + ": un clic fermo cambia " + names (t, changed (p0, values (t))));
                drag (P (now + Pt (8.0f, 0.0f)), P (now + Pt (9.0f, 0.0f)), left());
                check (std::abs (ed.handleAt (b, r).x - now.x - 1.0f) < 1.5f, "equilibrio", who + ": presa di lato salta di " + String (ed.handleAt (b, r).x - now.x, 1) + " px");
                p0 = values (t);
                const float l0 = t.level[b]->get();
                wheel (P (ed.handleAt (b, r)), 0.3f);
                ch = changed (p0, values (t));
                check (ch.size() == 1 && t.level[b]->get() > l0, "rotella", who + ": cambiano " + names (t, ch));
                doubleClick (P (ed.handleAt (b, r))); frames (3);
                check (std::abs (t.level[b]->get()) < 0.01f && atDefault (*t.freq[b]), "doppio clic", who + ": non torna neutra");
                *t.bandOn[b] = false; frames (3);
                checkPixels (who + " spenta");
                const auto off = ed.handleAt (b, r);
                drag (P (off), P (off + Pt (0.0f, dy)), left()); frames (2);
                check (t.bandOn[b]->get() && t.level[b]->get() < -0.5f, "equilibrio", who + ": trascinandola da spenta non si accende");
                doubleClick (P (ed.handleAt (b, r))); frames (2);
            }
            for (int i : { 4, 5 })
            {
                auto* prm = i == 4 ? t.limLo : t.limHi;
                const String who = String (i == 4 ? "bordo sinistro" : "bordo destro") + where;
                auto p0 = values (t);
                const auto h = ed.handleAt (i, r);
                const float dx = i == 4 ? 90.0f : -90.0f;
                drag (P (h), P (h + Pt (dx, 0.0f)), left(), [&] { frames (3); checkPixels ("trascinamento del " + who); });
                auto ch = changed (p0, values (t));
                check (ch.size() == 1 && std::abs (ed.handleAt (i, r).x - h.x - dx) < 6.0f, "equilibrio", who + ": spostato di " + String (ed.handleAt (i, r).x - h.x, 1) + " px invece di " + String (dx) + "; cambiano " + names (t, ch));
                drag (P (ed.handleAt (i, r)), P ({ i == 4 ? r.getRight() - 8.0f : r.getX() + 8.0f, ed.handleAt (i, r).y }), left());
                check (t.limLo->get() * 1.4f < t.limHi->get(), "equilibrio", who + ": i bordi si incrociano, " + String (t.limLo->get()) + " / " + String (t.limHi->get()));
                doubleClick (P (ed.handleAt (i, r))); frames (3);
                check (atDefault (*prm), "doppio clic", who + ": non si toglie");
            }
            setReal (*t.maxDb, 9.0f); frames (3);
            auto p0 = values (t);
            const auto h = ed.handleAt (6, r);
            drag (P (h), P (h + Pt (0.0f, dy)), left(), [&] { frames (3); checkPixels ("trascinamento del limite"); });
            check (changed (p0, values (t)).size() == 1 && std::abs (ed.handleAt (6, r).y - h.y - dy) < 2.0f, "equilibrio", "limite della correzione" + where + ": " + String (t.maxDb->get(), 1) + " dB; cambiano " + names (t, changed (p0, values (t))));
            setReal (*t.maxDb, 12.0f); frames (2);
        }
        // obiettivi: ognuno viene riconosciuto; ritoccata una zona diventa "Personalizzato"
        for (int i = 1; i <= ed.goalBox().getNumItems(); ++i)
        {
            ed.goalBox().setSelectedId (i, juce::sendNotificationSync); frames (4);
            check (ed.goalBox().getSelectedId() == i, "obiettivi", "scelto il numero " + String (i) + ", mostra " + String (ed.goalBox().getSelectedId()));
        }
        checkPixels ("scelta degli obiettivi");
        setReal (*t.level[1], 3.3f); frames (4);
        check (ed.goalBox().getSelectedId() == 0, "obiettivi", "dopo un ritocco mostra ancora " + ed.goalBox().getText());
        checkPixels ("obiettivo personalizzato");
        *t.delta = true; frames (4); checkPixels ("ascolto della differenza");
        *t.delta = false; frames (4);
    }

    void testPitch (Stage& s)
    {
        auto& a = dynamic_cast<AuditionFx::PitchCorrector&> (*s.fx);
        auto& ed = dynamic_cast<AuditionFx::PitchCorrectorEditor&> (*s.ed);
        for (int k = 0; k < 12; ++k)
        {
            const auto cell = ed.noteCell (k).toFloat();
            const Pt p (cell.getCentreX(), cell.getBottom() - (ed.isBlack (k) ? cell.getHeight() * 0.3f : 12.0f));
            auto* hit = host->getComponentAt (at (ed, p));
            if (! check (hit == &ed, "coperti", "tasto " + String (k) + " coperto da " + nameOf (hit))) continue;
            const int before = a.activeNotes();
            move (at (ed, p)); frames (2);
            click (at (ed, p)); frames (3);
            check (a.activeNotes() == (before ^ (1 << k)), "tastiera", "tasto " + String (k) + ": note da " + String::toHexString (before) + " a " + String::toHexString (a.activeNotes()));
            checkPixels ("clic sul tasto " + String (k));
        }
        move ({ 3.0f, 3.0f }); frames (3); checkPixels ("puntatore uscito dalla tastiera");
    }

    /** "Voce a scatti": gesti sulla linea del tempo, manopole del blocco, tasti, scene, A/B e Reset. */
    void testGlitch (Stage& s)
    {
        namespace G = GlitchDsp;
        auto& a = dynamic_cast<AuditionFx::Glitch&> (*s.fx);
        auto& ed = dynamic_cast<AuditionFx::GlitchEditor&> (*s.ed);
        auto& tl = ed.testLine();
        auto scene = [&] { return a.copyBank().s[a.scene->getIndex()]; };
        auto cell = [&] (float step, int lane) { const auto sc = scene(); const float w = (float) tl.getWidth() - 20.0f, h = ((float) tl.getHeight() - 32.0f) / 4.0f; return at (tl, { 10.0f + w * step / (float) sc.steps(), 24.0f + h * ((float) lane + 0.5f) }); };
        auto text = [&] { String t; const auto sc = scene(); for (int i = 0; i < sc.count; ++i) t << AuditionFx::Glitch::write (sc.b[i], true) << "\n"; return t; };
        auto settle = [&] (const String& what) { frames (4); checkPixels (what); };
        a.changeBank ([] (G::Bank& b) { AuditionFx::Glitch::factoryBank (b); });
        *a.scene = 0; *a.amount = 100.0f; settle ("scene di fabbrica");
        const auto p0 = values (*s.fx);
        const auto start = text(); const int n0 = scene().count;

        click (cell (1.5f, 2)); settle ("blocco disegnato con un clic");
        auto one = [&] { const auto sc = scene(); const auto* b = sc.find (ed.testSelected()); return b != nullptr ? *b : G::Block(); };
        check (scene().count == n0 + 1 && one().start == 1 && one().len == 1 && one().lane == 2, "linea del tempo", "clic su vuoto: " + AuditionFx::Glitch::write (one(), true));
        drag (cell (4.5f, 3), cell (8.5f, 3), left()); settle ("blocco disegnato trascinando");
        check (one().start == 4 && one().len == 5 && one().lane == 3, "linea del tempo", "trascinare su vuoto: inizio " + String (one().start) + " durata " + String (one().len));
        drag (cell (6.5f, 3), cell (9.5f, 1), left()); settle ("blocco spostato");
        check (one().start == 7 && one().len == 5 && one().lane == 1, "linea del tempo", "spostare: inizio " + String (one().start) + " durata " + String (one().len) + " pista " + String (one().lane));
        { const auto r = ed.testBlock (ed.testSelected()); drag (at (tl, { r.getRight() - 3.0f, r.getCentreY() }), at (tl, { r.getRight() + r.getWidth() * 0.4f, r.getCentreY() }), left()); settle ("bordo destro allungato"); }
        check (one().start == 7 && one().len == 7, "linea del tempo", "allungare a destra: durata " + String (one().len));
        { const auto r = ed.testBlock (ed.testSelected()); drag (at (tl, { r.getX() + 3.0f, r.getCentreY() }), at (tl, { r.getX() + r.getWidth() * 2.0f / 7.0f + 3.0f, r.getCentreY() }), left()); settle ("bordo sinistro accorciato"); }
        check (one().start == 9 && one().len == 5, "linea del tempo", "accorciare da sinistra: inizio " + String (one().start) + " durata " + String (one().len));
        {
            // sopra a un altro blocco: quello sotto si accorcia, e se si torna indietro riappare intero
            const auto before = text(); const int id = ed.testSelected();
            clock += 1000; press (cell (11.5f, 1), left()); send (*host->peer, cell (14.5f, 0), left()); frames (2);
            const auto over = text();
            send (*host->peer, cell (11.5f, 1), left()); frames (2); release (cell (11.5f, 1)); settle ("andata e ritorno sopra un altro blocco");
            check (over != before && text() == before && ed.testSelected() == id, "linea del tempo", "andata e ritorno: lo schema non e' tornato com'era");
        }
        { const int n = scene().count; drag (cell (11.5f, 1), cell (4.5f, 1), left().withFlags (juce::ModifierKeys::ctrlModifier)); settle ("copia con Ctrl"); check (scene().count == n + 1 && one().start == 2, "linea del tempo", "Ctrl+trascina: " + String (n) + " blocchi, poi " + String (scene().count)); }
        { const float m = one().v[G::cMix]; wheel (cell (4.5f, 1), -1.0f); settle ("rotella sul blocco"); check (std::abs (one().v[G::cMix] - (m - 5.0f)) < 0.01f, "linea del tempo", "rotella: mix da " + String (m) + " a " + String (one().v[G::cMix])); }
        { const int n = scene().count; doubleClick (cell (4.5f, 1)); settle ("doppio clic"); check (scene().count == n - 1, "linea del tempo", "doppio clic: blocchi " + String (n) + " -> " + String (scene().count)); }
        { click (cell (11.5f, 1)); const int n = scene().count; tl.grabKeyboardFocus(); key (juce::KeyPress::rightKey); check (one().start == 10, "tastiera", "freccia destra: inizio " + String (one().start)); key (juce::KeyPress::rightKey, juce::ModifierKeys::shiftModifier); check (one().len == 6, "tastiera", "Maiusc+freccia: durata " + String (one().len)); key (juce::KeyPress::deleteKey); settle ("Canc"); check (scene().count == n - 1, "tastiera", "Canc: blocchi " + String (n) + " -> " + String (scene().count)); }
        for (int i = 0; i < 40 && text() != start; ++i) { ctrl ('z'); }
        settle ("annulla fino all'inizio"); check (text() == start, "annulla", "Ctrl+Z non torna allo schema di partenza");
        ctrl ('y'); check (text() != start, "annulla", "Ctrl+Y non rifa'"); ctrl ('z');
        check (changed (p0, values (*s.fx)).empty(), "un solo parametro", "i gesti sulla linea del tempo cambiano " + names (*s.fx, changed (p0, values (*s.fx))));

        // manopole di ogni effetto: scrivono nel suono del tasto e in nessun parametro dell'host
        for (int k = 1; k < G::numKinds; ++k)
        {
            auto& pad = ed.testPad (k);
            clock += 1000; press (centre (pad), left()); frames (2);
            check (a.pad->getIndex() == k, "tasti", "tasto " + String (k) + " premuto: parametro " + String (a.pad->getIndex()));
            release (centre (pad)); frames (3);
            check (a.pad->getIndex() == 0, "tasti", "tasto " + String (k) + " lasciato: parametro " + String (a.pad->getIndex()));
            checkPixels ("tasto " + G::kinds()[(size_t) k].name);
            int seen = 0;
            for (auto* sl : all<juce::Slider> (ed))
            {
                if (! sl->getProperties().contains ("bq.block")) continue;
                ++seen;
                check (dynamic_cast<juce::SettableTooltipClient*> (sl)->getTooltip().isNotEmpty(), "suggerimenti", nameOf (sl) + " senza suggerimento");
                check (tl.getBottom() < sl->getY() && ed.getLocalBounds().contains (sl->getBounds()), "dentro la finestra", nameOf (sl) + " fuori posto");
                if (! sl->isEnabled()) continue;
                const auto b0 = AuditionFx::Glitch::write (scene().brush[k], false); const auto h0 = values (*s.fx);
                const auto c = centre (*sl);
                const double q = sl->valueToProportionOfLength (sl->getValue());
                drag (c, c.translated (0.0f, q > 0.5 ? 60.0f : -60.0f), left()); frames (1);
                check (AuditionFx::Glitch::write (scene().brush[k], false) != b0, "manopole del blocco", G::kinds()[(size_t) k].name + ", " + nameOf (sl) + ": non cambia niente");
                check (changed (h0, values (*s.fx)).empty(), "un solo parametro", nameOf (sl) + " cambia " + names (*s.fx, changed (h0, values (*s.fx))));
            }
            const int want = k == G::chance ? 0 : (int) G::kinds()[(size_t) k].own.size() + 6;
            check (seen == want, "manopole del blocco", G::kinds()[(size_t) k].name + ": " + String (seen) + " manopole visibili su " + String (want));
            settle ("manopole di " + G::kinds()[(size_t) k].name);
        }
        // schemi pronti, scene, menu
        auto& li = ed.testList();
        for (int i = 0; i < (int) G::factories().size(); ++i) { click (at (li, { 60.0f, (float) li.getHeight() * ((float) i + 0.5f) / (float) G::factories().size() })); frames (2); check (scene().origin == i, "schemi pronti", "riga " + String (i) + ": caricato " + String (scene().origin)); }
        settle ("schemi pronti");
        for (auto* b : all<juce::TextButton> (ed))
        {
            if (! b->isEnabled() || b->getTooltip().isEmpty()) { check (! b->getTooltip().isEmpty(), "suggerimenti", nameOf (b) + " senza suggerimento"); continue; }
            click (centre (*b)); frames (2); closeMenus(); frames (2);
            checkPixels ("pulsante " + b->getButtonText());
        }
        for (auto* c : { &ed.testPad (3), &tl }) { click (c == &tl ? cell (0.5f, 0) : centre (*c), right()); frames (3); closeMenus(); frames (2); }
        // A/B e Reset portano con se' anche gli schemi
        a.changeBank ([] (G::Bank& b) { G::loadFactory (b, 0, 3); b.solo = 0; }); *a.scene = 0; frames (4);
        const auto was = text();
        ed.selectCompare (true); a.changeBank ([] (G::Bank& b) { b.s[0].count = 1; }); frames (3); ed.selectCompare (false); frames (3);
        check (text() == was, "A/B", "tornando ad A lo schema non e' quello di prima"); ed.selectCompare (true); frames (3); check (scene().count == 1, "A/B", "B non ha tenuto il suo schema"); ed.selectCompare (false);
        ed.resetParameters(); frames (4); check (scene().origin == 0, "Reset", "gli schemi non tornano quelli di fabbrica"); check (ed.canUndoReset(), "Reset", "non si puo' annullare"); ed.undoReset(); frames (4); check (text() == was, "Reset", "Annulla non rimette lo schema");
        settle ("A/B e Reset");
    }
    template <typename Shot> void glitchPhotos (Stage& s, AuditionFx::GlitchEditor& ed, const String& pc, Shot shot)
    {
        namespace G = GlitchDsp;
        auto& a = dynamic_cast<AuditionFx::Glitch&> (*s.fx);
        auto load = [&] (int f) { a.changeBank ([f] (G::Bank& b) { G::loadFactory (b, 0, f); b.solo = 0; }); frames (4); };
        *a.scene = 0; load (13); ed.testSelect (a.copyBank().s[0].b[6].id); framesMs (500); shot (pc + "_denso");
        load (11); ed.testSelect (a.copyBank().s[0].b[0].id); framesMs (500); shot (pc + "_taglia");
        load (7); a.amount->setValueNotifyingHost (0.5f); framesMs (500); shot (pc + "_quanto");
        a.changeBank ([] (G::Bank& b) { b.s[0].count = 0; }); framesMs (300); shot (pc + "_vuoto");
        a.changeBank ([] (G::Bank& b) { G::Random r (4); b.s[0].beats = 8; b.s[0].divs = 8; b.s[0].count = 0; for (int i = 0; i < 64; ++i) { G::Block n; n.kind = (G::uint8) (1 + i % 15); G::randomSound (n, r); n.start = (G::uint8) i; n.lane = (G::uint8) (i % 4); n.len = 1 + (i % 3); if (n.end() <= 64) b.add (0, n); } }); framesMs (300); shot (pc + "_pieno");
        load (1); { auto& pad = ed.testPad (G::robot); clock += 1000; press (centre (pad), left()); framesMs (400); shot (pc + "_tasto"); release (centre (pad)); frames (3); }
    }

    void retroModule (Stage& s, int i)
    {
        auto& ed = dynamic_cast<AuditionFx::RetroColorEditor&> (*s.ed);
        const auto row = ed.*peek (InteractionPeek::RetroRow());
        const Pt p ((float) row.getX() + (float) row.getWidth() * ((float) i + 0.5f) / 7.0f, (float) row.getY() + 16.0f);
        auto* hit = host->getComponentAt (at (ed, p));
        check (hit == &ed, "coperti", "nome del modulo " + String (i + 1) + " coperto da " + nameOf (hit));
        const auto p0 = values (*s.fx);
        click (at (ed, p)); frames (4);
        check (ed.*peek (InteractionPeek::RetroSel()) == i, "schede", "il clic sul modulo " + String (i + 1) + " sceglie il " + String (ed.*peek (InteractionPeek::RetroSel()) + 1));
        check (changed (p0, values (*s.fx)).empty(), "un solo parametro", "scegliere il modulo cambia " + names (*s.fx, changed (p0, values (*s.fx))));
        checkPixels ("scelta del modulo " + String (i + 1));
    }

    void testApo (Stage& s)
    {
        auto& a = dynamic_cast<AuditionFx::ApoEQ&> (*s.fx);
        auto eds = all<juce::TextEditor> (*s.ed);
        if (! check (eds.size() == 1, "testo", "campo della configurazione non trovato")) return;
        auto& t = *eds[0];
        click (centre (t)); frames (6);
        check (t.hasKeyboardFocus (true), "testo", "il clic non da' la tastiera al campo");
        checkPixels ("clic nel campo di testo");
        t.selectAll();
        for (auto c : String ("Preamp: -3 dB")) key (juce::CharacterFunctions::toUpperCase (c), 0, c);
        key (juce::KeyPress::returnKey, 0, '\n');
        for (auto c : String ("Filter: ON PK Fc 1000 Hz Gain 6 dB Q 1")) key (juce::CharacterFunctions::toUpperCase (c), 0, c);
        frames (4);
        check (t.getText().startsWith ("Preamp: -3 dB") && t.getText().contains ("Fc 1000 Hz"), "testo", "testo scritto: " + t.getText());
        check (! a.getConfig().contains ("Fc 1000 Hz"), "testo", "la configurazione cambia prima di Applica");
        for (auto* b : all<juce::TextButton> (*s.ed))
        {
            check (b->getTooltip().isNotEmpty(), "suggerimenti", nameOf (b) + " senza suggerimento");
            if (b->getButtonText() != "Applica") continue;
            click (centre (*b)); frames (8);
            check (a.getConfig().contains ("Fc 1000 Hz"), "testo", "Applica non applica il testo");
        }
        closeMenus();
        checkPixels ("Applica");
    }

    /** Testata: accensione, A/B, Reset e Annulla. */
    void testHeader (Stage& s)
    {
        auto& ed = dynamic_cast<AuditionFx::EditorBase&> (*s.ed);
        auto& p = *s.fx;
        bool on = true; int toggles = 0;
        ed.setPowerLink ({ [&on] { return on; }, [] { return true; }, [&on, &toggles] { on = ! on; ++toggles; } });
        frames (4);
        for (auto* b : { &ed.powerBtn, &ed.aBtn, &ed.bBtn, &ed.resetBtn })
        {
            check (host->getComponentAt (centre (*b)) == b, "testata", nameOf (b) + " coperto da " + nameOf (host->getComponentAt (centre (*b))));
            check (b->getTooltip().isNotEmpty(), "suggerimenti", nameOf (b) + " senza suggerimento");
        }
        const auto p0 = values (p);
        for (int i = 0; i < 2; ++i)
        {
            click (centre (ed.powerBtn)); framesMs (500);
            check (toggles == i + 1 && ed.powerBtn.getToggleState() == on && changed (p0, values (p)).empty(), "testata", "accensione: clic " + String (i + 1) + ", stato " + String ((int) on));
            checkPixels (on ? "riacceso dalla testata" : "spento dalla testata");
        }
        click (centre (ed.bBtn)); frames (3);
        check (ed.bBtn.getToggleState() && ! ed.aBtn.getToggleState() && changed (p0, values (p)).empty(), "testata", "B la prima volta deve essere uguale ad A");
        auto* q = p.getParameters()[0];
        q->setValueNotifyingHost (q->getValue() > 0.5f ? 0.0f : 1.0f); frames (4);
        const auto pB = values (p);
        click (centre (ed.aBtn)); framesMs (200);
        check (changed (p0, values (p)).empty(), "testata", "tornando ad A cambiano " + names (p, changed (p0, values (p))));
        checkPixels ("passaggio ad A");
        click (centre (ed.bBtn)); framesMs (200);
        check (changed (pB, values (p)).empty(), "testata", "tornando a B cambiano " + names (p, changed (pB, values (p))));
        checkPixels ("passaggio a B");
        juce::Random rnd (3);
        for (auto* x : p.getParameters()) x->setValueNotifyingHost (rnd.nextFloat());
        framesMs (200);
        const auto pr = values (p);
        click (centre (ed.resetBtn)); framesMs (200);
        Params def;
        for (auto* x : p.getParameters()) def.push_back (x->getDefaultValue());
        juce::StringArray off;
        for (size_t i = 0; i < def.size(); ++i) if (std::abs (values (p)[i] - def[i]) > 1.0e-3f) off.add (p.getParameters()[(int) i]->getName (64));
        check (off.isEmpty() && ed.resetBtn.getButtonText() == "Annulla", "testata", "Reset: fuori dal valore di partenza " + off.joinIntoString (", ") + ", pulsante '" + ed.resetBtn.getButtonText() + "'");
        checkPixels ("Reset");
        click (centre (ed.resetBtn)); framesMs (200);
        check (changed (pr, values (p)).empty() && ed.resetBtn.getButtonText() == "Reset", "testata", "Annulla dopo Reset: restano diversi " + names (p, changed (pr, values (p))) + ", pulsante '" + ed.resetBtn.getButtonText() + "'");
        checkPixels ("Annulla dopo Reset");
        ed.setPowerLink ({}); ed.repaint(); frames (3);   // nel programma il collegamento non viene mai tolto
    }
    /** La croce sul grafico segue il puntatore e non lascia righe. */
    void testPointer (Stage& s)
    {
        for (int i = 0; i < 9; ++i)
        {
            const Pt p ((float) s.w * (0.08f + 0.1f * (float) i), (float) s.h * (0.15f + 0.07f * (float) (i % 5)));
            move (at (*s.ed, p)); frames (1);
        }
        frames (3); checkPixels ("puntatore sulla finestra");
        move (at (*s.ed, { 3.0f, (float) s.h - 3.0f })); frames (3);
        checkPixels ("puntatore uscito dal grafico");
    }

    void testMeter (Stage& s)
    {
        for (auto* c : s.ed->getChildren())
            if (auto* m = dynamic_cast<AuditionFx::EditorBase::LevelMeter*> (c))
            {
                auto& fx = dynamic_cast<AuditionFx::EffectBase&> (*s.fx);
                fx.chIn[0] = 1.5f; frames (3);
                check (m->in.over, "misure IN/OUT", "oltre 0 dB non resta segnato");
                click (centre (*m)); frames (3);
                check (! m->in.over, "misure IN/OUT", "il clic non azzera il picco");
                check (m->getTooltip().isNotEmpty(), "suggerimenti", "misure IN/OUT senza suggerimento");
                framesMs (300); checkPixels ("misure IN/OUT");
            }
    }

    /** Giro con Tab: tutti i comandi raggiungibili, senza restare bloccati. */
    void testTabs (Component& root, const std::function<void (int, int)>& sendKey)
    {
        std::vector<Component*> want;
        controls (root, want);
        want.erase (std::remove_if (want.begin(), want.end(), [] (Component* c) { return ! c->isEnabled() || ! c->getWantsKeyboardFocus(); }), want.end());
        if (want.empty()) return;
        want[0]->grabKeyboardFocus();
        std::vector<Component*> seen;
        String path;
        for (size_t i = 0; i < want.size() * 2 + 4; ++i)
        {
            auto* f = Component::getCurrentlyFocusedComponent();
            for (auto* c = f; c != nullptr; c = c->getParentComponent()) if (isControl (c)) f = c;   // il piu' esterno: le caselle dei numeri nascono e muoiono
            path << nameOf (f).upToFirstOccurrenceOf (" (", false, false) << " > ";
            if (f == nullptr || (! seen.empty() && std::find (seen.begin(), seen.end(), f) != seen.end())) break;
            seen.push_back (f);
            sendKey (juce::KeyPress::tabKey, 0);
        }
        juce::StringArray missing;
        for (auto* c : want) if (std::find (seen.begin(), seen.end(), c) == seen.end()) missing.add (nameOf (c));
        check (missing.isEmpty(), "Tab", "con Tab si raggiungono " + String ((int) seen.size()) + " comandi su " + String ((int) want.size()) + "; mancano: " + missing.joinIntoString (", ").substring (0, 700) + "; percorso: " + path.substring (0, 900));
        if (auto* f = Component::getCurrentlyFocusedComponent()) f->giveAwayKeyboardFocus();
    }

    void testControls (Stage& s, bool deep)
    {
        std::set<Component*> done;
        auto pass = [&]
        {
            std::vector<Component*> v;
            controls (*s.ed, v);
            for (auto* c : v)
            {
                if (! c->isVisible() || ! done.insert (c).second) continue;
                if (auto* sl = dynamic_cast<juce::Slider*> (c)) { if (! sl->getProperties().contains ("bq.block")) testSlider (s, *sl, deep); }   // manopole del blocco: vedi testGlitch
                else if (auto* t = dynamic_cast<juce::ToggleButton*> (c)) testToggle (s, *t, deep);
                else if (auto* cb = dynamic_cast<juce::ComboBox*> (c)) testCombo (s, *cb, deep);
            }
        };
        if (dynamic_cast<AuditionFx::RetroColorEditor*> (s.ed) != nullptr)
            for (int i = 0; i < 14; ++i) { retroModule (s, i % 7); pass(); }   // due giri: provare una quantita' cambia modulo
        else pass();
        if (auto* eq = dynamic_cast<AuditionFx::ParametricEQ*> (s.fx.get()))   // seconda faccia della tabella: larghezza al posto di Q
        {
            for (bool q : { false, true }) { *eq->constQ = q; frames (6); pass(); }
        }
        if (auto* tb = dynamic_cast<AuditionFx::TonalBalanceEditor*> (s.ed))   // sezione esperta
        {
            click (centre (tb->expertButton())); frames (6);
            checkCoverage (*s.ed, "con i comandi esperti", false);
            pass();
        }
    }

    void editor (int k)
    {
        area = AuditionFx::infos()[(size_t) k].name;
        line ("\n== " + area);
        owners.clear();
        Stage s;
        createFx (s, k);
        openEditor (s, 1.0f);
        framesMs (2300);   // apertura: giro delle manopole e scintille
        checkPixels ("l'apertura");
        checkCoverage (*s.ed, "al 100%", false);
        testControls (s, true);
        if (k == 1)  testEq (s);
        if (k == 6)  testMultiband (s);
        if (k == 11) testPitch (s);
        if (k == 17) testTonal (s);
        if (k == 4)  testApo (s);
        if (dynamic_cast<AuditionFx::GlitchEditor*> (s.ed) != nullptr) testGlitch (s);
        testMeter (s);
        testPointer (s);
        testHeader (s);
        testTabs (*s.ed, [this] (int c, int m) { key (c, m); });
        frames (4); checkPixels ("giro con Tab");
        juce::StringArray free;
        for (int i = 0; i < s.fx->getParameters().size(); ++i) if (owners.count (i) == 0) free.add (s.fx->getParameters()[i]->getName (64));
        line ("  parametri senza un comando diretto trovato: " + (free.isEmpty() ? String ("nessuno") : free.joinIntoString (", ")));
        closeEditor (s);
        check (dynamic_cast<AuditionFx::EffectBase&> (*s.fx).editorsOpen == 0, "chiusura", "l'effetto crede che la finestra sia ancora aperta");
    }

    /** Stessi comandi con la finestra al 60, 150 e 300%, con audio fermo. */
    void sizes (int k)
    {
        for (float scale : { 0.6f, 1.5f, 3.0f })
        {
            area = String (AuditionFx::infos()[(size_t) k].name) + " al " + String (juce::roundToInt (scale * 100.0f)) + "%";
            line (area);
            Stage s;
            createFx (s, k);
            openEditor (s, 1.0f);
            framesMs (200);
            setScale (s, scale);
            framesMs (2000);
            checkPixels ("la ridimensione");
            checkCoverage (*s.ed, "", false);
            testControls (s, false);
            closeMenus();
            juce::Random rnd (k + 1);
            for (int i = 0; i < 2; ++i)
            {
                for (auto* p : s.fx->getParameters()) p->setValueNotifyingHost (rnd.nextFloat());
                framesMs (500);
                checkPixels ("tutti i parametri cambiati da fuori");
            }
            closeEditor (s);
        }
        line ("fatto " + area);
    }

    /** Foto fuori schermo (parti "foto" o "foto5"): ferma e con una voce sintetica, al 100, 60 e 150%, con il tempo di un ridisegno intero. */
    void photos (int k)
    {
        const auto dir = out.getSiblingFile (out.getFileNameWithoutExtension() + "_foto");
        dir.createDirectory();
        auto shot = [&] (const String& name)
        {
            const auto f = dir.getChildFile ("fx" + String (k) + "_" + name + ".png");
            f.deleteFile();
            juce::FileOutputStream os (f);
            juce::PNGImageFormat().writeImageToStream (host->render ({}, nullptr), os);
        };
        for (float scale : { 1.0f, 0.6f, 1.5f })
        {
            const String pc (juce::roundToInt (scale * 100.0f));
            Stage s;
            createFx (s, k);
            openEditor (s, scale);
            framesMs (scale == 1.0f ? 2300 : 1900);
            shot (pc + "_fermo");
            juce::AudioBuffer<float> b (2, 480);
            juce::MidiBuffer midi;
            juce::Random rnd (5);
            double t = 0.0;
            for (int n = 0; n < 130; ++n)
            {
                for (int i = 0; i < 480; ++i, t += 1.0 / 48000.0)
                {
                    double v = 0.0;
                    for (int h = 1; h <= 24; ++h) v += std::sin (juce::MathConstants<double>::twoPi * 180.0 * h * t) / h;
                    const float e = (float) (0.3 * std::pow (0.5 + 0.5 * std::sin (juce::MathConstants<double>::twoPi * 0.45 * t), 2.0) * v), z = (rnd.nextFloat() - 0.5f) * 0.05f;
                    b.setSample (0, i, e + z); b.setSample (1, i, e * 0.8f - z);
                }
                s.fx->processBlock (b, midi);
                frames (1);
            }
            shot (pc + "_vivo");
            double best = 1.0e9;
            juce::Image img;
            for (int series = 0; series < 40; ++series)
            {
                const auto t0 = juce::Time::getHighResolutionTicks();
                for (int n = 0; n < 12; ++n) img = host->render (img, nullptr);
                best = juce::jmin (best, juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - t0) / 12.0);
            }
            line ("tempo\t" + String (k) + "\t" + pc + "\t" + String (best * 1000.0, 3));
            if (scale == 1.0f && dynamic_cast<AuditionFx::EditorBase&> (*s.ed).testPointer (0.62f, 0.45f)) shot (pc + "_mirino");
            if (auto* gl = dynamic_cast<AuditionFx::GlitchEditor*> (s.ed)) glitchPhotos (s, *gl, pc, shot);
            closeEditor (s);
        }
        if (k != 17) return;
        // equilibrio tonale: stati della finestra
        for (const String name : { "esperti", "esperti_50", "esperti_300", "normale_50", "normale_300", "separati", "zonespente", "ritocco", "invertita" })
        {
            Stage s;
            createFx (s, k);
            auto& t = dynamic_cast<AuditionFx::TonalBalance&> (*s.fx);
            t.expertOpen = ! name.startsWith ("normale") && name != "ritocco";
            if (name == "separati") *t.stereo = 1;
            if (name == "zonespente") for (auto* b : t.bandOn) *b = false;
            if (name == "ritocco" || name == "invertita")
            {
                const float lv[4] = { 6.0f, -5.0f, 7.0f, -8.0f };
                for (int b = 0; b < 4; ++b) setReal (*t.level[b], lv[b]);
                setReal (*t.limLo, 60.0f); setReal (*t.limHi, 14000.0f); setReal (*t.maxDb, 5.0f); setReal (*t.cutLo, 45.0f);
                if (name == "invertita") *t.limFlip = true; else *t.delta = true;
            }
            openEditor (s, name.endsWith ("_50") ? 0.5f : name.endsWith ("_300") ? 3.0f : 1.0f);
            framesMs (1900);
            juce::AudioBuffer<float> b (2, 480);
            juce::MidiBuffer midi;
            juce::Random rnd (5);
            double t0 = 0.0;
            for (int n = 0; n < 130; ++n)
            {
                for (int i = 0; i < 480; ++i, t0 += 1.0 / 48000.0)
                {
                    double v = 0.0;
                    for (int h = 1; h <= 24; ++h) v += std::sin (juce::MathConstants<double>::twoPi * 180.0 * h * t0) / h;
                    const float e = (float) (0.3 * std::pow (0.5 + 0.5 * std::sin (juce::MathConstants<double>::twoPi * 0.45 * t0), 2.0) * v), z = (rnd.nextFloat() - 0.5f) * 0.05f;
                    b.setSample (0, i, e + z); b.setSample (1, i, e * 0.5f - z);
                }
                s.fx->processBlock (b, midi);
                frames (1);
            }
            if (name == "ritocco")
            {
                auto& ed = dynamic_cast<AuditionFx::TonalBalanceEditor&> (*s.ed);
                for (auto* c : s.ed->getChildren())
                    if (c->isVisible() && String (typeid (*c).name()).contains ("Display"))
                        { const auto r = AuditionFx::GraphFace::plotOf (c->getLocalBounds()).toFloat(); move (at (*c, ed.handleAt (2, r))); frames (2); }
            }
            shot (name);
            closeEditor (s);
        }
    }

    /** Parte "silenzio": con l'effetto che gira su silenzio vero, dopo la discesa dei picchi la finestra non deve piu' ridisegnarsi. */
    void silence (int k)
    {
        area = String (AuditionFx::infos()[(size_t) k].name) + " in silenzio";
        Stage s;
        createFx (s, k);
        openEditor (s, 1.0f);
        framesMs (2300);
        juce::AudioBuffer<float> b (2, 480);
        juce::MidiBuffer midi;
        int drawn = 0, n = 0;
        auto step = [&] (bool sound)
        {
            for (int i = 0; i < 480; ++i) for (int c = 0; c < 2; ++c) b.setSample (c, i, sound ? 0.3f * std::sin (0.03f * (float) i) : 0.0f);
            s.fx->processBlock (b, midi);
            pump (13); host->peer->vblank();
            drawn += host->peer->dirty.isEmpty() ? 0 : 1; ++n;
            host->flush();
        };
        for (int i = 0; i < 40; ++i) step (true);
        const auto end = juce::Time::getMillisecondCounter() + 18000u;
        while (juce::Time::getMillisecondCounter() < end) step (false);
        drawn = n = 0;
        const auto end2 = juce::Time::getMillisecondCounter() + 3000u;
        while (juce::Time::getMillisecondCounter() < end2) step (false);
        const float hiss = b.getMagnitude (0, 480);   // il rumore di nastro di Colore retro suona anche senza ingresso: li' il movimento e' giusto
        if (hiss > 1.0e-5f) line (area + ": l'effetto suona da solo, picco " + String (juce::Decibels::gainToDecibels (hiss), 1) + " dB");
        else check (drawn <= 2, "silenzio", String (drawn) + " fotogrammi ridisegnati su " + String (n));
        // un comando mosso in silenzio deve arrivare lo stesso fino al grafico
        juce::Random rnd (k + 3);
        for (auto* q : s.fx->getParameters()) q->setValueNotifyingHost (rnd.nextFloat());
        for (int i = 0; i < 160; ++i) step (false);
        checkPixels ("parametri cambiati in silenzio");
        line (area + ": " + String (drawn) + " fotogrammi ridisegnati su " + String (n));
        closeEditor (s);
    }

    //============================================================================== apri e chiudi, con audio
    struct Audio : juce::Thread
    {
        explicit Audio (juce::AudioProcessor& p) : Thread ("audio di prova"), fx (p) { startThread(); }
        ~Audio() override { stopThread (5000); }
        void run() override
        {
            juce::AudioBuffer<float> b (2, 480);
            juce::MidiBuffer midi;
            juce::Random r (5);
            while (! threadShouldExit())
            {
                for (int c = 0; c < 2; ++c) for (int i = 0; i < 480; ++i) b.setSample (c, i, 0.3f * std::sin (0.03f * (float) i) + 0.2f * (r.nextFloat() - 0.5f));
                fx.processBlock (b, midi);
                for (int i = 0; i < 480; ++i) if (! std::isfinite (b.getSample (0, i))) { bad = true; break; }
                ++blocks;
                wait (2);
            }
        }
        juce::AudioProcessor& fx;
        std::atomic<int> blocks { 0 };
        std::atomic<bool> bad { false };
    };
    void openClose (int k, bool audio)
    {
        area = AuditionFx::infos()[(size_t) k].name;
        Stage s;
        createFx (s, k);
        std::unique_ptr<Audio> au;
        if (audio) au = std::make_unique<Audio> (*s.fx);
        juce::Random rnd (k + 7);
        juce::int64 m0 = 0, m1 = 0, mid = 0; int g0 = 0, g1 = 0, u0 = 0, u1 = 0, h0 = 0, h1 = 0;
        const int peers = juce::ComponentPeer::getNumPeers();
        for (int i = 0; i < 60; ++i)   // 10 di riscaldamento (cache e font) + 50
        {
            if (i == 10) processUsage (m0, g0, u0, h0);
            if (i == 35) { int a, b, c; processUsage (mid, a, b, c); }
            openEditor (s, i % 3 == 0 ? 1.0f : i % 3 == 1 ? 0.6f : 1.5f);
            frames (3);
            auto v = all<juce::Slider> (*s.ed);
            if (! v.empty()) wheel (centre (*v[(size_t) rnd.nextInt ((int) v.size())]), 0.4f);
            if (i % 4 == 0) { const auto g = centre (*s.ed); press (g, left()); }   // chiusa con il tasto ancora premuto
            closeEditor (s);
            release ({ 1.0f, 1.0f });
            pump (4);
            check (dynamic_cast<AuditionFx::EffectBase&> (*s.fx).editorsOpen == 0 && s.fx->getActiveEditor() == nullptr, "chiusura", "finestra non chiusa del tutto al giro " + String (i));
        }
        pump (50);
        processUsage (m1, g1, u1, h1);
        check (juce::ComponentPeer::getNumPeers() == peers, "perdite", "restano finestre aperte");
        check (g1 - g0 <= 3 && u1 - u0 <= 3 && h1 - h0 <= 12, "perdite", "dopo 50 aperture: GDI " + String (g1 - g0) + ", USER " + String (u1 - u0) + ", handle " + String (h1 - h0) + " in piu'");
        const double a = (double) (mid - m0) / 1048576.0, b = (double) (m1 - mid) / 1048576.0;
        check (! (a > 3.0 && b > 3.0), "perdite", "memoria che cresce: +" + String (a, 1) + " MB nelle prime 25 aperture, +" + String (b, 1) + " MB nelle altre 25");
        if (au != nullptr) check (! au->bad && au->blocks > 20, "audio", "blocchi " + String (au->blocks.load()) + (au->bad ? ", uscita non valida" : ""));
        line (area + (audio ? " (con audio)" : " (senza audio)") + ": memoria +" + String (a, 1) + " / +" + String (b, 1) + " MB, GDI " + String (g1 - g0) + ", USER " + String (u1 - u0) + ", handle " + String (h1 - h0));
        au = nullptr;
    }

    /** La stessa finestra aperta 400 volte: la memoria deve fermarsi. */
    void longRun (int k)
    {
        area = AuditionFx::infos()[(size_t) k].name;
        Stage s;
        createFx (s, k);
        juce::StringArray mb;
        std::vector<double> at100;
        for (int i = 0; i <= 400; ++i)
        {
            if (i % 100 == 0) { juce::int64 m = 0; int g, u, h; pump (100); processUsage (m, g, u, h); at100.push_back ((double) m / 1048576.0); mb.add (String (at100.back(), 1) + " MB, GDI " + String (g) + ", USER " + String (u) + ", handle " + String (h)); }
            openEditor (s, 1.0f); frames (2); closeEditor (s); pump (2);
        }
        line (area + ", ogni 100 aperture: " + mb.joinIntoString (" | "));
        check (! (at100[4] - at100[2] > 6.0 && at100[3] - at100[2] > 2.0 && at100[4] - at100[3] > 2.0), "perdite", "la memoria continua a salire: " + mb.joinIntoString (" | "));
    }

    //============================================================================== finestra principale
    static String chain (Track& t) { juce::StringArray s; for (auto& p : t.plugins) s.add (p->description.name + (p->bypassed.load() ? "(spento)" : "")); return s.joinIntoString (", "); }
    static String state (MainComponent& mc)
    {
        String s;
        auto one = [&s] (Track& t) { s << t.name << "|" << String (t.gainDb.load(), 3) << "|" << String (t.pan.load(), 3) << "|" << (int) t.mute.load() << (int) t.solo.load() << (int) t.monoToStereo.load() << "|" << chain (t) << "\n"; };
        for (auto& t : mc.getEngine().getTracks()) one (*t);
        one (mc.getEngine().getMaster());
        return s;
    }
    static int linesChanged (const String& a, const String& b)
    {
        const auto x = juce::StringArray::fromLines (a), y = juce::StringArray::fromLines (b);
        int n = std::abs (x.size() - y.size());
        for (int i = 0; i < juce::jmin (x.size(), y.size()); ++i) n += x[i] != y[i] ? 1 : 0;
        return n;
    }
    template <typename T> static T* byTip (Component& root, const String& tip)
    {
        for (auto* c : all<T> (root)) if (auto* t = dynamic_cast<juce::SettableTooltipClient*> (c)) if (t->getTooltip().startsWith (tip)) return c;
        return nullptr;
    }
    static juce::TextButton* byText (Component& root, const String& text)
    {
        for (auto* c : all<juce::TextButton> (root)) if (c->getButtonText() == text) return c;
        return nullptr;
    }
    /** Clic che deve aprire un menu dentro la finestra; Esc lo chiude senza cambiare niente. */
    void menuAt (MainComponent& mc, Pt p, juce::ModifierKeys m, const String& who)
    {
        const auto before = state (mc);
        menuPlace (true);
        click (p, m);
        for (int i = 0; i < 400 && modal() == nullptr; ++i) if (! juce::detail::dispatchNextMessageOnSystemQueue (true)) juce::Thread::sleep (1);
        if (auto* first = modal(); first != nullptr && ! juce::Process::isForegroundProcess())
        {
            // programma in secondo piano: JUCE chiude dopo pochi ms i menu senza un componente di riferimento. Si guarda subito.
            const juce::Component::SafePointer<Component> keep (first);
            const auto b = host->getLocalArea (first, first->getLocalBounds());
            const bool fits = menuFits (*first);
            frames (5);
            if (keep == nullptr || modal() == nullptr)
            {
                check (fits && b.getHeight() > 20, "menu", who + ": menu fuori dalla finestra: " + b.toString());
                closeMenus(); frames (3);
                check (state (mc) == before, "menu", who + ": aprire e chiudere il menu cambia il progetto");
                return;
            }
        }
        else frames (5);
        auto* w = modal();
        if (! check (w != nullptr, "menu", who + ": il menu non si apre")) { menuPlace (false); return; }
        const auto b = host->getLocalArea (w, w->getLocalBounds());
        check (menuFits (*w) && b.getHeight() > 20, "menu", who + ": menu fuori dalla finestra: " + b.toString());
        w->keyPressed (juce::KeyPress (juce::KeyPress::escapeKey)); frames (6);
        check (modal() == nullptr, "menu", who + ": Esc non chiude il menu");
        closeMenus(); frames (3);
        check (state (mc) == before, "menu", who + ": aprire e chiudere il menu cambia il progetto");
    }
    void undoCheck (MainComponent& mc, const String& before, const String& who)
    {
        const auto after = state (mc);
        if (! check (after != before, "annulla", who + ": niente e' cambiato")) return;
        ctrl ('z'); frames (4);
        check (state (mc) == before, "annulla", who + ": Ctrl+Z non riporta allo stato di prima");
        ctrl ('y'); frames (4);
        check (state (mc) == after, "annulla", who + ": Ctrl+Y non ripete");
        ctrl ('z'); frames (4);
    }

    void strip (MainComponent& mc, TrackRow& row, const String& name)
    {
        for (auto* b : all<juce::TextButton> (row))
        {
            const String t = b->getButtonText();
            if (t != "M" && t != "S" && t != "Mono" && t != "Mute") continue;
            const auto before = state (mc);
            const bool st = b->getToggleState();
            click (centre (*b)); frames (3);
            check (b->getToggleState() != st && linesChanged (before, state (mc)) == 1, "traccia", name + ", " + t + ": il clic cambia " + String (linesChanged (before, state (mc))) + " tracce");
            checkPixels (name + ", clic su " + t);
            undoCheck (mc, before, name + ", " + t);
            clock += 2000; pump (20);
        }
        for (auto* s : all<juce::Slider> (row))
        {
            const bool pan = s->isRotary();
            const String who = name + (pan ? ", pan" : ", fader");
            auto value = [&] { return pan ? row.track.pan.load() : row.track.gainDb.load(); };
            check (s->getTooltip().isNotEmpty(), "suggerimenti", who + " senza suggerimento");
            const auto before = state (mc);
            const float v0 = value();
            Pt g = pan ? at (*s, { 20.0f, (float) s->getHeight() * 0.5f }) : at (*s, { (float) s->getWidth() * 0.5f, (float) s->getPositionOfValue (s->getValue()) });
            auto* hit = host->getComponentAt (g);
            if (! check (hit == s || s->isParentOf (hit), "coperti", who + ": risponde " + nameOf (hit))) continue;
            if (! pan)   // prendere il cursore senza muoverlo non cambia il volume
            {
                click (g); frames (2);
                check (std::abs (value() - v0) < 0.35f, "traccia", who + ": un clic sul cursore lo sposta da " + String (v0, 2) + " a " + String (value(), 2) + " dB");
                row.track.gainDb = v0; s->setValue (v0, juce::dontSendNotification); clock += 2000;
                juce::Thread::sleep (0);
            }
            pump (1600);   // passo di annulla nuovo
            const auto base = state (mc);
            drag (g, g + Pt (0.0f, -30.0f), left(), [&] { frames (2); checkPixels ("trascinamento, " + who); });
            check (value() > v0, "traccia", who + ": trascinato in su, da " + String (v0, 2) + " a " + String (value(), 2));
            check (std::abs (value() - (float) s->getValue()) < 1.0e-3f && linesChanged (base, state (mc)) == 1, "traccia", who + ": cambia anche altro");
            frames (3);
            undoCheck (mc, base, who + " trascinato");
            const float w0 = value();
            g = pan ? g : at (*s, { (float) s->getWidth() * 0.5f, (float) s->getPositionOfValue (s->getValue()) });
            wheel (g, 0.3f); check (value() > w0, "rotella", who + ": rotella in su non alza");
            wheel (g, -0.6f); check (value() < w0 + 1.0f, "rotella", who + ": rotella in giu' non abbassa");
            doubleClick (g); frames (3);
            check (std::abs (value()) < 1.0e-4f, "doppio clic", who + ": vale " + String (value(), 2) + " invece di 0");
            // casella di testo
            if (auto ls = all<juce::Label> (*s); check (! ls.empty(), "testo", who + ": manca la casella"))
            {
                doubleClick (centre (*ls[0])); frames (3);
                if (auto te = all<juce::TextEditor> (*s); check (! te.empty(), "testo", who + ": il doppio clic non apre la casella"))
                {
                    te[0]->setText (pan ? "L50" : "-7,5", false);
                    key (juce::KeyPress::returnKey); frames (3);
                    check (std::abs (value() - (pan ? -0.5f : -7.5f)) < 0.011f, "testo", who + ": scritto " + (pan ? "L50" : "-7,5") + ", vale " + String (value(), 2));
                }
            }
            struct Typed { const char* text; float want; };
            for (auto& t : pan ? std::vector<Typed> { { "C", 0.0f }, { "R30", 0.3f }, { "-20", -0.2f }, { "500", 1.0f }, { "testo", 1.0f }, { "", 1.0f }, { "0", 0.0f } }
                               : std::vector<Typed> { { "-12.5 dB", -12.5f }, { "+3", 3.0f }, { "99", 12.0f }, { "ciao", 12.0f }, { "", 12.0f }, { "0", 0.0f } })
            {
                auto ls = all<juce::Label> (*s);
                if (ls.empty()) break;
                doubleClick (centre (*ls[0])); frames (2);
                auto te = all<juce::TextEditor> (*s);
                if (te.empty()) { check (false, "testo", who + ": la casella non si riapre"); break; }
                te[0]->setText (t.text, false);
                key (juce::KeyPress::returnKey); frames (2);
                check (std::abs (value() - t.want) < 0.011f, "testo", who + ": scritto '" + t.text + "', vale " + String (value(), 2) + " invece di " + String (t.want, 2));
            }
            row.track.pan = pan ? v0 : row.track.pan.load();
            if (! pan) row.track.gainDb = v0;
            row.refreshControls(); frames (3); checkPixels (who);
            juce::ignoreUnused (before);
        }
        for (auto* c : all<juce::ComboBox> (row))
        {
            check (c->getTooltip().isNotEmpty(), "suggerimenti", nameOf (c) + " senza suggerimento");
            menuAt (mc, centre (*c), left(), name + ", " + nameOf (c));
        }
        for (auto* m : all<DbMeter> (row)) { click (centre (*m)); check (m->getTooltip().isNotEmpty(), "suggerimenti", "meter senza suggerimento"); }
        checkPixels (name + ", menu");
    }

    void mainWindow()
    {
        area = "Finestra principale";
        line ("\n== " + area);
        MainComponent::previewMode = true;
        auto* mc = new MainComponent();
        MainLook look (*host);
        mc->setLookAndFeel (&look);
        juce::LookAndFeel::setDefaultLookAndFeel (&look);
        auto sc = std::make_unique<ScaledContent> (mc, 760, 520, ScaledContent::Mode::fill);
        sc->onZoomChanged = [mc] (float z) { mc->saveZoom (z); };
        sc->onKey = [mc] (const juce::KeyPress& k) { return mc->handleShortcut (k); };
        host->onKey = [s = sc.get()] (const juce::KeyPress& k) { return s->keyPressed (k); };
        auto size = [&] (int w, int h) { host->setSize (w, h); sc->setBounds (0, 0, w, h); frames (8); };
        host->addAndMakeVisible (*sc);
        size (1500, 860);
        framesMs (600);
        auto& tracks = mc->getEngine().getTracks();
        auto row = [&] (int i) -> TrackRow& { return *dynamic_cast<TrackRow*> (mc->rowForIndex (i)); };
        auto master = [&]() -> TrackRow& { for (auto* r : all<TrackRow> (*mc)) if (r->track.isMaster) return *r; std::abort(); };
        checkPixels ("apertura");
        checkCoverage (*mc, "a 1500x860", true);

        // suggerimenti di tutti i comandi
        { std::vector<Component*> v; controls (*mc, v); for (auto* c : v) if (auto* t = dynamic_cast<juce::TooltipClient*> (c)) check (t->getTooltip().isNotEmpty(), "suggerimenti", nameOf (c) + " senza suggerimento"); }

        for (int i = 0; i < 3; ++i) strip (*mc, row (i), tracks[(size_t) i]->name);
        strip (*mc, master(), "Master");

        // barra in alto
        for (auto* t : { "Preset", "100%" }) if (auto* b = byText (*mc, t); check (b != nullptr, "barra in alto", String (t) + " non trovato")) menuAt (*mc, centre (*b), left(), t);
        if (auto* b = byTip<juce::TextButton> (*mc, "Progetto:"); check (b != nullptr, "barra in alto", "menu del progetto non trovato")) menuAt (*mc, centre (*b), left(), "Progetto");
        if (auto* b = byText (*mc, "Test L/R"); check (b != nullptr, "barra in alto", "Test L/R non trovato"))
        {
            mc->getEngine().testSamplesRemaining = -1; click (centre (*b)); frames (4);
            check (mc->getEngine().testSamplesRemaining != -1, "barra in alto", "Test L/R non parte");
            mc->getEngine().testSamplesRemaining = 0;
        }
        for (int how = 0; how < 3; ++how)
        {
            const auto before = state (*mc); const size_t n = tracks.size();
            const String who = how == 0 ? "pulsante Traccia" : how == 1 ? "colonna +" : "Ctrl+T";
            if (how == 2) ctrl ('t');
            else if (auto* b = how == 0 ? byTip<juce::TextButton> (*mc, "Aggiungi una traccia: ingresso") : byTip<juce::TextButton> (*mc, "Aggiungi una traccia (Ctrl+T)")) click (centre (*b));
            frames (8);
            check (tracks.size() == n + 1, "tracce", who + ": le tracce sono " + String ((int) tracks.size()));
            checkPixels (who);
            ctrl ('z'); frames (6);
            check (state (*mc) == before, "annulla", who + ": Ctrl+Z non toglie la traccia");
            checkPixels (who + " annullata");
        }

        // menu della traccia, selezione, rinomina, tasti
        menuAt (*mc, centre (*byTip<juce::TextButton> (row (0), "Opzioni traccia")), left(), "opzioni della traccia");
        menuAt (*mc, at (row (1), { 5.0f, 5.0f }), right(), "clic destro sulla traccia");
        click (at (row (1), { 5.0f, 5.0f })); frames (3);
        check (mc->isSelected (&row (1).track), "selezione", "il clic non sceglie la traccia");
        { const auto b = state (*mc); key ('m', 0, 'm'); frames (12); check (linesChanged (b, state (*mc)) == 1, "tasti", "M non mette in muto la traccia scelta"); key ('m', 0, 'm'); frames (12); check (state (*mc) == b, "tasti", "M non toglie il muto"); }
        key (juce::KeyPress::downKey); frames (3); check (mc->isSelected (&row (2).track), "tasti", "freccia in giu' non passa alla traccia dopo");
        key (juce::KeyPress::escapeKey); frames (3); check (! mc->isSelected (&row (2).track), "tasti", "Esc non toglie la selezione");
        checkPixels ("selezione con i tasti");
        for (auto* l : all<juce::Label> (row (2)))
            if (l->getTooltip().startsWith ("Doppio clic"))
            {
                const auto before = state (*mc);
                doubleClick (centre (*l)); frames (3);
                auto te = all<juce::TextEditor> (*l);
                if (! check (! te.empty(), "testo", "il doppio clic sul nome non apre la casella")) break;
                te[0]->setText ("Prova", false); key (juce::KeyPress::returnKey); frames (4);
                check (row (2).track.name == "Prova", "testo", "rinomina: " + row (2).track.name);
                undoCheck (*mc, before, "rinomina");
                break;
            }

        // effetti: chip aperti (traccia 1) e chiusi (traccia 2)
        for (int i = 0; i < 2; ++i)
        {
            auto chips = [&] { return all<FxSlotButton> (row (i)); };
            const String who = i == 0 ? "effetto nell'elenco aperto" : "effetto nell'elenco chiuso";
            if (! check (! chips().empty(), "effetti", who + ": nessun effetto visibile")) continue;
            const auto before = state (*mc);
            click (at (*chips()[0], { 10.0f, (float) chips()[0]->getHeight() * 0.5f })); frames (8);
            check (linesChanged (before, state (*mc)) == 1 && row (i).track.plugins[0]->bypassed.load(), "effetti", who + ": il pallino non spegne l'effetto");
            checkPixels (who + " spento");
            undoCheck (*mc, before, who + " spento");
            menuAt (*mc, centre (*chips()[0]), right(), who + ", clic destro");
            const int tops = juce::TopLevelWindow::getNumTopLevelWindows();
            click (centre (*chips()[0])); frames (6);
            check (juce::TopLevelWindow::getNumTopLevelWindows() == tops + 1, "effetti", who + ": il clic non apre la finestra");
            for (int w = juce::TopLevelWindow::getNumTopLevelWindows(); --w >= 0;)
                if (auto* pw = dynamic_cast<PluginWindow*> (juce::TopLevelWindow::getTopLevelWindow (w))) { pw->closeButtonPressed(); break; }
            frames (4);
            check (juce::TopLevelWindow::getNumTopLevelWindows() == tops, "effetti", who + ": la finestra non si chiude");
            check (state (*mc) == before, "effetti", who + ": aprire la finestra cambia il progetto");
        }
        // una finestra alla volta: aprire un altro effetto chiude quella di prima
        {
            const auto before = state (*mc);
            const int tops = juce::TopLevelWindow::getNumTopLevelWindows();
            auto shown = []
            {
                std::vector<PluginWindow*> v;
                for (int w = juce::TopLevelWindow::getNumTopLevelWindows(); --w >= 0;)
                    if (auto* pw = dynamic_cast<PluginWindow*> (juce::TopLevelWindow::getTopLevelWindow (w))) v.push_back (pw);
                return v;
            };
            for (auto [r, k] : { std::pair (0, 0), std::pair (0, 1), std::pair (1, 0), std::pair (0, 0) })   // stessa traccia, altra traccia, ritorno
            {
                click (centre (*all<FxSlotButton> (row (r))[(size_t) k])); frames (6);
                const auto v = shown();
                check (v.size() == 1 && &v[0]->slot == row (r).track.plugins[(size_t) k].get(), "effetti", "aprendo un altro effetto restano " + String ((int) v.size()) + " finestre, o quella sbagliata");
            }
            for (auto* pw : shown()) pw->closeButtonPressed();
            frames (4);
            check (juce::TopLevelWindow::getNumTopLevelWindows() == tops && state (*mc) == before, "effetti", "cambiare finestra lascia qualcosa aperto o cambia il progetto");
        }
        // togliere con la x
        {
            const auto before = state (*mc);
            auto* chip = all<FxSlotButton> (row (0))[1];
            move (centre (*chip)); 
            if (auto* x = byTip<juce::TextButton> (row (0), "Rimuovi l'effetto"); check (x != nullptr, "effetti", "la x non compare passando sull'effetto"))
            {
                click (centre (*x)); frames (8);
                check (row (0).track.plugins.size() == 2, "effetti", "la x non toglie l'effetto");
                checkPixels ("effetto tolto");
                undoCheck (*mc, before, "effetto tolto");
            }
            frames (4);
        }
        // trascinamento
        {
            auto btn = [&] (int r, const String& n) -> FxSlotButton* { for (auto* b : all<FxSlotButton> (row (r))) if (b->getButtonText().startsWith (n)) return b; return nullptr; };
            auto before = state (*mc);
            auto* lim = btn (0, "Limitatore"); auto* first = all<FxSlotButton> (row (0))[0];
            drag (centre (*lim), at (*first, { 60.0f, 3.0f }), left(), [&] { frames (4); checkPixels ("effetto in trascinamento"); }); frames (8);
            check (row (0).track.plugins.front()->description.name.startsWith ("Limitatore"), "trascinamento", "riordino: " + chain (row (0).track));
            checkPixels ("riordino"); undoCheck (*mc, before, "riordino");
            before = state (*mc);
            drag (centre (*btn (0, "Compressore")), at (row (2), { 60.0f, (float) row (2).getHeight() * 0.3f }), left()); frames (8);
            check (row (2).track.plugins.size() == 1 && row (0).track.plugins.size() == 2, "trascinamento", "su un'altra traccia: " + chain (row (2).track));
            checkPixels ("effetto spostato"); undoCheck (*mc, before, "effetto spostato");
            before = state (*mc);
            drag (centre (*btn (0, "Compressore")), centre (master()), left()); frames (8);
            check (master().track.plugins.size() == 2, "trascinamento", "sul master: " + chain (master().track));
            undoCheck (*mc, before, "effetto sul master");
            before = state (*mc);
            drag (centre (*btn (0, "Compressore")), { 5.0f, 5.0f }, left()); frames (8);
            check (state (*mc) == before, "trascinamento", "rilasciato fuori: cambia il progetto");
            drag (centre (*btn (0, "Compressore")), at (row (2), { 60.0f, 200.0f }), left(), [&] { key (juce::KeyPress::escapeKey); }); frames (8);
            check (state (*mc) == before, "trascinamento", "Esc non annulla il trascinamento");
            checkPixels ("trascinamento annullato");
        }
        // elenco aperto e chiuso, "+"
        for (int i = 0; i < 2; ++i)
            if (auto* b = byTip<juce::TextButton> (row (0), "Apri/chiudi")) { const bool o = row (0).track.fxExpanded; click (centre (*b)); frames (6); check (row (0).track.fxExpanded != o, "effetti", "elenco: il clic non apre/chiude"); checkPixels ("elenco effetti aperto/chiuso"); }
        for (int i = 0; i < 3; ++i) if (auto* b = byTip<juce::TextButton> (row (i), "Aggiungi un effetto")) menuAt (*mc, centre (*b), left(), "+ effetto, traccia " + String (i + 1));

        for (int i = 0; i < 3; ++i)
            for (auto* b : all<juce::TextButton> (row (i)))
                if (b->getButtonText().startsWith ("Aggiungi") && host->getComponentAt (centre (*b)) == b) { menuAt (*mc, centre (*b), left(), "posto libero, traccia " + String (i + 1)); break; }
        // puntatore sull'analizzatore
        for (int k = 0; k < 12; ++k) { move (at (mc->spectrum, { 30.0f + 40.0f * (float) k, 60.0f + 6.0f * (float) (k % 5) })); frames (1); }
        frames (3); checkPixels ("puntatore sull'analizzatore"); move ({ 3.0f, 3.0f }); framesMs (300); checkPixels ("puntatore uscito dall'analizzatore");

        // catena in basso
        click (at (row (0), { 5.0f, 5.0f })); frames (6);
        {
            auto cards = all<FxCard> (*mc);
            check (cards.size() == 3, "catena in basso", "riquadri: " + String ((int) cards.size()));
            const auto before = state (*mc);
            click (at (*cards[1], cards[1]->powerRect().getCentre())); frames (6);
            check (row (0).track.plugins[1]->bypassed.load() && linesChanged (before, state (*mc)) == 1, "catena in basso", "il pulsante non spegne l'effetto");
            checkPixels ("effetto spento dalla catena"); undoCheck (*mc, before, "effetto spento dalla catena");
            cards = all<FxCard> (*mc);
            menuAt (*mc, at (*cards[0], { 60.0f, 50.0f }), right(), "riquadro della catena, clic destro");
            for (auto* t : { "Preset della catena", "Aggiungi un effetto a questa" }) if (auto* b = byTip<juce::TextButton> (*mc->chainStrip, t); check (b != nullptr, "catena in basso", String (t) + " non trovato")) menuAt (*mc, centre (*b), left(), t);
        }
        // analizzatore e stato
        {
            auto& sp = mc->spectrum;
            for (int k = 0; k < 3; ++k) { click (at (sp, { (float) sp.getWidth() - 12.0f - (float) (3 - k) * 40.0f + 20.0f, 26.0f })); frames (3); check (sp.mode == k, "analizzatore", "modo " + String (k) + ": resta " + String (sp.mode)); checkPixels ("modo dell'analizzatore"); }
            click (at (sp, { (float) sp.getWidth() - 12.0f - 60.0f, 26.0f }));
            menuAt (*mc, at (sp, { 40.0f, 26.0f }), left(), "sorgente dell'analizzatore");
            for (auto* p : all<StatusPills> (*mc)) menuAt (*mc, centre (*p), left(), "CPU e latenza");
        }
        // blocco
        {
            ctrl ('l'); frames (6); checkPixels ("blocco");
            const auto before = state (*mc);
            for (auto* s : all<juce::Slider> (row (0))) if (s->isRotary()) { drag (centre (*s), centre (*s) + Pt (0, -30), left()); check (state (*mc) == before, "blocco", "il pan si muove"); }
            click (at (*all<FxSlotButton> (row (0))[0], { 10.0f, 10.0f })); ctrl ('t'); key (juce::KeyPress::deleteKey); ctrl ('z'); frames (6);
            check (state (*mc) == before, "blocco", "bloccato, ma il progetto cambia");
            if (auto* b = byText (row (0), "M")) { click (centre (*b)); frames (3); check (state (*mc) != before, "blocco", "il muto non funziona"); click (centre (*b)); frames (3); }
            if (auto* b = byText (*mc, "Bloccato"); check (b != nullptr, "blocco", "pulsante Bloccato non trovato")) click (centre (*b));
            frames (6); check (! mc->isLocked(), "blocco", "il pulsante non sblocca"); checkPixels ("sblocco");
        }
        // misure e ingrandimenti
        for (int step = 0; step < 14; ++step)
        {
            static const int w[] = { 1500, 1500, 1500, 1500, 1500, 1500, 2560, 1200, 1000, 900, 760, 600, 480, 1500 }, h[] = { 860, 860, 860, 860, 860, 860, 1400, 700, 600, 520, 520, 400, 260, 860 };
            static const float z[] = { 0.7f, 0.9f, 1.1f, 1.25f, 1.5f, 2.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f };
            sc->setZoom (z[step]); size (w[step], h[step]); framesMs (150);
            const String when = "a " + String (w[step]) + "x" + String (h[step]) + ", " + String (juce::roundToInt (z[step] * 100)) + "%";
            checkCoverage (*mc, when, true);
            checkPixels ("ridimensione " + when);
            auto* m = byText (row (0), "M");
            if (m == nullptr) continue;
            const auto before = state (*mc);
            if (host->getLocalBounds().toFloat().contains (centre (*m))) { click (centre (*m)); frames (4); check (linesChanged (before, state (*mc)) == 1, "traccia", "il clic su M non funziona " + when); checkPixels ("muto " + when); ctrl ('z'); frames (4); }
            // avviso "Annulla": usa il posto dello stato, non deve coprire altro
            const size_t n = tracks.size();
            mc->selectTrack (tracks.back().get()); key (juce::KeyPress::deleteKey); frames (6);
            check (tracks.size() == n - 1, "tasti", "Canc non elimina la traccia " + when);
            for (auto* b : all<juce::TextButton> (*mc))
                if (b->getButtonText().startsWith ("Annulla ("))
                {
                    const auto tb = mc->getLocalArea (b->getParentComponent(), b->getParentComponent()->getLocalBounds());
                    for (auto* p : all<StatusPills> (*mc))
                    {
                        const auto pb = mc->getLocalArea (p, p->getLocalBounds().withTrimmedLeft (juce::jmax (0, p->getWidth() - p->usedWidth())));
                        check (! tb.intersects (pb), "coperti", "l'avviso Annulla copre CPU e latenza " + when + ": " + tb.toString() + " / " + pb.toString());
                    }
                    if (host->getLocalBounds().toFloat().contains (centre (*b))) { click (centre (*b)); frames (6); }
                }
            if (tracks.size() != n) { ctrl ('z'); frames (4); }
            check (tracks.size() == n, "annulla", "il pulsante Annulla non rimette la traccia " + when);
            checkPixels ("eliminazione annullata " + when);
        }
        // zoom da tastiera
        key ('+', juce::ModifierKeys::commandModifier, '+'); check (sc->getZoom() > 1.05f, "tasti", "Ctrl + non ingrandisce"); key ('0', juce::ModifierKeys::commandModifier, '0'); check (sc->getZoom() == 1.0f, "tasti", "Ctrl 0 non torna al 100%");
        // colonne strette
        mc->setNarrowStrips (true); frames (6); checkCoverage (*mc, "con le colonne strette", true); checkPixels ("colonne strette"); mc->setNarrowStrips (false); frames (4);
        // rumore di misure: i meter si ridisegnano da soli
        for (int i = 0; i < 30; ++i) { for (auto& t : tracks) { t->peakL = 0.1f * (float) (i % 11); t->peakR = 0.07f * (float) (i % 13); } frames (1); }
        framesMs (400); checkPixels ("meter in movimento");

        dialogs (*mc);
        host->onKey = nullptr;
        sc.reset();
        juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
    }

    //============================================================================== finestre secondarie
    void window (juce::TopLevelWindow& w, const String& name, const std::function<bool()>& closed)
    {
        area = name;
        w.setTopLeftPosition (-8000, 100);   // fuori dallo schermo
        pump (400);
        auto* c = dynamic_cast<juce::ResizableWindow&> (w).getContentComponent();
        auto* peer = w.getPeer();
        if (! check (c != nullptr && peer != nullptr, "finestre", "non si apre")) return;
        std::vector<Component*> v;
        controls (*c, v);
        for (auto* k : v)
        {
            const auto b = c->getLocalArea (k, k->getLocalBounds());
            check (c->getLocalBounds().contains (b) || k->findParentComponentOfClass<juce::Viewport>() != nullptr, "dentro la finestra", nameOf (k) + " esce dalla finestra");
        }
        testTabs (*c, [&] (int code, int m) { peer->handleKeyPress (juce::KeyPress (code, juce::ModifierKeys (m), 0)); });
        peer->handleKeyPress (juce::KeyPress (juce::KeyPress::escapeKey)); pump (60);
        line (name + ": Esc " + (closed() ? "chiude" : "non chiude") + " la finestra");
        if (closed()) return;
        dynamic_cast<juce::DocumentWindow&> (w).closeButtonPressed(); pump (60);
        check (closed(), "finestre", "la X non chiude");
    }
    void dialogs (MainComponent& mc)
    {
        const auto tmp = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("bq-prova-interazione");
        tmp.deleteRecursively(); tmp.createDirectory();
        {
            bool shut = false;
            juce::AudioDeviceManager dm;
            for (auto* n : { "Windows Audio", "ASIO" }) dm.addAudioDeviceType (std::make_unique<DialogsTest::FakeType> (n));
            dm.initialise (4, 2, nullptr, true);
            { SimpleWindow w ("Impostazioni audio", new AudioSettingsPanel (dm, mc.getEngine(), nullptr), [&] { shut = true; }); window (w, "Impostazioni audio", [&] { return shut; }); }
            dm.closeAudioDevice();
        }
        {
            bool shut = false;
            juce::KnownPluginList list; juce::AudioPluginFormatManager fm;
            SimpleWindow w ("Gestione plugin", new PluginManagerPanel (fm, list, tmp.getChildFile ("crash.txt"), nullptr), [&] { shut = true; });
            window (w, "Gestione plugin", [&] { return shut; });
        }
        {
            bool shut = false;
            juce::PropertiesFile props (tmp.getChildFile ("prova.settings"), juce::PropertiesFile::Options());
            props.setValue ("apoFolder", tmp.getFullPathName());
            SimpleWindow w ("Importa da Equalizer APO", new ApoImportPanel (mc, &props), [&] { shut = true; });
            window (w, "Importa da Equalizer APO", [&] { return shut; });
        }
        // nome del preset: Invio conferma, Esc annulla, nome vuoto non fa niente
        area = "Nome del preset";
        for (int i = 0; i < 3; ++i)
        {
            String got = "-";
            askPresetName ("Rinomina preset", "Voce", [&got] (const String& s) { got = s; });
            pump (250);
            auto* m = modal();
            if (! check (m != nullptr && m->getPeer() != nullptr, "finestre", "non si apre")) break;
            auto te = all<juce::TextEditor> (*m);
            check (! te.empty() && (te[0]->hasKeyboardFocus (true) || ! juce::Process::isForegroundProcess()), "finestre", "la casella del nome non ha la tastiera appena aperta");
            if (! te.empty() && i != 1) te[0]->setText (i == 0 ? "Nuovo" : "", false);
            m->getPeer()->handleKeyPress (juce::KeyPress (i == 1 ? juce::KeyPress::escapeKey : juce::KeyPress::returnKey)); pump (150);
            check (modal() == nullptr, "finestre", String (i == 1 ? "Esc" : "Invio") + " non chiude");
            check (got == (i == 0 ? "Nuovo" : "-"), "finestre", "risultato '" + got + "'");
            closeMenus();
        }
        // modifiche non salvate: Esc annulla, "Non salvare" crea il progetto nuovo
        area = "Modifiche non salvate";
        for (int i = 0; i < 2; ++i)
        {
            mc.markDirty();
            const auto before = state (mc);
            ctrl ('n'); pump (300);
            auto* m = modal();
            if (! check (m != nullptr && m->getPeer() != nullptr, "finestre", "Ctrl+N non chiede conferma")) break;
            if (i == 0) m->getPeer()->handleKeyPress (juce::KeyPress (juce::KeyPress::escapeKey));
            else for (auto* b : all<juce::TextButton> (*m)) if (b->getButtonText() == "Non salvare")
            {
                const auto p = m->getPeer()->getComponent().getLocalPoint (b, b->getLocalBounds().toFloat().getCentre());
                clock += 1000; auto& peer = *m->getPeer(); send (peer, p, {}); send (peer, p, left()); send (peer, p, {}); break;
            }
            pump (300); frames (4);
            check (modal() == nullptr, "finestre", String (i == 0 ? "Esc" : "Non salvare") + " non chiude la domanda");
            check ((state (mc) == before) == (i == 0), "finestre", i == 0 ? "Esc cambia il progetto" : "Non salvare non crea il progetto nuovo");
            closeMenus();
        }
        checkPixels ("progetto nuovo");
        area = "Progetto vuoto";
        auto& tracks = mc.getEngine().getTracks();
        while (! tracks.empty()) { mc.selectTrack (tracks.back().get()); const auto n = tracks.size(); key (juce::KeyPress::deleteKey); frames (4); if (tracks.size() == n) break; }
        framesMs (300);
        check (tracks.empty(), "progetto vuoto", "Canc non svuota il progetto: tracce " + String ((int) tracks.size()));
        checkCoverage (mc, "senza tracce", true); checkPixels ("progetto vuoto");
        juce::TextButton* add = nullptr;
        for (auto* b : all<juce::TextButton> (mc)) if (b->getButtonText() == "Aggiungi traccia" && b->getWidth() > 80) add = b;
        if (check (add != nullptr, "progetto vuoto", "manca il pulsante Aggiungi traccia"))
        {
            click (centre (*add)); framesMs (300);
            check (tracks.size() == 1, "progetto vuoto", "il pulsante non aggiunge la traccia"); checkPixels ("prima traccia");
        }
        tmp.deleteRecursively();
    }

    //==============================================================================
    static void run (const juce::File& f, const String& partsIn)
    {
        InteractionTest t;
        t.out = f;
        static juce::File crashLog;
        crashLog = f;
        juce::SystemStats::setApplicationCrashHandler ([] (void* info)   // se il programma cade, nel resoconto resta dove
        {
            // come EXCEPTION_RECORD di Windows (windows.h qui darebbe conflitti di nomi)
            struct Record { unsigned long code, flags; void* next; void* address; unsigned long count; juce::pointer_sized_uint extra[15]; };
            juce::DynamicLibrary k32 ("kernel32.dll");
            using ModuleFn = void* (__stdcall*) (const wchar_t*);
            using TraceFn = unsigned short (__stdcall*) (unsigned long, unsigned long, void**, unsigned long*);
            const auto moduleOf = (ModuleFn) k32.getFunction ("GetModuleHandleW");
            const auto trace = (TraceFn) k32.getFunction ("RtlCaptureStackBackTrace");
            const auto* e = info != nullptr ? *static_cast<Record**> (info) : nullptr;
            if (e != nullptr && moduleOf != nullptr && trace != nullptr)
            {
                // codice, indirizzo relativo al programma e indirizzi di ritorno: con il .pdb danno la riga esatta
                const auto base = (juce::pointer_sized_uint) moduleOf (nullptr);
                juce::String s ("codice " + juce::String::toHexString ((int) e->code) + ", punto +" + juce::String::toHexString ((juce::int64) ((juce::pointer_sized_uint) e->address - base)));
                if (e->count > 1) s << ", memoria " << juce::String::toHexString ((juce::int64) e->extra[1]);
                void* st[48]; const int n = trace (0, 48, st, nullptr);
                for (int i = 0; i < n; ++i) s << "\n  +" << juce::String::toHexString ((juce::int64) ((juce::pointer_sized_uint) st[i] - base));
                crashLog.appendText (s + "\n", false, false, "\n");
            }
            crashLog.appendText ("CADUTA (thread " + juce::String (juce::MessageManager::existsAndIsCurrentThread() ? "dei messaggi" : "secondario") + ")\n" + juce::SystemStats::getStackBacktrace(), false, false, "\n");
        });
        f.deleteFile(); f.create();
        Host h;
        t.host = &h;
        t.send (*h.peer, { 1.0f, 1.0f }, {});   // il primo evento crea la sorgente "penna"
        t.fxLook = std::make_unique<FxLook> (h);
        auto parts = juce::StringArray::fromTokens (partsIn, ",", "");
        parts.removeEmptyStrings();
        auto want = [&] (const String& p) { return parts.isEmpty() || parts.contains (p); };
        const int n = (int) AuditionFx::infos().size();
        {
            StudioLookAndFeel lnf;
            juce::LookAndFeel::setDefaultLookAndFeel (&lnf);
            for (int k = 0; k < n; ++k)
            {
                if (parts.contains ("foto") || parts.contains ("foto" + String (k))) t.photos (k);
                if (parts.contains ("silenzio") || parts.contains ("silenzio" + String (k))) t.silence (k);
                if (want ("editor") || parts.contains ("fx" + String (k)) || parts.contains ("ed" + String (k))) t.editor (k);
                if (want ("misure") || parts.contains ("fx" + String (k)) || parts.contains ("mi" + String (k))) t.sizes (k);
            }
            if (want ("perdite")) for (int k : { 1, 6, 11, 14 }) t.longRun (k);
            if (want ("apri")) for (int k = 0; k < n; ++k) { t.openClose (k, false); t.openClose (k, true); }
            juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
        }
        if (want ("principale")) t.mainWindow();
        t.closeMenus();
        t.line ("\n== Riepilogo (riusciti / falliti)");
        for (auto& [k, c] : t.counts) t.line ("  " + k + ": " + String (c.first) + " / " + String (c.second));
        t.line ("  differenze lievi nei bordi (non visibili): " + String (t.slight) + ", la piu' grande " + String (t.slightMost) + " pixel, " + t.slightWhere);
        t.line ("  confronti saltati per animazioni continue: " + String (t.animated) + " " + t.animatedWhere.joinIntoString (", "));
        t.line ("DIFETTI: " + String (t.defects));
    }
};
