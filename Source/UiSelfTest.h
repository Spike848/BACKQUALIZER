#pragma once

#include "MainComponent.h"

/** Autotest grafico senza scheda audio: disegna meter ed editor degli effetti integrati in PNG.
    Con una cartella di riferimento confronta le immagini pixel per pixel.
    Uso: BACKQUALIZER.exe --test-ui "cartella" ["cartella di riferimento"] */
namespace juce::detail { bool dispatchNextMessageOnSystemQueue (bool returnIfNoPendingMessages); }   // JUCE: un messaggio in coda (solo test)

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

        String log;
        for (auto& n : names)
            log << n << ": " << (ref.isDirectory() ? compare (dir.getChildFile (n), ref.getChildFile (n)) : String ("salvato")) << "\n";
        return log;
    }
}
