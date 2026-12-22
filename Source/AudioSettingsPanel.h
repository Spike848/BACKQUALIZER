#pragma once
#include "MainComponent.h"

/** Contenuto della finestra "Impostazioni audio": scheda audio (selettore di JUCE) e opzioni del programma, in due riquadri.
    Il selettore cambia altezza con la scheda scelta: i riquadri e la finestra lo seguono, se non ci sta si scorre. */
struct AudioSettingsPanel : public juce::Component
{
    AudioSettingsPanel (juce::AudioDeviceManager& dm, AudioEngine& eng, juce::PropertiesFile* props) : sel (dm, 0, 16, 0, 16, false, false, true, false)
    {
        using namespace juce;
        Dlg::heading (deviceTitle, "Scheda audio");
        Dlg::heading (optionsTitle, "Prestazioni e avvio");
        for (auto* c : { (Component*) &deviceTitle, (Component*) &optionsTitle, (Component*) &sel }) body.addAndMakeVisible (c);
        sel.setItemHeight (28);
        view.setViewedComponent (&body, false);
        view.setScrollBarsShown (true, false);
        addAndMakeVisible (view);
        multiCore.setToggleState (eng.multiCoreEnabled.load(), dontSendNotification);
        multiCore.setTooltip (juce::String (u8"Con tracce pesanti (es. riduzione rumore, molti plugin) le tracce vengono elaborate\n"
                              u8"contemporaneamente su pi\u00f9 core del processore (") + String (eng.numWorkerThreads()) + juce::String (u8" core in aiuto).\n"
                              u8"Si attiva da solo solo quando serve; il risultato \u00e8 identico. Spegnilo se un plugin d\u00e0 problemi."));
        multiCore.onClick = [this, &eng, props]
        {
            eng.multiCoreEnabled = multiCore.getToggleState();
            if (props != nullptr) props->setValue ("multiCore", multiCore.getToggleState());
        };
        body.addAndMakeVisible (multiCore);
        sleepSilent.setToggleState (eng.sleepWhenSilent.load(), dontSendNotification);
        sleepSilent.setTooltip ("Una traccia con ingresso e uscita in silenzio da 2 secondi ferma i suoi plugin (niente CPU)\n"
                                "e riparte da sola appena arriva segnale. Spegnilo se usi plugin che producono suono da soli.");
        sleepSilent.onClick = [this, &eng, props]
        {
            eng.sleepWhenSilent = sleepSilent.getToggleState();
            if (props != nullptr) props->setValue ("sleepSilent", sleepSilent.getToggleState());
        };
        body.addAndMakeVisible (sleepSilent);
        autostart.setToggleState (Autostart::isEnabled(), dontSendNotification);
        autostart.setTooltip ("All'accensione del PC BACKQUALIZER parte da solo, nascosto nella tray, con l'ultima sessione");
        autostart.onClick = [this]
        {
            Autostart::setEnabled (autostart.getToggleState());
            autostart.setToggleState (Autostart::isEnabled(), dontSendNotification);   // mostra lo stato vero del registro
        };
        body.addAndMakeVisible (autostart);
        body.owner = this;
        body.setSize (600, 100);
        layout();
        setSize (600, body.getHeight());
        ready = true;
    }

    void resized() override
    {
        view.setBounds (getLocalBounds());
        layout();
    }

private:
    /** Selettore di JUCE con gli elenchi dei canali arrotondati come le altre caselle. */
    struct Selector : juce::AudioDeviceSelectorComponent
    {
        using AudioDeviceSelectorComponent::AudioDeviceSelectorComponent;
        void paintOverChildren (juce::Graphics& g) override { frame (g, *this); }
        static void alignLabels (juce::Component& c)   // etichette tutte a filo con le caselle
        {
            for (auto* k : c.getChildren())
                if (auto* l = dynamic_cast<juce::Label*> (k)) { if (l->getX() < c.proportionOfWidth (0.34f)) l->setJustificationType (juce::Justification::centredRight); }
                else if (dynamic_cast<juce::Viewport*> (k) == nullptr && dynamic_cast<juce::ComboBox*> (k) == nullptr) alignLabels (*k);
        }
        void frame (juce::Graphics& g, juce::Component& c)
        {
            for (auto* k : c.getChildren())
            {
                if (dynamic_cast<juce::Viewport*> (k) == nullptr) { frame (g, *k); continue; }
                const auto r = getLocalArea (&c, c.getLocalBounds()).toFloat();
                juce::Path corners;   // copre gli angoli vivi disegnati da JUCE
                corners.setUsingNonZeroWinding (false);
                corners.addRectangle (r.expanded (0.5f));
                corners.addRoundedRectangle (r, Dlg::radius);
                g.setColour (Dlg::card);
                g.fillPath (corners);
                g.setColour (Dlg::hairline (0.12f));
                g.drawRoundedRectangle (r.reduced (0.5f), Dlg::radius, 1.0f);
            }
        }
    };
    struct Body : juce::Component
    {
        void paint (juce::Graphics& g) override
        {
            Dlg::drawCard (g, deviceCard);
            Dlg::drawCard (g, optionsCard);
        }
        void childBoundsChanged (juce::Component* c) override { if (owner != nullptr && c == &owner->sel) owner->deviceChanged(); }
        juce::Rectangle<int> deviceCard, optionsCard;
        AudioSettingsPanel* owner = nullptr;
    };

    void layout()
    {
        if (busy) return;
        const juce::ScopedValueSetter<bool> guard (busy, true);
        const int w = juce::jmax (420, view.getWidth() > 0 ? view.getMaximumVisibleWidth() : 600), m = Dlg::margin;
        sel.setBounds (m, m + 32, w - m * 2, juce::jmax (1, sel.getHeight()));
        sel.resized();   // decide da solo la propria altezza
        Selector::alignLabels (sel);
        body.deviceCard = { m, m, w - m * 2, sel.getHeight() + 32 - 16 };
        deviceTitle.setBounds (m * 2, m + 12, w - m * 4, 22);
        int y = body.deviceCard.getBottom() + Dlg::gap;
        body.optionsCard = { m, y, w - m * 2, 12 + 22 + 8 + 3 * 32 + 10 };
        optionsTitle.setBounds (m * 2, y + 12, w - m * 4, 22);
        y += 42;
        for (auto* b : { &multiCore, &sleepSilent, &autostart }) { b->setBounds (m * 2 - 4, y, w - m * 4 + 4, 32); y += 32; }
        body.setSize (w, body.optionsCard.getBottom() + m);
        body.repaint();
    }
    void deviceChanged()
    {
        if (busy) return;
        const int before = body.getHeight();
        layout();
        // finestra alta quanto il contenuto: segue il cambio di scheda (se l'utente l'ha ridimensionata resta com'e')
        if (ready && getHeight() == before && body.getHeight() != before)
            if (auto* win = findParentComponentOfClass<juce::ResizableWindow>())
                win->setSize (win->getWidth(), win->getHeight() + body.getHeight() - before);
    }

    bool busy = false, ready = false;
    juce::Label deviceTitle, optionsTitle;
    juce::ToggleButton autostart { "Avvia BACKQUALIZER con Windows (nella tray)" };
    juce::ToggleButton sleepSilent { "Sospendi le tracce in silenzio (risparmia CPU)" };
    juce::ToggleButton multiCore { juce::String (u8"Usa pi\u00f9 core per le tracce pesanti") };
    Selector sel;
    Body body;
    juce::Viewport view;
};
