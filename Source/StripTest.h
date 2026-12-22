#pragma once
#include "MainComponent.h"
#include "UiSelfTest.h"

/** Foto e prove delle colonne del mixer: larghezze, 1 / 3 / 8 tracce, colonne strette, zoom, stati, valori scritti a mano.
    Uso: BACKQUALIZER.exe --test-strips "cartella"   (modalita' anteprima: niente scheda audio ne' impostazioni vere) */
struct StripTest
{
    static void run (const juce::File& d) { StripTest t; t.dir = d; t.go(); }

    juce::File dir;
    juce::String log;

    static void pump (int ms)
    {
        const auto end = juce::Time::getMillisecondCounter() + (juce::uint32) ms;
        while (juce::Time::getMillisecondCounter() < end)
            if (! juce::detail::dispatchNextMessageOnSystemQueue (true)) juce::Thread::sleep (1);
    }
    template <typename T> static T* find (juce::Component& c)
    {
        for (auto* k : c.getChildren()) { if (auto* t = dynamic_cast<T*> (k)) return t; if (auto* t = find<T> (*k)) return t; }
        return nullptr;
    }
    static void levels (MainComponent& mc, int frames = 8, float master = 0.42f)
    {
        const float lv[] = { 0.42f, 0.06f, 0.16f, 0.7f, 0.25f, 0.9f, 0.02f, 0.33f };
        for (int k = 0; k < frames; ++k)
        {
            int i = 0;
            for (auto& t : mc.engine.getTracks())
            {
                const float v = lv[i++ % 8] * (k == 0 ? 1.35f : 1.0f);   // il primo colpo piu' forte: si vede il picco tenuto
                t->peakL = v; t->peakR = v * 0.8f;
                t->energySamples = 1; t->energyL = v * v * 0.12f; t->energyR = v * v * 0.08f;
            }
            auto& m = mc.engine.getMaster();
            m.peakL = master; m.peakR = master * 0.88f; m.energySamples = 1; m.energyL = 0.03f; m.energyR = 0.025f;
            mc.refreshMetersNow();
        }
    }
    void shot (juce::Component& c, const juce::String& name, float scale = 1.0f, juce::Rectangle<int> area = {})
    {
        const auto img = c.createComponentSnapshot (area.isEmpty() ? c.getLocalBounds() : area, true, scale);
        const auto f = dir.getChildFile (name + ".png");
        f.deleteFile();
        juce::FileOutputStream os (f);
        juce::PNGImageFormat().writeImageToStream (img, os);
    }

    void go()
    {
        using namespace juce;
        dir.createDirectory();
        MainComponent::previewMode = true;
        auto* mc = new MainComponent();
        ScaledContent sc (mc, 760, 520, ScaledContent::Mode::fill);
        auto& tracks = mc->engine.getTracks();
        const std::pair<int, int> sizes[] = { { 800, 500 }, { 1000, 650 }, { 1150, 700 }, { 1500, 860 }, { 1920, 1080 } };
        auto all = [&] (const String& tag)
        {
            for (auto [w, h] : sizes) { sc.setSize (w, h); levels (*mc); shot (sc, tag + "_" + String (w)); }
        };
        mc->selectTrack (tracks.front().get());
        all ("t3");
        for (float z : { 1.25f, 1.5f }) { sc.setSize (1920, 1080); sc.setZoom (z); levels (*mc); shot (sc, "zoom" + String (roundToInt (z * 100.0f))); }
        sc.setZoom (1.0f);
        mc->setNarrowStrips (true);
        for (auto [w, h] : { std::pair { 1000, 650 }, std::pair { 1500, 860 } }) { sc.setSize (w, h); levels (*mc); shot (sc, "strette_" + String (w)); }
        mc->setNarrowStrips (false);

        // stati di una colonna, ingranditi: scritti a mano perche' nella foto il mouse non c'e'
        sc.setSize (1500, 860);
        levels (*mc);
        auto& voce = *mc->rows[0];
        auto& synth = *mc->rows[2];
        for (int k = 0; k < 400; ++k) mc->refreshMetersNow();   // silenzio: tutto calmo
        shot (sc, "silenzio");
        levels (*mc);
        auto label = [] (Slider& s) { return find<Label> (s); };
        auto press = [] (Slider& s, bool down)
        {
            const auto src = Desktop::getInstance().getMainMouseSource();
            const Point<float> p ((float) s.getWidth() * 0.5f, (float) s.getHeight() * 0.4f);
            const MouseEvent e (src, p, ModifierKeys (ModifierKeys::leftButtonModifier), MouseInputSource::defaultPressure, 0.0f, 0.0f, 0.0f, 0.0f,
                                &s, &s, Time::getCurrentTime(), p, Time::getCurrentTime(), 1, false);
            if (down) s.mouseDown (e); else s.mouseUp (e);
        };
        voce.fxRows[2]->showRemove (true); voce.fxRows[2]->name.setState (Button::buttonOver); voce.addSlotButton.setState (Button::buttonOver);
        shot (voce, "stato_scelta", 2.0f);
        voce.fxRows[2]->showRemove (false); voce.fxRows[2]->name.setState (Button::buttonNormal); voce.addSlotButton.setState (Button::buttonNormal);
        {
            const float g0 = tracks[2]->gainDb.load();
            press (synth.fader, true);
            synth.muteButton.setState (Button::buttonOver); synth.soloButton.setState (Button::buttonDown);
            shot (synth, "stato_trascina", 2.0f);
            press (synth.fader, false);
            synth.fader.setValue (g0, dontSendNotification); tracks[2]->gainDb = g0;
            synth.muteButton.setState (Button::buttonNormal); synth.soloButton.setState (Button::buttonNormal);
        }
        tracks[0]->solo = true; tracks[1]->mute = false; tracks[2]->monoToStereo = true; mc->rows[0]->refreshControls(); mc->rows[1]->refreshControls(); mc->rows[2]->refreshControls();
        mc->selectTrack (nullptr);
        levels (*mc, 8, 1.2f);
        shot (sc, "stato_solo_clip");
        tracks[0]->solo = false; tracks[2]->monoToStereo = false;
        for (auto* r : mc->rows) r->refreshControls();

        // valori scritti: Invio, Esc, vuoto, virgola, pan; annulla
        {
            auto type = [&] (Slider& s, const String& text, bool enter)
            {
                auto* l = label (s);
                l->showEditor();
                auto* ed = l->getCurrentTextEditor();
                if (ed == nullptr) { log << "campo non aperto\n"; return; }
                ed->setText (text, false);
                if (text == "-7,5") shot (synth, "stato_scrivi", 2.0f);
                ed->keyPressed (KeyPress (enter ? KeyPress::returnKey : KeyPress::escapeKey));
                pump (20);
            };
            auto& t = *tracks[2];
            auto check = [&] (const char* what, float got, float want)
            { log << what << ": " << String (got, 3) << (std::abs (got - want) < 0.001f ? "  ok" : "  <-- atteso " + String (want, 3)) << "\n"; };
            const float g0 = t.gainDb.load(), p0 = t.pan.load();
            mc->clearUndo();
            type (synth.fader, "-7,5", true);   check ("volume scritto -7,5 + Invio", t.gainDb.load(), -7.5f);
            type (synth.fader, "3", false);     check ("volume scritto 3 + Esc", t.gainDb.load(), -7.5f);
            type (synth.fader, "", true);       check ("volume vuoto + Invio", t.gainDb.load(), -7.5f);
            type (synth.fader, "99", true);     check ("volume 99 + Invio (limite)", t.gainDb.load(), 12.0f);
            type (synth.fader, "-inf", true);   check ("volume -inf + Invio", t.gainDb.load(), -60.0f);
            mc->undoLast();                     check ("annulla (modifiche ravvicinate = un passo)", t.gainDb.load(), g0);
            type (synth.panKnob, "L50", true);  check ("pan L50 + Invio", t.pan.load(), -0.5f);
            type (synth.panKnob, "R20", false); check ("pan R20 + Esc", t.pan.load(), -0.5f);
            type (synth.panKnob, "", true);     check ("pan vuoto + Invio", t.pan.load(), -0.5f);
            type (synth.panKnob, "c", true);    check ("pan c + Invio", t.pan.load(), 0.0f);
            type (synth.panKnob, "12,5", true); check ("pan 12,5 + Invio", t.pan.load(), 0.13f);
            mc->undoLast();                     check ("annulla pan", t.pan.load(), p0);
        }

        // passaggi morbidi: con la finestra visibile il timer parte, finisce e si ferma (finestra fuori dallo schermo)
        {
            sc.addToDesktop (ComponentPeer::windowIsTemporary | ComponentPeer::windowIgnoresKeyPresses);
            sc.setTopLeftPosition (-6000, 0);
            sc.setVisible (true);
            pump (600);
            log << "animazioni a riposo: " << Ui::SoftAnimator::numRunning() << (Ui::SoftAnimator::numRunning() == 0 ? "  ok" : "  <-- attese 0") << "\n";
            voce.createComponentSnapshot (voce.getLocalBounds());
            voce.muteButton.triggerClick();
            int seen = 0; double lastMs = 0; const auto t0 = Time::getMillisecondCounterHiRes();
            while (Time::getMillisecondCounterHiRes() - t0 < 800.0)
            {
                pump (4);
                voce.createComponentSnapshot (voce.getLocalBounds());   // fuori dallo schermo Windows non chiede il disegno
                if (const int k = Ui::SoftAnimator::numRunning(); k > 0) { seen = jmax (seen, k); lastMs = Time::getMillisecondCounterHiRes() - t0; }
            }
            log << "clic su M: animazioni insieme " << seen << ", ferme dopo " << String (lastMs, 0) << " ms"
                << (seen > 0 && Ui::SoftAnimator::numRunning() == 0 && lastMs < 700.0 ? "  ok" : "  <--") << "\n";
            sc.removeFromDesktop();
            tracks[0]->mute = false; voce.refreshControls();
        }

        // 8 tracce, con molti effetti sulla prima
        while (tracks.size() < 8) mc->addTrack();
        for (auto k : { AuditionFx::Kind::dynamics, AuditionFx::Kind::parametricEQ, AuditionFx::Kind::compressor, AuditionFx::Kind::hardLimiter })
        { String err; mc->engine.addPlugin (*tracks[0], builtinFxDescription (k), err); }
        tracks[3]->name = "Voce con un nome molto lungo"; tracks[4]->pan = -1.0f; tracks[5]->gainDb = -60.0f; tracks[6]->gainDb = 12.0f; tracks[7]->pan = 1.0f;
        tracks[3]->inRoute = { "Microfono USB (Scheda di prova)", 0, false };
        mc->rebuildRows();
        for (auto [w, h] : { std::pair { 1000, 650 }, std::pair { 1500, 860 }, std::pair { 1920, 1080 } }) { sc.setSize (w, h); levels (*mc); shot (sc, "t8_" + String (w)); }
        mc->setNarrowStrips (true);
        for (auto [w, h] : { std::pair { 1150, 700 }, std::pair { 1920, 1080 } }) { sc.setSize (w, h); levels (*mc); shot (sc, "t8_strette_" + String (w)); }
        mc->setNarrowStrips (false);
        while (tracks.size() > 1) mc->removeTrackImmediately (tracks.back().get());
        pump (50);
        for (auto [w, h] : { std::pair { 800, 500 }, std::pair { 1500, 860 }, std::pair { 1920, 1080 } }) { sc.setSize (w, h); levels (*mc); shot (sc, "t1_" + String (w)); }
        dir.getChildFile ("colonne.txt").replaceWithText (log);
    }
};
