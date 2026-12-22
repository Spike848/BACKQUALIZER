#pragma once
#include <JuceHeader.h>

// WinUtil.cpp
enum class BqSeen { hidden, background, active };
BqSeen bqWindowSeen (void* hwnd, bool dragging, bool& covered);   // covered: visibile per Windows ma tutta dietro ad altre finestre
void   bqWatchDesktop (void (*onEvent) (int));                  // 0 = qualcosa e' cambiato, 1 = una finestra viene spostata, 2 = spostamento finito
void   bqUnwatchDesktop();
void   bqParkWindow (void* hwnd);
extern void* bqTestActiveWindow;                                // prove: finestra da considerare attiva (con bqTestActivity)
extern bool  bqTestActivity;

/** Quanto si vede una finestra del programma, per non disegnare a vuoto:
    - active: e' quella in uso, o ha il mouse sopra: fotogrammi pieni;
    - background: si vede ma si sta usando altro: fotogrammi pieni anche qui;
    - hidden: nella tray, ridotta a icona, coperta del tutto, su un altro desktop, schermo spento o PC bloccato: niente disegno.
    Il controllo e' leggero (due volte al secondo) e gli avvisi di Windows lo anticipano: al ritorno si riparte subito.
    Nel dubbio la finestra conta come visibile. Solo sul thread dei messaggi. */
class WindowActivity : private juce::Timer, private juce::DeletedAtShutdown
{
public:
    using Level = BqSeen;

    /** Da tenere come membro del componente che disegna: avvisa a ogni cambio. */
    class Watch : private juce::ComponentMovementWatcher, private juce::MouseListener
    {
    public:
        Watch (juce::Component& c, std::function<void()> f) : ComponentMovementWatcher (&c), comp (c), onChange (std::move (f))
        {
            hub().watches.push_back (this);
            comp.addMouseListener (this, true);
            hub().recheck();
        }
        ~Watch() override
        {
            comp.removeMouseListener (this);
            if (auto* h = instance()) h->watches.erase (std::remove (h->watches.begin(), h->watches.end(), this), h->watches.end());
        }
        Level level() const { return now; }
        bool hidden() const { return now == Level::hidden; }

    private:
        friend class WindowActivity;
        void check()
        {
            auto next = Level::hidden;
            covered = false;
            if (comp.isShowing())
            {
                auto* peer = comp.getPeer();
                auto* h = peer != nullptr ? peer->getNativeHandle() : nullptr;
                next = h != nullptr ? bqWindowSeen (h, hub().dragging, covered) : Level::active;   // finestre finte dei test
            }
            if (next != now) { now = next; if (onChange) onChange(); }
        }
        /** Potrebbe tornare a vedersi senza che JUCE lo dica (ridotta a icona, coperta): va ricontrollata. */
        bool worthPolling() const { auto* t = comp.getTopLevelComponent(); return t != nullptr && t->isVisible() && t->getPeer() != nullptr; }
        void componentMovedOrResized (bool, bool) override {}
        void componentPeerChanged() override { hub().recheck(); }
        void componentVisibilityChanged() override { hub().recheck(); }
        void mouseEnter (const juce::MouseEvent&) override { if (now != Level::active) hub().recheck(); }
        void mouseMove (const juce::MouseEvent&) override  { if (now != Level::active) hub().recheck(); }
        void mouseDown (const juce::MouseEvent&) override  { if (now != Level::active) hub().recheck(); }

        juce::Component& comp;
        std::function<void()> onChange;
        Level now = Level::hidden;
        bool covered = false;
    };

    static void recheckNow() { if (auto* h = instance()) h->recheck(); }

private:
    WindowActivity()
    {
        instance() = this;
        bqWatchDesktop ([] (int kind)
        {
            auto* h = instance();
            if (h == nullptr) return;
            if (kind != 0) h->dragging = kind == 1;
            h->soon = 5;      // subito, e ancora nei tre decimi dopo (le finestre che si chiudono restano visibili un attimo)
            h->recheck();
        });
    }
    ~WindowActivity() override { bqUnwatchDesktop(); instance() = nullptr; }
    static WindowActivity*& instance() { static WindowActivity* i = nullptr; return i; }
    static WindowActivity& hub() { if (instance() == nullptr) new WindowActivity(); return *instance(); }

    void recheck()
    {
        if (checking) return;
        const juce::ScopedValueSetter<bool> guard (checking, true);
        bool poll = false, anyCovered = false;
        for (size_t i = 0; i < watches.size(); ++i)   // per indice: un avviso puo' aggiungere o togliere finestre
        {
            auto* w = watches[i];
            w->check();
            if (i < watches.size() && watches[i] == w) { poll = poll || w->worthPolling(); anyCovered = anyCovered || w->covered; }
        }
        const int want = ! poll ? 0 : soon > 0 ? 60 : anyCovered ? 250 : 500;
        if (want == 0) stopTimer();
        else if (getTimerInterval() != want || ! isTimerRunning()) startTimer (want);
    }
    void timerCallback() override { if (soon > 0) --soon; recheck(); }

    std::vector<Watch*> watches;
    int soon = 0;
    bool dragging = false, checking = false;
};
