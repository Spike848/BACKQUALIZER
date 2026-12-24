#pragma once

#include "MainComponent.h"

/** Autotest grafico senza scheda audio: disegna meter ed editor degli effetti integrati in PNG.
    Con una cartella di riferimento confronta le immagini pixel per pixel.
    Uso: BACKQUALIZER.exe --test-ui "cartella" ["cartella di riferimento"] */
namespace juce::detail { bool dispatchNextMessageOnSystemQueue (bool returnIfNoPendingMessages); }   // JUCE: un messaggio in coda (solo test)
#include "EffectWindowTest.h"

namespace UiSelfTest
{
    using namespace juce;

    inline void save (Component& c, const File& f)
    {
        auto img = c.createComponentSnapshot (c.getLocalBounds(), true, 1.0f);
        f.deleteFile();
        FileOutputStream os (f);
        PNGImageFormat().writeImageToStream (img, os);
    }

    inline String compare (const File& a, const File& b)
    {
        auto ia = ImageFileFormat::loadFrom (a), ib = ImageFileFormat::loadFrom (b);
        if (! ia.isValid() || ! ib.isValid()) return "mancante";
        if (ia.getBounds() != ib.getBounds()) return "dimensioni diverse";
        int diffPx = 0, maxD = 0;
        for (int y = 0; y < ia.getHeight(); ++y)
            for (int x = 0; x < ia.getWidth(); ++x)
            {
                const auto p = ia.getPixelAt (x, y), q = ib.getPixelAt (x, y);
                const int d = jmax (std::abs (p.getRed() - q.getRed()), std::abs (p.getGreen() - q.getGreen()), std::abs (p.getBlue() - q.getBlue()));
                if (d > 0) ++diffPx;
                maxD = jmax (maxD, d);
            }
        return String (diffPx) + " pixel diversi su " + String (ia.getWidth() * ia.getHeight()) + ", differenza massima " + String (maxD);
    }

    /** Analizzatore e catena con dati veri: una voce sintetica passa dagli effetti (senza scheda audio), poi si
        fotografano le tre viste, il mirino, i riquadri di ogni effetto e le schermate vuote. Misura anche il disegno. */
    inline void liveScreens (Component& sc, MainComponent& mc, const File& dir)
    {
        using K = AuditionFx::Kind;
        auto& eng = mc.getEngine();
        auto& tracks = eng.getTracks();
        auto feed = [&] (Track& t, int blocks)
        {
            AudioBuffer<float> b (2, 512);
            MidiBuffer m;
            static double ph = 0.0;
            for (int k = 0; k < blocks; ++k)
            {
                const float env = 0.35f + 0.25f * std::sin ((float) k * 0.21f);
                for (int i = 0; i < 512; ++i)
                {
                    ph += 2.0 * MathConstants<double>::pi * 208.0 / 48000.0;
                    float v = 0.0f;
                    for (int h = 1; h < 24; ++h) v += std::sin ((float) std::fmod (ph * h, 2.0 * MathConstants<double>::pi)) / (float) h;
                    b.setSample (0, i, v * env); b.setSample (1, i, v * env * 0.9f);
                }
                for (auto& s : t.plugins) if (! s->bypassed.load()) { s->instance->processBlock (b, m); s->cpuLoad = 0.004f + 0.013f * (float) (s->uid % 4); }
                if (k % 2 == 0) mc.refreshMetersNow();
            }
        };
        auto fill = [&] (Track& t, std::initializer_list<K> kinds)
        {
            t.plugins.clear();
            String err;
            for (auto k : kinds) eng.addPlugin (t, builtinFxDescription (k), err);
        };
        auto set = [] (Track& t, int slot, const char* id, float v)
        {
            for (auto* p : t.plugins[(size_t) slot]->instance->getParameters())
                if (auto* r = dynamic_cast<RangedAudioParameter*> (p); r != nullptr && r->getParameterID() == id) r->setValueNotifyingHost (r->convertTo0to1 (v));
        };
        sc.setSize (1500, 860);
        auto& t = *tracks.front();
        mc.selectTrack (&t);
        for (auto& q : tracks) { q->mute = false; q->solo = false; }
        set (t, 0, "hpOn", 1.0f); set (t, 0, "hpFreq", 90.0f); set (t, 0, "b1On", 1.0f); set (t, 0, "b1Freq", 320.0f); set (t, 0, "b1Gain", -5.0f);
        set (t, 0, "b2On", 1.0f); set (t, 0, "b2Freq", 3200.0f); set (t, 0, "b2Gain", 6.0f); set (t, 0, "hsGain", 4.0f); set (t, 0, "hsFreq", 9000.0f);
        set (t, 2, "boost", 6.0f);
        feed (t, 120);
        save (sc, dir.getChildFile ("vivo_spettro.png"));
        mc.spectrum.pointAt ({ (float) mc.spectrum.getWidth() * 0.62f, (float) mc.spectrum.getHeight() * 0.45f });
        save (sc, dir.getChildFile ("vivo_mirino.png"));
        mc.spectrum.setMode (0);
        Thread::sleep (90);
        save (mc.spectrum, dir.getChildFile ("vivo_dissolvenza.png"));
        Thread::sleep (200);
        feed (t, 40);
        save (sc, dir.getChildFile ("vivo_onda.png"));
        mc.spectrum.setMode (2);
        Thread::sleep (300);
        feed (t, 20);
        mc.spectrum.pointAt ({ (float) mc.spectrum.getWidth() - 40.0f, (float) mc.spectrum.getHeight() * 0.6f });
        save (sc, dir.getChildFile ("vivo_curva.png"));
        mc.spectrum.pointAt ({ -1.0f, -1.0f });
        mc.spectrum.setMode (1);
        Thread::sleep (300);

        // tutti gli effetti, quattro alla volta
        const std::initializer_list<K> groups[] = { { K::dynamics, K::apoEQ, K::wider, K::multiband }, { K::deesser, K::denoise, K::deepener, K::dynamicBand },
                                                    { K::pitchCorrector, K::voiceRestore, K::autoVocoder, K::retroColor }, { K::lowControl, K::voiceClean, K::tonalBalance, K::dereverb }, { K::glitch } };
        int n = 0;
        for (auto& gr : groups)
        {
            fill (t, gr);
            if (n == 0)
            {
                set (t, 0, "compOn", 1.0f);
                if (auto* a = dynamic_cast<AuditionFx::ApoEQ*> (t.plugins[1]->instance.get()))
                    a->setConfig ("Preamp: -4 dB\nFilter: ON PK Fc 2500 Hz Gain 7 dB Q 1.4\nFilter: ON LSC Fc 120 Hz Gain -6 dB\n");
            }
            if (n == 1) { set (t, 3, "threshold", -45.0f); set (t, 3, "range", 12.0f); set (t, 0, "sens", 100.0f); }
            if (n == 3) { set (t, 1, "amount", 60.0f); t.plugins[3]->bypassed = true; }
            feed (t, 300);
            save (*mc.chainStrip, dir.getChildFile ("catena_" + String (++n) + ".png"));
        }
        // plugin esterno (finto: solo la descrizione conta per il disegno), effetto escluso, catena lunga
        {
            FxCard c;
            c.name = "Pro-Q 4"; c.setSize (270, 104);
            PluginSlot s;
            s.description.manufacturerName = "FabFilter"; s.description.pluginFormatName = "VST3";
            c.attach (s);
            save (c, dir.getChildFile ("catena_esterno.png"));
        }

        // costo del solo analizzatore e della sola catena
        {
            String log;
            fill (t, { K::parametricEQ, K::compressor, K::hardLimiter });
            feed (t, 20);
            auto time = [&] (Component& c, int count)
            {
                Image im (Image::ARGB, c.getWidth(), c.getHeight(), true);
                double best = 1.0e9;
                for (int series = 0; series < 5; ++series)
                {
                    const auto t0 = Time::getHighResolutionTicks();
                    for (int k = 0; k < count; ++k) { Graphics g (im); c.paintEntireComponent (g, true); }
                    best = jmin (best, Time::highResolutionTicksToSeconds (Time::getHighResolutionTicks() - t0) / count);
                }
                return String (best * 1000.0, 3) + " ms\n";
            };
            for (int m : { 0, 1, 2 })
            {
                mc.spectrum.setMode (m);
                Thread::sleep (300);
                mc.refreshMetersNow();
                time (mc.spectrum, 2);
                log << "analizzatore, vista " << m << ": " << time (mc.spectrum, 40);
            }
            mc.spectrum.setMode (1);
            mc.spectrum.setPeaks (false);
            Thread::sleep (300);
            log << "analizzatore, spettro senza picchi: " << time (mc.spectrum, 40);
            mc.spectrum.setPeaks (true);
            log << "catena effetti (3 riquadri): " << time (*mc.chainStrip, 40);
            dir.getChildFile ("prestazioni_vivo.txt").replaceWithText (log);
        }

        // schermate vuote: traccia senza effetti, analizzatore in silenzio, progetto senza tracce
        mc.selectTrack (tracks[2].get());
        mc.refreshMetersNow();
        save (*mc.chainStrip, dir.getChildFile ("vuoto_catena.png"));
        {
            SpectrumView v;
            v.sourceName = "Voce";
            v.setSize (740, 560);
            std::vector<float> zero ((size_t) SpectrumView::fftSize, 0.0f);
            for (int k = 0; k < 3; ++k) v.pushFrame (zero.data(), 48000.0);
            save (v, dir.getChildFile ("vuoto_analizzatore.png"));
        }
        // barra di stato con la CPU alta
        for (auto [cpu, col, name] : { std::tuple { 0.12f, Palette::violet.brighter (0.25f), "stato_bassa.png" }, std::tuple { 0.63f, Palette::fireYellow, "stato_media.png" }, std::tuple { 0.91f, Palette::danger, "stato_alta.png" } })
        {
            struct Dark : Component { void paint (Graphics& g) override { g.fillAll (Colour (0xff0b0a11)); } } back;   // sul fondo vero della barra
            StatusPills p;
            back.setSize (420, 30);
            back.addAndMakeVisible (p);
            p.setSize (420, 30);
            p.set ({ { "CPU " + String (cpu * 100.0f, 1) + "%", col, cpu }, { cpu > 0.5f ? "Latenza 42.0 ms" : "Latenza 12.3 ms", cpu > 0.5f ? Palette::fireYellow : Colours::transparentBlack }, { "L/R identici", Colours::transparentBlack } });
            for (int k = 0; k < 80; ++k) p.animate (1.0f);
            save (back, dir.getChildFile (name));
        }
        const auto undo = tracks.size();
        while (! tracks.empty()) mc.removeTrackImmediately (tracks.back().get());
        mc.refreshMetersNow();
        save (sc, dir.getChildFile ("vuoto_1500.png"));
        sc.setSize (800, 500);
        mc.refreshMetersNow();
        save (sc, dir.getChildFile ("vuoto_800.png"));
        for (size_t k = 0; k < undo; ++k) mc.undoLast();
        sc.setSize (1500, 860);
        mc.refreshMetersNow();
    }

    /** Finestra principale in modalita' anteprima, a varie dimensioni, con livelli finti sui meter. */
    inline void screens (const File& dir)
    {
        dir.createDirectory();
        MainComponent::previewMode = true;
        auto* mc = new MainComponent();
        ScaledContent sc (mc, 760, 520, ScaledContent::Mode::fill);
        float lv[] = { 0.5f, 0.0f, 0.12f };
        auto pump = [&]
        {
            for (int k = 0; k < 8; ++k)
            {
                int i = 0;
                for (auto& t : mc->getEngine().getTracks()) { t->peakL = lv[i % 3]; t->peakR = lv[i % 3] * 0.8f; ++i; }
                mc->getEngine().getMaster().peakL = 0.45f; mc->getEngine().getMaster().peakR = 0.4f;
                mc->refreshMetersNow();
            }
        };
        for (auto [w, h] : { std::pair { 1500, 860 }, std::pair { 1150, 700 }, std::pair { 800, 500 } })
        {
            sc.setSize (w, h);
            pump();
            save (sc, dir.getChildFile ("main_" + String (w) + ".png"));
        }

        // azioni: traccia selezionata (tastiera), un clip sul master, una traccia eliminata con "Annulla" visibile
        sc.setSize (1500, 860);
        auto& tracks = mc->getEngine().getTracks();
        mc->selectTrack (tracks.front().get());
        mc->markDirty();
        mc->getEngine().getMaster().peakL = 1.2f;
        mc->refreshMetersNow();
        mc->removeTrackImmediately (tracks.back().get());
        pump();
        save (sc, dir.getChildFile ("main_azioni.png"));
        mc->undoLast();
        pump();
        save (sc, dir.getChildFile ("main_annullato.png"));

        // annulla / ripeti a piu' livelli
        {
            String log;
            auto& t = *tracks.front();
            const float g0 = t.gainDb;
            const size_t n0 = tracks.size();
            t.gainDb = -6.0f; mc->recordValue (t, 0, g0, -6.0f);
            t.gainDb = -9.0f; mc->recordValue (t, 0, -6.0f, -9.0f);   // stesso trascinamento: un solo passo
            t.mute = true;    mc->recordValue (t, 2, 0.0f, 1.0f);
            mc->removeTrackImmediately (tracks.back().get());
            log << "dopo 3 azioni: tracce " << (int) tracks.size() << " (prima " << (int) n0 << "), volume " << t.gainDb << ", mute " << (int) t.mute.load() << "\n";
            mc->undoLast();
            log << "annulla 1 (eliminazione): tracce " << (int) tracks.size() << "\n";
            mc->undoLast();
            log << "annulla 2 (mute): mute " << (int) tracks.front()->mute.load() << "\n";
            mc->undoLast();
            log << "annulla 3 (volume, trascinamento unico): volume " << tracks.front()->gainDb.load() << " (iniziale " << g0 << ")\n";
            mc->redoLast();
            log << "ripeti 1: volume " << tracks.front()->gainDb.load() << "\n";
            mc->redoLast();
            log << "ripeti 2: mute " << (int) tracks.front()->mute.load() << "\n";
            mc->redoLast();
            log << "ripeti 3: tracce " << (int) tracks.size() << "\n";
            mc->undoLast();
            log << "annulla di nuovo: tracce " << (int) tracks.size() << "\n";
            dir.getChildFile ("annulla.txt").replaceWithText (log);
        }

        // accensione dalla finestra di un effetto: stesso bypass e stesso annulla della finestra principale
        {
            String log;
            auto& t = *tracks.front();
            for (auto& s : t.plugins)
            {
                if (dynamic_cast<AuditionFx::EffectBase*> (s->instance.get()) == nullptr) continue;
                mc->openPluginWindow (*s, t.name);
                auto* fe = dynamic_cast<AuditionFx::EditorBase*> (s->instance->getActiveEditor());
                if (fe == nullptr) { log << "ERRORE: finestra non aperta\n"; break; }
                const bool start = s->bypassed.load();
                auto state = [&] { return String (s->bypassed.load() ? "spento" : "acceso"); };
                log << s->description.name << ": " << state();
                fe->powerBtn.onClick(); const bool toggled = s->bypassed.load() != start;  log << ", dalla finestra: " << state();
                mc->undoLast();         const bool undone = s->bypassed.load() == start;   log << ", annulla: " << state();
                mc->redoLast();         const bool redone = s->bypassed.load() != start;   log << ", ripeti: " << state();
                mc->undoLast();
                mc->setLocked (true);
                fe->powerBtn.onClick(); const bool kept = s->bypassed.load() == start;     log << ", col blocco: " << state();
                mc->setLocked (false);
                log << (toggled && undone && redone && kept ? "\nok\n" : "\nERRORE\n");
                if (auto* w = dynamic_cast<DocumentWindow*> (fe->getTopLevelComponent())) w->closeButtonPressed();
                break;
            }
            dir.getChildFile ("accensione.txt").replaceWithText (log);
        }

        // trascinamento degli effetti: riordino nella traccia, spostamento su un'altra traccia, annulla/ripeti
        {
            String log;
            sc.setSize (1500, 860);
            auto pumpMessages = [] { for (int k = 0; k < 200; ++k) if (! juce::detail::dispatchNextMessageOnSystemQueue (true)) break; };
            auto chain = [] (Track& t) { StringArray s; for (auto& p : t.plugins) s.add (p->description.name); return s.joinIntoString (", "); };
            auto buttonsOf = [] (Component* root)
            {
                Array<FxSlotButton*> out;
                std::function<void (Component*)> walk = [&] (Component* c)
                {
                    if (auto* b = dynamic_cast<FxSlotButton*> (c)) if (b->isShowing() || b->getParentComponent() != nullptr) out.add (b);
                    for (auto* ch : c->getChildren()) walk (ch);
                };
                walk (root);
                return out;
            };
            auto findButton = [&] (int rowIndex, const String& name) -> FxSlotButton*
            {
                for (auto* b : buttonsOf (mc->rowForIndex (rowIndex))) if (b->getButtonText().startsWith (name)) return b;
                return nullptr;
            };
            auto centre = [] (Component& c, float fy = 0.5f) { return c.localPointToGlobal (Point<int> (c.getWidth() / 2, roundToInt ((float) c.getHeight() * fy))); };
            auto& tr = mc->getEngine().getTracks();
            log << "prima: Voce [" << chain (*tr[0]) << "], Synth [" << chain (*tr[2]) << "]\n";

            // 1) Limitatore in cima alla catena della Voce
            if (auto* lim = findButton (0, "Limitatore"))
            {
                auto* first = buttonsOf (mc->rowForIndex (0)).getFirst();
                const auto p0 = centre (*lim), p1 = centre (*first, 0.15f);
                lim->onDragStart (p0); lim->onDragMove (p1); lim->onDragEnd (p1);
                pumpMessages();
                log << "riordino: Voce [" << chain (*tr[0]) << "]\n";
            }
            else log << "riordino: pulsante non trovato\n";

            // 2) Compressore dalla Voce alla Synth (catena vuota: in fondo)
            if (auto* comp = findButton (0, "Compressore"))
            {
                auto* synthRow = mc->rowForIndex (2);
                const auto p0 = centre (*comp), p1 = centre (*synthRow, 0.25f);
                comp->onDragStart (p0); comp->onDragMove (p1);
                pump();
                save (sc, dir.getChildFile ("main_trascinamento.png"));
                comp->onDragEnd (p1);
                pumpMessages();
                log << "spostamento: Voce [" << chain (*tr[0]) << "], Synth [" << chain (*tr[2]) << "]\n";
            }
            else log << "spostamento: pulsante non trovato\n";

            mc->undoLast();
            log << "annulla: Voce [" << chain (*tr[0]) << "], Synth [" << chain (*tr[2]) << "]\n";
            mc->redoLast();
            log << "ripeti: Voce [" << chain (*tr[0]) << "], Synth [" << chain (*tr[2]) << "]\n";
            mc->undoLast(); mc->undoLast();
            log << "annulla tutto: Voce [" << chain (*tr[0]) << "], Synth [" << chain (*tr[2]) << "]\n";

            // 3) bloccato: niente trascinamento
            mc->setLocked (true);
            if (auto* b = findButton (0, "Limitatore"))
            {
                const auto p0 = centre (*b), p1 = centre (*mc->rowForIndex (2), 0.25f);
                b->onDragStart (p0); b->onDragMove (p1); b->onDragEnd (p1);
                pumpMessages();
            }
            log << "bloccato: Voce [" << chain (*tr[0]) << "], Synth [" << chain (*tr[2]) << "]\n";
            mc->setLocked (false);
            pumpMessages();
            dir.getChildFile ("trascinamento.txt").replaceWithText (log);
        }

        // costo dell'interfaccia: un giro del timer (60 al secondo) e un ridisegno completo a 1500x860
        {
            sc.setSize (1500, 860);
            Image img (Image::ARGB, 1500, 860, true);
            const int frames = 120;
            double timerSecs = 0, paintSecs = 0, meterSecs = 0;
            Random rnd (2);
            for (int f = 0; f < frames; ++f)
            {
                for (auto& t : mc->getEngine().getTracks()) { t->peakL = rnd.nextFloat() * 0.8f; t->peakR = rnd.nextFloat() * 0.8f; }
                auto t0 = Time::getHighResolutionTicks();
                mc->refreshMetersNow();
                timerSecs += Time::highResolutionTicksToSeconds (Time::getHighResolutionTicks() - t0);
                t0 = Time::getHighResolutionTicks();
                { Graphics g (img); sc.paintEntireComponent (g, true); }
                paintSecs += Time::highResolutionTicksToSeconds (Time::getHighResolutionTicks() - t0);
                if (auto* row = dynamic_cast<Component*> (mc->rowForIndex (0)))
                {
                    t0 = Time::getHighResolutionTicks();
                    Image part (Image::ARGB, jmax (1, row->getWidth()), jmax (1, row->getHeight()), true);
                    { Graphics g (part); row->paintEntireComponent (g, true); }
                    meterSecs += Time::highResolutionTicksToSeconds (Time::getHighResolutionTicks() - t0);
                }
            }
            // un meter da solo (quello che si ridisegna 60 volte al secondo)
            // minimo su 10 serie: toglie il rumore degli altri programmi
            double dbBest = 1.0e9;
            {
                DbMeter d; d.setSize (260, 26);
                Image part (Image::RGB, 260, 26, true);
                Graphics g (part);
                for (int series = 0; series < 10; ++series)
                {
                    const auto t0 = Time::getHighResolutionTicks();
                    for (int f = 0; f < 300; ++f)
                    {
                        d.setLevels (rnd.nextFloat(), rnd.nextFloat(), 0.05f, 0.04f);
                        d.paintEntireComponent (g, true);
                    }
                    dbBest = jmin (dbBest, Time::highResolutionTicksToSeconds (Time::getHighResolutionTicks() - t0) / 300.0);
                }
            }
            double vBest = 1.0e9;
            {
                DbMeter d; d.setVertical (true); d.setSize (80, 260);
                Image part (Image::RGB, 80, 260, true);
                Graphics g (part);
                for (int series = 0; series < 10; ++series)
                {
                    const auto t0 = Time::getHighResolutionTicks();
                    for (int f = 0; f < 300; ++f)
                    {
                        d.setLevels (rnd.nextFloat(), rnd.nextFloat(), 0.05f, 0.04f);
                        d.paintEntireComponent (g, true);
                    }
                    vBest = jmin (vBest, Time::highResolutionTicksToSeconds (Time::getHighResolutionTicks() - t0) / 300.0);
                }
            }
            String log;
            log << "ridisegno di un meter (260x26): " << String (dbBest * 1000.0, 4) << " ms\n";
            log << "ridisegno di un meter verticale (80x260): " << String (vBest * 1000.0, 4) << " ms\n";
            log << "giro del timer: " << String (timerSecs / frames * 1000.0, 3) << " ms\n"
                << "ridisegno completo 1500x860: " << String (paintSecs / frames * 1000.0, 2) << " ms\n"
                << "ridisegno completo di una colonna (solo hover/selezione; durante l'audio si ridisegna solo il meter): " << String (meterSecs / frames * 1000.0, 3) << " ms\n";
            dir.getChildFile ("prestazioni.txt").replaceWithText (log);
        }

        liveScreens (sc, *mc, dir);

        // avvio progressivo: riapertura della sessione con i plugin caricati uno alla volta
        dir.getChildFile ("avvio.txt").replaceWithText (mc->testProgressiveLoad (dir.getChildFile ("prova.bmlive")));

        // modalita' "Blocca"
        mc->setLocked (true);
        pump();
        save (sc, dir.getChildFile ("main_bloccato.png"));
        mc->setLocked (false);
        mc->setNarrowStrips (true);
        pump();
        save (sc, dir.getChildFile ("main_strette.png"));
        mc->setNarrowStrips (false);
        pump();
        mc->setLocked (false);
    }

    inline String run (const File& dir, const File& ref)
    {
        // stesso aspetto del programma (nel programma lo installa MainComponent)
        StudioLookAndFeel lnf;
        LookAndFeel::setDefaultLookAndFeel (&lnf);
        struct Reset { ~Reset() { LookAndFeel::setDefaultLookAndFeel (nullptr); } } reset;
        dir.createDirectory();
        StringArray names;

        for (auto [l, r, name] : { std::tuple { 0.02f, 0.05f, "meter_basso" }, std::tuple { 0.3f, 0.7f, "meter_medio" }, std::tuple { 1.2f, 0.9f, "meter_clip" } })
        {
            LevelMeter m; m.setSize (14, 100);
            for (int k = 0; k < 3; ++k) m.setLevels (l, r);
            save (m, dir.getChildFile (String (name) + "_level.png")); names.add (String (name) + "_level.png");
            DbMeter d; d.setSize (200, 26);
            for (int k = 0; k < 3; ++k) d.setLevels (l, r);
            save (d, dir.getChildFile (String (name) + "_db.png")); names.add (String (name) + "_db.png");
        }

        for (int k = 0; k < (int) AuditionFx::infos().size(); ++k)
        {
            auto inst = AuditionFx::create (AuditionFx::describe (AuditionFx::infos()[(size_t) k]));
            inst->setRateAndBufferSizeDetails (48000.0, 256);
            inst->prepareToPlay (48000.0, 256);
            if (auto* a = dynamic_cast<AuditionFx::ApoEQ*> (inst.get()))
                a->setConfig ("Preamp: -4 dB\nGraphicEQ: 20 -3; 60 2; 200 -1; 1000 0; 3000 3; 8000 -2; 16000 1\nFilter: ON PK Fc 2500 Hz Gain 2 dB Q 1.4\n");
            if (auto* eq = dynamic_cast<AuditionFx::ParametricEQ*> (inst.get()))
            {
                *eq->bOn[0] = true; eq->bGain[0]->setValueNotifyingHost (eq->bGain[0]->convertTo0to1 (6.0f));
                *eq->hpOn = true;
            }
            std::unique_ptr<AudioProcessorEditor> ed (inst->createEditorAndMakeActive());
            if (ed == nullptr) continue;
            const auto name = "fx" + String (k) + ".png";
            save (*ed, dir.getChildFile (name)); names.add (name);
            inst->editorBeingDeleted (ed.get());
        }

        dir.getChildFile ("comandi.txt").replaceWithText (EffectWindowTest::run (dir, [] (Component& c, const File& f) { save (c, f); }));

        String log;
        for (auto& n : names)
            log << n << ": " << (ref.isDirectory() ? compare (dir.getChildFile (n), ref.getChildFile (n)) : String ("salvato")) << "\n";
        return log;
    }
}
