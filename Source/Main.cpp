#include <JuceHeader.h>
bool captureWindowToPng (void* nativeHandle, const juce::File& png, bool withFrame = false);   // in fondo al file (serve windows.h)
#if JUCE_WINDOWS
 extern "C" __declspec(dllimport) long __stdcall SetCurrentProcessExplicitAppUserModelID (const wchar_t*);
 #pragma comment(lib, "shell32.lib")
#endif
#include "MainComponent.h"
#include "PresetIO.h"
#include "Autostart.h"
#include "DspSelfTest.h"
#include "UiSelfTest.h"
#include "StartupTest.h"
#include "PluginProbe.h"
#include "DialogsTest.h"
#include "InteractionTest.h"
#include "StripTest.h"
#include "BackgroundTest.h"

class BackqualizerApp : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override    { return "BACKQUALIZER"; }
    const juce::String getApplicationVersion() override { return JUCE_APPLICATION_VERSION_STRING; }
    // le modalita' di test e gli screenshot girano anche con il programma gia' aperto
    bool moreThanOneInstanceAllowed() override
    {
        const auto cl = getCommandLineParameters().trimStart();
        return cl.startsWith ("--test-") || cl.startsWith ("--snapshot");
    }

    void initialise (const juce::String& commandLine) override
    {
        auto args = juce::StringArray::fromTokens (commandLine, true);
        if (args[0] == "--snapshot")
        {
            juce::File dir (args[1].unquoted());
            MainComponent::previewMode = true;   // niente scheda audio ne' sessione vera: si fotografa il progetto dimostrativo
            auto* mc = new MainComponent();
            snapHolder = std::make_unique<ScaledContent> (mc, 1380, 560, ScaledContent::Mode::fill);
            juce::Timer::callAfterDelay (1500, [this, dir]
            {
                auto shot = [] (juce::Component& c, int w, int h, const juce::File& f)
                {
                    c.setSize (w, h);
                    auto img = c.createComponentSnapshot (c.getLocalBounds(), true, 1.0f);
                    f.deleteFile();
                    juce::FileOutputStream os (f);
                    juce::PNGImageFormat().writeImageToStream (img, os);
                };
                shot (*snapHolder, 1500, 860, dir.getChildFile ("main_1500.png"));
                shot (*snapHolder, 1000, 600, dir.getChildFile ("main_1000.png"));
                shot (*snapHolder, 700, 420, dir.getChildFile ("main_700.png"));
                snapHolder->setZoom (1.25f);
                shot (*snapHolder, 1500, 860, dir.getChildFile ("main_zoom125.png"));
                snapHolder->setZoom (1.0f);

                for (int k = 0; k < 5; ++k)
                {
                    auto inst = AuditionFx::create (AuditionFx::describe (AuditionFx::infos()[(size_t) k]));
                    inst->prepareToPlay (48000.0, 256);
                    auto* ed = inst->createEditorAndMakeActive();
                    inst->editorBeingDeleted (ed);   // l'editor sara' distrutto dal contenitore
                    const int w = ed->getWidth(), h = ed->getHeight();
                    {
                        ScaledContent sc (ed, w, h, ScaledContent::Mode::fit);
                        shot (sc, w, h, dir.getChildFile ("fx" + juce::String (k) + "_100.png"));
                        shot (sc, w * 6 / 10, h * 6 / 10, dir.getChildFile ("fx" + juce::String (k) + "_60.png"));
                    }
                }
                for (int sz : { 16, 20, 24, 32 })
                {
                    auto ti = makeIconImage (juce::ImageCache::getFromMemory (BinaryData::tray_png, BinaryData::tray_pngSize), sz);
                    auto big = ti.rescaled (sz * 8, sz * 8, juce::Graphics::lowResamplingQuality);   // ingrandita per controllo
                    juce::File f = dir.getChildFile ("tray_" + juce::String (sz) + ".png");
                    f.deleteFile();
                    juce::FileOutputStream os (f);
                    juce::PNGImageFormat().writeImageToStream (big, os);
                }
                snapHolder.reset();
                quit();
            });
            return;
        }
        // le prove che muovono comandi e fanno foto contano come finestra in uso; le misure in secondo piano decidono da sole
        if (args[0].startsWith ("--test-") && args[0] != "--test-background") { bqTestActivity = true; bqTestActiveWindow = (void*) -1; }
        if (args[0] == "--test-devices")
        {
            juce::AudioDeviceManager dm;
            juce::String log;
            for (auto* t : dm.getAvailableDeviceTypes())
            {
                t->scanForDevices();
                log << "== " << t->getTypeName() << "\n";
                for (int io = 0; io < 2; ++io)
                    for (auto& n : t->getDeviceNames (io == 0))
                    {
                        log << (io == 0 ? "  IN  " : "  OUT ") << n;
                        if (n.containsIgnoreCase ("CABLE") && t->getTypeName() != "ASIO")
                        {
                            std::unique_ptr<juce::AudioIODevice> d (t->createDevice (io == 0 ? juce::String() : n, io == 0 ? n : juce::String()));
                            if (d != nullptr)
                            {
                                juce::BigInteger ch; ch.setRange (0, 2, true);
                                auto err = d->open (io == 0 ? ch : juce::BigInteger(), io == 0 ? juce::BigInteger() : ch, 48000.0, 128);
                                log << "   [open 48k: " << (err.isEmpty() ? "OK" : err) << ", sr " << d->getCurrentSampleRate() << ", buf " << d->getCurrentBufferSizeSamples() << "]";
                                d->close();
                            }
                        }
                        log << "\n";
                    }
            }
            juce::File (args[1].unquoted()).replaceWithText (log);
            quit();
            return;
        }
        if (args[0] == "--test-apo")
        {
            runApoTest (juce::File (args[1].unquoted()), juce::File (args[2].unquoted()));
            quit();
            return;
        }
        if (args[0] == "--test-sesx")
        {
            runSesxTest (juce::File (args[1].unquoted()), juce::File (args[2].unquoted()), juce::File (args[3].unquoted()));
            quit();
            return;
        }
        if (args[0] == "--test-plugin" && args.size() > 3)
        {
            PluginProbe::sweepTiming = args.size() > 6 && args[6] == "tempi";
            PluginProbe::overrides = args.size() > 5 && args[4] == "dinamica" ? args[5].unquoted() : juce::String();
            juce::File (args[3].unquoted()).replaceWithText (PluginProbe::run (juce::File (args[1].unquoted()), args[2].unquoted(), args.size() > 4 && args[4] == "dettagli", args.size() > 4 && args[4] == "confronta", args.size() > 5 && (args[4] == "voce" || args[4] == "voce-dinamica" || args[4] == "voce-uscita" || args[4] == "voce-stereo" || args[4] == "intonazione" || args[4] == "restauro") ? juce::File (args[5].unquoted()) : juce::File(), args.size() > 4 && args[4] == "bande" ? 1 : args.size() > 4 && args[4] == "mappa" ? 2 : args.size() > 4 && args[4] == "mappa-nostro" ? 3 : args.size() > 4 && args[4] == "impulso" ? 4 : args.size() > 4 && args[4] == "dinamica" ? 5 : args.size() > 4 && args[4] == "curve" ? 6 : args.size() > 4 && args[4] == "voce-dinamica" ? 7 : args.size() > 4 && args[4] == "voce-uscita" ? 9 : args.size() > 4 && args[4] == "voce-stereo" ? 10 : args.size() > 4 && args[4] == "intonazione" ? 11 : args.size() > 4 && args[4] == "restauro" ? 12 : 0));
            quit();
            return;
        }
        if (args[0] == "--test-startup")
        {
            juce::File (args[2].unquoted()).replaceWithText (StartupTest::run (juce::File (args[1].unquoted())));
            quit();
            return;
        }
        if (args[0] == "--test-screens")
        {
            UiSelfTest::screens (juce::File (args[1].unquoted()));
            quit();
            return;
        }
        if (args[0] == "--test-dialogs" && args.size() >= 2)
        {
            DialogsTest::run (juce::File (args[1].unquoted()));
            quit();
            return;
        }
        if (args[0] == "--test-interaction" && args.size() >= 2)   // mouse e tastiera sintetici su tutti i comandi: vedi InteractionTest.h
        {
            InteractionTest::run (juce::File (args[1].unquoted()), args.size() > 2 ? args[2].unquoted() : juce::String());
            quit();
            return;
        }
        if (args[0] == "--test-strips" && args.size() >= 2)
        {
            StripTest::run (juce::File (args[1].unquoted()));
            quit();
            return;
        }
        if (args[0] == "--test-ui")
        {
            const juce::File dir (args[1].unquoted());
            const auto log = UiSelfTest::run (dir, args.size() > 2 ? juce::File (args[2].unquoted()) : juce::File());
            dir.getChildFile ("risultato.txt").replaceWithText (log);
            quit();
            return;
        }
        if (args[0] == "--test-dsp")
        {
            const auto log = DspSelfTest::run();
            juce::File (args[1].unquoted()).replaceWithText (log);
            // codice d'uscita 1 se un controllo con soglia e' fallito (righe segnate "<--" o protezione crash non scattata)
            setApplicationReturnValue (log.contains ("<--") || log.contains ("NON rilevato") ? 1 : 0);
            quit();
            return;
        }
        if (args[0] == "--test-fx-audit" && args.size() >= 2)
        {
            juce::File (args[1].unquoted()).replaceWithText (DspSelfTest::fxAudit (args.size() > 2 ? args[2].unquoted() : juce::String()));
            quit();
            return;
        }
        if (args[0] == "--test-background" && args.size() >= 2)   // CPU e GPU nei vari stati della finestra: vedi BackgroundTest.h
        {
            MainComponent::previewMode = MainComponent::benchLive = true;
            mainWindow = std::make_unique<MainWindow> (false);
            bqTestNoActivate (mainWindow->getWindowHandle());
            mainWindow->setVisible (true);
            auto* mc = dynamic_cast<MainComponent*> (dynamic_cast<ScaledContent*> (mainWindow->getContentComponent())->getContent());
            background = std::make_unique<BackgroundTest> (*mainWindow, *mc, juce::File (args[1].unquoted()), args.size() > 2 ? args[2].unquoted() : juce::String(),
                                                           [this] { background = nullptr; mainWindow = nullptr; quit(); });
            background->onState = [] (void* front) { bqTestActivity = true; bqTestActiveWindow = front; };   // se ne accorge da sola: si misura anche quanto ci mette
            return;
        }
        if (args[0] == "--test-ui-live" && args.size() >= 3)
        {
            // finestra di un effetto integrato con audio simulato: misura i fotogrammi al secondo delle animazioni
            uiLiveTest (args[1].getIntValue(), juce::File (args[2].unquoted()), args.size() > 3 ? juce::File (args[3].unquoted()) : juce::File());
            return;
        }
        if (args[0] == "--test-fx-window" && args.size() >= 3)
        {
            // apre un effetto integrato nella stessa finestra dell'app (PluginWindow) e la fotografa
            fxSlot = std::make_unique<PluginSlot>();
            fxSlot->instance = AuditionFx::create (AuditionFx::describe (AuditionFx::infos()[(size_t) args[1].getIntValue()]));
            fxSlot->description = AuditionFx::describe (AuditionFx::infos()[(size_t) args[1].getIntValue()]);
            fxSlot->instance->setRateAndBufferSizeDetails (48000.0, 480);
            fxSlot->instance->prepareToPlay (48000.0, 480);
            fxWin = std::make_unique<PluginWindow> (*fxSlot, "prova", [] (PluginWindow*) {});
            const juce::File png (args[2].unquoted());
            juce::Timer::callAfterDelay (800, [this]
            {
                // chiusa e riaperta: la seconda apertura deve essere identica alla prima
                const juce::File lg (juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("bq-fxwin.txt"));
                lg.replaceWithText ("chiudo\n");
                fxWin = nullptr;
                lg.appendText ("chiusa, attivo=" + juce::String (fxSlot->instance->getActiveEditor() != nullptr ? "si" : "no") + "\n");
                auto* e2 = fxSlot->instance->createEditorAndMakeActive();
                lg.appendText ("createEditor=" + juce::String (e2 != nullptr ? "ok" : "null") + "\n");
                delete e2;
                lg.appendText ("cancellato\n");
                fxWin = std::make_unique<PluginWindow> (*fxSlot, "prova", [] (PluginWindow*) {});
                lg.appendText ("riaperta\n");
            });
            juce::Timer::callAfterDelay (2500, [this, png]
            {
                if (auto* peer = fxWin->getPeer()) captureWindowToPng (peer->getNativeHandle(), png);
                juce::File (png.getFullPathName() + ".txt").replaceWithText (juce::String (fxWin->getContentComponent()->getWidth()) + "x" + juce::String (fxWin->getContentComponent()->getHeight())
                    + " generico=" + (dynamic_cast<juce::GenericAudioProcessorEditor*> (fxSlot->instance->getActiveEditor()) != nullptr ? "si" : "no"));
                fxWin = nullptr; fxSlot = nullptr;
                quit();
            });
            return;
        }
        if (args[0] == "--test-render" && args.size() >= 4)
        {
            // passa un file float32 stereo interlacciato (48 kHz) in un plugin ("file:percorso" o "interno:guid") e salva l'uscita
            setApplicationReturnValue (renderThrough (args[1].unquoted(), juce::File (args[2].unquoted()), juce::File (args[3].unquoted())) ? 0 : 1);
            quit();
            return;
        }
        if (args[0] == "--test-window" && args.size() >= 2)
        {
            // finestra principale vera (progetto dimostrativo, niente audio): barra del titolo, massimizza e ripristina
            MainComponent::previewMode = true;
            mainWindow = std::make_unique<MainWindow> (true);
            const juce::File dir (args[1].unquoted());
            juce::Timer::callAfterDelay (1500, [this, dir]
            {
                juce::String log;
                if (auto* peer = mainWindow->getPeer()) captureWindowToPng (peer->getNativeHandle(), dir.getChildFile ("finestra.png"));
                log << "normale: " << mainWindow->getBounds().toString() << "\n";
                log << "pulsante massimizza: " << (mainWindow->getMaximiseButton() != nullptr ? "si" : "no") << "\n";
                mainWindow->maximiseButtonPressed();   // come il pulsante (attivo solo con la finestra in primo piano)
                juce::Timer::callAfterDelay (1200, [this, dir, log]() mutable
                {
                    const auto* d = juce::Desktop::getInstance().getDisplays().getDisplayForRect (mainWindow->getBounds());
                    log << "massimizzata: " << mainWindow->getBounds().toString() << "  area utile schermo: " << (d != nullptr ? d->userBounds.toNearestInt().toString() : juce::String ("?"))
                        << "  massimizzata=" << (int) mainWindow->isMaximisedLike() << "\n";
                    if (auto* peer = mainWindow->getPeer()) captureWindowToPng (peer->getNativeHandle(), dir.getChildFile ("massimizzata.png"));
                    mainWindow->maximiseButtonPressed();
                    juce::Timer::callAfterDelay (1000, [this, dir, log]() mutable
                    {
                        log << "ripristinata: " << mainWindow->getBounds().toString() << "\n";
                        dir.getChildFile ("finestra.txt").replaceWithText (log);
                        mainWindow = nullptr;
                        quit();
                    });
                });
            });
            return;
        }
        if (args[0] == "--test-chain-preset" && args.size() >= 4)
        {
            chainPreset (juce::File (args[1].unquoted()), args[2].unquoted(), juce::File (args[3].unquoted()));
            return;
        }
        if (args[0] == "--test-plugin-params" && args.size() >= 3)
        {
            // elenco dei parametri di un plugin esterno (nome, valori di esempio come testo)
            pluginParams (args[1].unquoted(), juce::File (args[2].unquoted()));
            return;
        }
        if (args[0] == "--test-plugin-window" && args.size() >= 3)
        {
            // finestra di un plugin esterno (VST3/VST2) fotografata in un PNG: per studiare le interfacce
            pluginWindowShot (args[1].unquoted(), juce::File (args[2].unquoted()));
            return;
        }
        if (args[0] == "--test-plugin")
        {
            runPluginTest (args[1].unquoted(), juce::File (args[2].unquoted()));
            return;
        }
       #if JUCE_WINDOWS
        // identità propria nella barra delle applicazioni (evita icone vecchie in cache di Windows)
        SetCurrentProcessExplicitAppUserModelID (L"BACKQUALIZER.App");
       #endif
        Autostart::refreshPath();
        // avviato da Windows con "--tray": resta nascosto nella tray, l'audio parte comunque
        mainWindow = std::make_unique<MainWindow> (! commandLine.contains ("--tray"));
        trayIcon = std::make_unique<TrayIcon> (*mainWindow);
        mainWindow->onHiddenToTray = [this]
        {
            if (trayIcon != nullptr && ! bubbleShown)
            {
                bubbleShown = true;
                trayIcon->showInfoBubble ("BACKQUALIZER", "Continua a funzionare in background. Clicca l'icona per riaprire, tasto destro -> Esci per chiudere.");
            }
        };
    }

    //==============================================================================
    /** Prepara un'icona nitida alla dimensione esatta in pixel: ritaglia i bordi trasparenti
        e rimpicciolisce a passi di metà (molto più definito di un unico ridimensionamento). */
    static juce::Image makeIconImage (const juce::Image& source, int size)
    {
        auto src = source.convertedToFormat (juce::Image::ARGB);
        int x0 = src.getWidth(), y0 = src.getHeight(), x1 = -1, y1 = -1;
        {
            juce::Image::BitmapData bd (src, juce::Image::BitmapData::readOnly);
            for (int y = 0; y < src.getHeight(); ++y)
                for (int x = 0; x < src.getWidth(); ++x)
                    if (bd.getPixelColour (x, y).getAlpha() > 12)
                    { x0 = juce::jmin (x0, x); y0 = juce::jmin (y0, y); x1 = juce::jmax (x1, x); y1 = juce::jmax (y1, y); }
        }
        if (x1 >= x0 && y1 >= y0)
            src = src.getClippedImage ({ x0, y0, x1 - x0 + 1, y1 - y0 + 1 }).createCopy();

        while (juce::jmax (src.getWidth(), src.getHeight()) > size * 2)
            src = src.rescaled (juce::jmax (1, src.getWidth() / 2), juce::jmax (1, src.getHeight() / 2), juce::Graphics::highResamplingQuality);

        juce::Image out (juce::Image::ARGB, size, size, true);
        {
            juce::Graphics g (out);   // il contesto va chiuso prima di leggere i pixel
            g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
            const float s = (float) size / (float) juce::jmax (src.getWidth(), src.getHeight());
            const float w = src.getWidth() * s, h = src.getHeight() * s;
            g.drawImage (src, juce::Rectangle<float> ((size - w) * 0.5f, (size - h) * 0.5f, w, h));
        }

        if (size <= 40)
        {
            // piccole dimensioni: più contrasto + contorno luminoso, così si stacca dalla barra scura o chiara
            juce::Image res (juce::Image::ARGB, size, size, true);
            juce::Image::BitmapData in (out, juce::Image::BitmapData::readOnly);
            juce::Image::BitmapData o (res, juce::Image::BitmapData::writeOnly);
            for (int y = 0; y < size; ++y)
                for (int x = 0; x < size; ++x)
                {
                    auto c = in.getPixelColour (x, y);
                    // nitidezza (unsharp) sui colori
                    float r = 0, gg = 0, b = 0; int n = 0;
                    for (int dy = -1; dy <= 1; ++dy)
                        for (int dx = -1; dx <= 1; ++dx)
                            if (juce::isPositiveAndBelow (x + dx, size) && juce::isPositiveAndBelow (y + dy, size))
                            { auto q = in.getPixelColour (x + dx, y + dy); r += q.getFloatRed(); gg += q.getFloatGreen(); b += q.getFloatBlue(); ++n; }
                    const float k = 0.35f;
                    auto sharp = juce::Colour::fromFloatRGBA (juce::jlimit (0.0f, 1.0f, c.getFloatRed()   + k * (c.getFloatRed()   - r / n)),
                                                              juce::jlimit (0.0f, 1.0f, c.getFloatGreen() + k * (c.getFloatGreen() - gg / n)),
                                                              juce::jlimit (0.0f, 1.0f, c.getFloatBlue()  + k * (c.getFloatBlue()  - b / n)),
                                                              c.getFloatAlpha());
                    o.setPixelColour (x, y, sharp);   // il disegno ha già il suo contorno: solo nitidezza
                }
            return res;
        }
        return out;
    }

    /** Icona nella barra delle applicazioni (vicino all'orologio). */
    class TrayIcon : public juce::SystemTrayIconComponent
    {
    public:
        explicit TrayIcon (juce::DocumentWindow& w) : window (w)
        {
            const auto scale = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay() != nullptr
                             ? juce::Desktop::getInstance().getDisplays().getPrimaryDisplay()->scale : 1.0;
            auto img = makeIconImage (juce::ImageCache::getFromMemory (BinaryData::tray_png, BinaryData::tray_pngSize),
                                      juce::roundToInt (16.0 * scale));
            setIconImage (img, img);
            setIconTooltip ("BACKQUALIZER");
            bqParkWindow (getWindowHandle());   // la finestra di servizio dell'icona non deve seguire i quadri dello schermo
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            if (! e.mods.isPopupMenu()) { toggle(); return; }

            juce::Process::makeForegroundProcess();
            juce::PopupMenu m;
            m.addItem (1, window.isVisible() && ! window.isMinimised() ? "Nascondi finestra" : "Mostra finestra");
            m.addSeparator();
            m.addItem (3, "Avvia con Windows (nella tray)", true, Autostart::isEnabled());
            m.addSeparator();
            m.addItem (2, "Esci (ferma l'audio)");
            m.showMenuAsync (juce::PopupMenu::Options(), [this] (int r)
            {
                if (r == 1) toggle();
                if (r == 2) juce::JUCEApplication::getInstance()->systemRequestedQuit();
                if (r == 3 && ! Autostart::setEnabled (! Autostart::isEnabled()))
                    juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Avvio con Windows",
                                                            "Impossibile modificare l'avvio automatico (registro di Windows non scrivibile).");
            });
        }

    private:
        void toggle()
        {
            if (window.isVisible() && ! window.isMinimised())
            {
                window.setVisible (false);
            }
            else
            {
                window.setVisible (true);
                DarkTitleBar::apply (window);
                window.setMinimised (false);
                if (auto* peer = window.getPeer())
                    peer->setIcon (juce::ImageCache::getFromMemory (BinaryData::logo_png, BinaryData::logo_pngSize));
                window.toFront (true);
            }
        }

        juce::DocumentWindow& window;
    };

    static void runApoTest (const juce::File& cfg, const juce::File& logFile)
    {
        juce::String log;
        auto desc = builtinFxDescription (AuditionFx::Kind::apoEQ);
        auto inst = AuditionFx::create (desc);
        auto* apo = dynamic_cast<AuditionFx::ApoEQ*> (inst.get());
        if (apo == nullptr)
        {
            logFile.replaceWithText ("Equalizer APO non disponibile\n");
            return;
        }
        inst->prepareToPlay (48000.0, 256);
        auto w = apo->importFile (cfg);
        log << "Filtri: " << apo->getProgram()->numFilters << "  avvisi: " << w.joinIntoString (" | ") << "\n";
        for (double f : { 50.0, 100.0, 1000.0, 3000.0, 10000.0 })
        {
            inst->prepareToPlay (48000.0, 256);
            juce::Thread::sleep (300);
            juce::AudioBuffer<float> b (2, 256); juce::MidiBuffer m;
            double inE = 0, outE = 0;
            for (int blk = 0; blk < 400; ++blk)
            {
                for (int i = 0; i < 256; ++i)
                {
                    const float v = 0.1f * std::sin ((float) ((blk * 256 + i) * 2.0 * juce::MathConstants<double>::pi * f / 48000.0));
                    b.setSample (0, i, v); b.setSample (1, i, v);
                    if (blk > 200) inE += v * v;
                }
                inst->processBlock (b, m);
                if (blk > 200) for (int i = 0; i < 256; ++i) outE += b.getSample (0, i) * b.getSample (0, i);
            }
            log << "  " << f << " Hz: " << juce::String (10.0 * std::log10 (outE / inE), 2) << " dB\n";
        }
        logFile.replaceWithText (log);
    }

    /** Autotest Audition: importa la sessione, applica i preset, riesporta e confronta. */
    static void runSesxTest (const juce::File& sesxFile, const juce::File& outSesx, const juce::File& logFile)
    {
        juce::String log;
        juce::AudioPluginFormatManager fm;
        juce::addDefaultFormatsToManager (fm);

        juce::KnownPluginList known;
        juce::PropertiesFile::Options opts;
        opts.applicationName = "BACKQUALIZER"; opts.filenameSuffix = ".settings"; opts.folderName = "BACKQUALIZER";
        juce::PropertiesFile props (opts);
        if (auto xml = props.getXmlValue ("knownPlugins")) known.recreateFromXml (*xml);
        log << "Plugin conosciuti: " << known.getNumTypes() << "\n";

        juce::String err;
        auto tracks = PresetIO::readAuditionSession (sesxFile, err);
        log << "Tracce lette: " << (int) tracks.size() << " " << err << "\n";

        AudioEngine engine (fm);
        engine.prepareForTest (48000.0, 512, 2, 2);
        std::vector<const Track*> list;
        int same_ = 0, diff = 0;
        for (auto& at : tracks)
        {
            Track* t = at.isMaster ? &engine.getMaster() : engine.addTrack (at.name, juce::Colours::red);
            if (! at.isMaster) list.push_back (t);
            t->gainDb = at.gainDb; t->pan = at.pan; t->mute = at.mute;
            log << (at.isMaster ? "MASTER " : "TRACCIA ") << at.name << "  vol " << at.gainDb << " dB, " << (int) at.slots.size() << " slot\n";
            for (auto& w : PresetIO::loadAuditionRack (engine, *t, at, known.getTypes()))
                log << "   avviso: " << w << "\n";
            size_t si = 0;
            for (auto& s : t->plugins)
            {
                // trova lo slot Audition corrispondente (stesso ordine, saltando quelli non caricati)
                while (si < at.slots.size() && ! PresetIO::findPluginForAudition (at.slots[si].componentID, at.slots[si].name, known.getTypes()))
                    ++si;
                if (si >= at.slots.size()) break;
                auto& orig = at.slots[si++];
                auto back = PresetIO::toAuditionChunk (*s->instance);
                const bool eq = back == orig.chunk;
                auto* fxb = dynamic_cast<AuditionFx::EffectBase*> (s->instance.get());
                if (fxb == nullptr) eq ? ++same_ : ++diff;   // gli effetti interni si contano una volta sola, qui sotto
                if (fxb != nullptr)
                {
                    juce::XmlElement c ("component");
                    fxb->writeAudition (c);
                    auto ch = AuditionFx::readChunk (c);
                    auto pa = AuditionFx::readParams (c);
                    auto pb = orig.xml != nullptr ? AuditionFx::readParams (*orig.xml) : std::map<int, double>();
                    double maxd = 0; int worst = -1;
                    for (auto& [k, v] : pb) { const double d = std::abs (v - pa[k]); if (d > maxd) { maxd = d; worst = k; } }
                    const bool same = pb.empty() ? ch == orig.chunk : maxd < 1.0e-5;
                    same ? ++same_ : ++diff;
                    log << "   [CLONE AUDITION] " << s->description.name << (pb.empty() ? "  chunk " : "  parametri ")
                        << (same ? "IDENTICI" : "DIVERSI") << (pb.empty() ? juce::String() : "  (max diff " + juce::String (maxd) + " idx " + juce::String (worst) + ")") << "\n";
                    for (auto* prm : fxb->getParameters())
                        log << "        " << prm->getName (40) << " = " << prm->getCurrentValueAsText() << "\n";

                    // prova audio: sinusoide 1 kHz a -6 dBFS + raffica a 0 dBFS
                    juce::AudioBuffer<float> buf (2, 512);
                    juce::MidiBuffer midi;
                    float inPk = 0, outPk = 0; double outSum = 0; int cnt = 0;
                    for (int blk = 0; blk < 200; ++blk)
                    {
                        for (int i2 = 0; i2 < 512; ++i2)
                        {
                            const int n2 = blk * 512 + i2;
                            const float amp = (n2 / 24000) % 2 == 1 ? 1.0f : 0.5f;
                            const float v = amp * std::sin ((float) n2 * 2.0f * juce::MathConstants<float>::pi * 1000.0f / 48000.0f);
                            buf.setSample (0, i2, v); buf.setSample (1, i2, v);
                            inPk = juce::jmax (inPk, std::abs (v));
                        }
                        s->instance->processBlock (buf, midi);
                        if (blk > 20) { outPk = juce::jmax (outPk, buf.getMagnitude (0, 512)); outSum += buf.getRMSLevel (0, 0, 512); ++cnt; }
                    }
                    log << "        audio: picco in " << juce::Decibels::gainToDecibels (inPk) << " dB -> picco out "
                        << juce::Decibels::gainToDecibels (outPk) << " dB, RMS medio out " << juce::Decibels::gainToDecibels ((float) (outSum / juce::jmax (1, cnt))) << " dB\n";
                    continue;
                }
                int changed = 0, total = 0;
                {
                    juce::String e2;
                    if (auto def = fm.createPluginInstance (s->description, 48000.0, 512, e2))
                    {
                        auto& pa = s->instance->getParameters();
                        auto& pb = def->getParameters();
                        total = juce::jmin (pa.size(), pb.size());
                        for (int k = 0; k < total; ++k)
                            if (std::abs (pa[k]->getValue() - pb[k]->getValue()) > 1.0e-4f) ++changed;
                    }
                }
                log << "   parametri diversi dal default: " << changed << "/" << total << "\n";
                log << "   " << s->description.name << " [" << s->description.pluginFormatName << "]  id export: " << PresetIO::auditionComponentID (*s->instance)
                    << "  (orig " << orig.componentID << ")  chunk " << (int) orig.chunk.getSize() << " -> " << (int) back.getSize()
                    << (orig.chunk.getSize() == 0 ? "  (nessun preset)" : (eq ? "  IDENTICO" : "  diverso")) << "\n";
            }
        }
        {
            log << "CPU (percentuale di un core, tempo reale 48 kHz / 256 campioni):\n";
            double total = 0;
            for (auto& t : engine.getTracks())
                for (auto& s : t->plugins)
                {
                    juce::AudioBuffer<float> buf (juce::jmax (2, s->numChannels), 256); juce::MidiBuffer midi;
                    juce::Random rnd (1);
                    const int blocks = 48000 * 10 / 256;
                    double secs = 0;
                    for (int k = 0; k < blocks; ++k)
                    {
                        for (int c = 0; c < 2; ++c) for (int i = 0; i < 256; ++i) buf.setSample (c, i, (rnd.nextFloat() - 0.5f) * 0.5f);
                        const auto t0 = juce::Time::getHighResolutionTicks();
                        s->instance->processBlock (buf, midi);
                        secs += juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - t0);
                    }
                    const double pct = secs / 10.0 * 100.0;
                    total += pct;
                    log << "   " << s->description.name.paddedRight (' ', 32) << juce::String (pct, 3) << " %\n";
                }
            log << "   TOTALE " << juce::String (total, 2) << " %\n";
        }
        juce::StringArray w;
        const bool ok = PresetIO::writeAuditionSession (outSesx, engine, list, true, w);
        log << "Export sesx: " << (ok ? "OK" : "ERRORE") << "  avvisi: " << w.joinIntoString (" | ") << "\n";
        auto again = PresetIO::readAuditionSession (outSesx, err);
        int slots = 0; for (auto& a : again) slots += (int) a.slots.size();
        log << "Rilettura export: " << (int) again.size() << " tracce, " << slots << " slot\n";
        log << "Preset identici: " << same_ << "  diversi: " << diff << "\n";
        logFile.replaceWithText (log);
    }

    /** Autotest: carica il plugin nel motore, lascia girare il message loop, poi ci fa passare audio. */
    struct TestState
    {
        juce::AudioPluginFormatManager fm;
        std::unique_ptr<AudioEngine> engine;
        PluginSlot* slot = nullptr;
        juce::String log;
        juce::File logFile;
    };
    std::unique_ptr<TestState> test;

    void pluginWindowShot (const juce::String& path, const juce::File& png)
    {
        shotFm = std::make_unique<juce::AudioPluginFormatManager>();
        juce::addDefaultFormatsToManager (*shotFm);
        juce::OwnedArray<juce::PluginDescription> found;
        for (auto* f : shotFm->getFormats())
            if (f->fileMightContainThisPluginType (path))
                f->findAllTypesForFile (found, path);
        juce::String err;
        if (! found.isEmpty()) shotPlugin = shotFm->createPluginInstance (*found[0], 48000.0, 256, err);
        if (shotPlugin == nullptr) { setApplicationReturnValue (1); quit(); return; }
        shotPlugin->prepareToPlay (48000.0, 256);
        auto* ed = shotPlugin->createEditorAndMakeActive();
        if (ed == nullptr) { setApplicationReturnValue (2); quit(); return; }
        shotWin = std::make_unique<juce::DocumentWindow> ("prova", juce::Colours::black, 0);
        shotWin->setUsingNativeTitleBar (true);
        shotWin->setContentNonOwned (ed, true);
        shotWin->setTopLeftPosition (40, 40);
        shotWin->setVisible (true);
        juce::Timer::callAfterDelay (4000, [this, png]
        {
            if (auto* peer = shotWin->getContentComponent()->getPeer())
                captureWindowToPng (peer->getNativeHandle(), png);
            shotWin->clearContentComponent();
            shotWin = nullptr;
            shotPlugin = nullptr;
            quit();
        });
    }
    static bool renderThrough (const juce::String& spec, const juce::File& in, const juce::File& out)
    {
        juce::AudioPluginFormatManager fm;
        juce::addDefaultFormatsToManager (fm);
        std::unique_ptr<juce::AudioPluginInstance> p;
        const double sr = juce::SystemStats::getEnvironmentVariable ("BQ_SR", "48000").getDoubleValue();
        const int bs = juce::SystemStats::getEnvironmentVariable ("BQ_BLOCK", "512").getIntValue();
        juce::MemoryBlock sessionState;
        if (spec.startsWith ("sessione:"))
        {
            // plugin preso da una sessione salvata (BQ_SESSION, sola lettura): descrizione e stato esatti, anche nelle shell Waves
            auto root = juce::XmlDocument::parse (juce::File (juce::SystemStats::getEnvironmentVariable ("BQ_SESSION", "")));
            if (root != nullptr)
                for (auto* t : root->getChildWithTagNameIterator ("TRACK"))
                {
                    // BQ_TRACK: solo la traccia con questo nome (lo stesso effetto puo' stare in piu' tracce)
                    const auto onlyTrack = juce::SystemStats::getEnvironmentVariable ("BQ_TRACK", "");
                    if (onlyTrack.isNotEmpty() && t->getStringAttribute ("name") != onlyTrack) continue;
                    for (auto* sl : t->getChildWithTagNameIterator ("SLOT"))
                        if (auto* d = sl->getChildByName ("PLUGIN"); d != nullptr && d->getStringAttribute ("name") == spec.substring (9) && p == nullptr)
                        {
                            const auto fileId = d->getStringAttribute ("file");
                            if (fileId.startsWith ("audition:"))
                            {
                                // effetto integrato: si crea direttamente, lo stato e' quello salvato nella sessione
                                for (auto& inf : AuditionFx::infos())
                                    if (juce::String (inf.guid) == fileId.substring (9)) p = AuditionFx::create (AuditionFx::describe (inf));
                            }
                            else
                            {
                                juce::PluginDescription desc;
                                juce::String err;
                                if (desc.loadFromXml (*d)) p = fm.createPluginInstance (desc, sr, bs, err);
                            }
                            sessionState.fromBase64Encoding (sl->getStringAttribute ("state"));
                        }
                }
            if (p != nullptr && sessionState.getSize() > 0) p->setStateInformation (sessionState.getData(), (int) sessionState.getSize());
        }
        else if (spec.startsWith ("interno:"))
        {
            for (auto& inf : AuditionFx::infos())
                if (juce::String (inf.guid) == spec.substring (8)) p = AuditionFx::create (AuditionFx::describe (inf));
        }
        else
        {
            const auto path = spec.startsWith ("file:") ? spec.substring (5) : spec;
            juce::OwnedArray<juce::PluginDescription> found;
            for (auto* f : fm.getFormats())
                if (f->fileMightContainThisPluginType (path))
                    f->findAllTypesForFile (found, path);
            juce::String err;
            if (! found.isEmpty()) p = fm.createPluginInstance (*found[0], sr, bs, err);
        }
        if (p == nullptr) return false;
        if (const juce::File st (juce::SystemStats::getEnvironmentVariable ("BQ_STATE", "")); st.existsAsFile())
        {
            juce::MemoryBlock mb; st.loadFileAsData (mb);
            p->setStateInformation (mb.getData(), (int) mb.getSize());
        }
        if (const auto prog = juce::SystemStats::getEnvironmentVariable ("BQ_PROGRAM", ""); prog.isNotEmpty()) p->setCurrentProgram (prog.getIntValue());
        p->setPlayConfigDetails (2, 2, sr, bs);
        p->prepareToPlay (sr, bs);
        auto& params = p->getParameters();
        for (auto& kv : juce::StringArray::fromTokens (juce::SystemStats::getEnvironmentVariable ("BQ_SET", ""), ";", ""))
        {
            const int i = kv.upToFirstOccurrenceOf ("=", false, false).getIntValue();
            if (kv.contains ("=") && i >= 0 && i < params.size())
                params[i]->setValueNotifyingHost (kv.fromFirstOccurrenceOf ("=", false, false).getFloatValue());
        }
        // valori reali per id: BQ_SETREAL="attack=3;release=80"
        for (auto& kv : juce::StringArray::fromTokens (juce::SystemStats::getEnvironmentVariable ("BQ_SETREAL", ""), ";", ""))
            for (auto* q : params)
                if (auto* rq = dynamic_cast<juce::RangedAudioParameter*> (q); rq != nullptr && rq->getParameterID() == kv.upToFirstOccurrenceOf ("=", false, false))
                    rq->setValueNotifyingHost (rq->convertTo0to1 (kv.fromFirstOccurrenceOf ("=", false, false).getFloatValue()));
        if (auto pl = juce::SystemStats::getEnvironmentVariable ("BQ_PARAMLOG", ""); pl.isNotEmpty())
        {
            juce::String s;
            for (int i = 0; i < params.size(); ++i)
                s << i << "\t" << params[i]->getName (64) << "\t" << params[i]->getValue() << "\t" << params[i]->getCurrentValueAsText() << "\n";
            juce::File (pl).replaceWithText (s);
        }
        if (auto lp = juce::SystemStats::getEnvironmentVariable ("BQ_PCLOG", ""); lp.isNotEmpty())
            _wfopen_s (&AuditionFx::PitchCorrector::debugLog, lp.toWideCharPointer(), L"w");
        juce::MemoryBlock data; in.loadFileAsData (data);
        const int frames = (int) (data.getSize() / 8);
        const auto* src = static_cast<const float*> (data.getData());
        std::vector<float> dst ((size_t) frames * 2);
        juce::AudioBuffer<float> b (2, bs);
        juce::MidiBuffer m;
        for (int pos = 0; pos < frames; pos += bs)
        {
            const int n = juce::jmin (bs, frames - pos);
            b.setSize (2, n, false, false, true);
            for (int i = 0; i < n; ++i) { b.setSample (0, i, src[(pos + i) * 2]); b.setSample (1, i, src[(pos + i) * 2 + 1]); }
            p->processBlock (b, m);
            for (int i = 0; i < n; ++i) { dst[(size_t) (pos + i) * 2] = b.getSample (0, i); dst[(size_t) (pos + i) * 2 + 1] = b.getSample (1, i); }
        }
        out.replaceWithData (dst.data(), dst.size() * sizeof (float));
        juce::File (out.getFullPathName() + ".lat").replaceWithText (juce::String (p->getLatencySamples()));
        return true;
    }

    /** --test-chain-preset: legge la catena di una traccia da una sessione (solo lettura) e scrive i parametri dei plugin
        esterni accesi; con BQ_CHAIN_OUT scrive anche il .bmfx con i cloni a bassa latenza al posto di ERA5 e Pro-MB. */
    void chainPreset (const juce::File& session, const juce::String& trackName, const juce::File& log)
    {
        juce::String s;
        auto root = juce::XmlDocument::parse (session);
        juce::XmlElement* track = nullptr;
        if (root != nullptr)
            for (auto* t : root->getChildWithTagNameIterator ("TRACK"))
                if (t->getStringAttribute ("name") == trackName) track = t;
        if (track == nullptr) { log.replaceWithText ("traccia non trovata"); quit(); return; }
        juce::AudioPluginFormatManager fm;
        juce::addDefaultFormatsToManager (fm);
        auto outChain = std::make_unique<juce::XmlElement> ("BMLIVE_FXCHAIN");
        outChain->setAttribute ("version", 1);
        const auto setsEnv = juce::SystemStats::getEnvironmentVariable ("BQ_CHAIN_SETS", "");   // "nome|guid|id=v,id=v;..."
        for (auto* sl : track->getChildWithTagNameIterator ("SLOT"))
        {
            if (sl->getBoolAttribute ("bypass")) continue;
            auto* d = sl->getChildByName ("PLUGIN");
            juce::PluginDescription desc;
            if (d == nullptr || ! desc.loadFromXml (*d)) continue;
            s << "== " << desc.name << " (" << desc.pluginFormatName << ")\n";
            // sostituzione con un effetto integrato?
            juce::String repl;
            for (auto& e : juce::StringArray::fromTokens (setsEnv, ";", ""))
                if (e.upToFirstOccurrenceOf ("|", false, false) == desc.name) repl = e.fromFirstOccurrenceOf ("|", false, false);
            if (desc.pluginFormatName != "Audition")
            {
                juce::MemoryBlock st; st.fromBase64Encoding (sl->getStringAttribute ("state"));
                juce::String err;
                auto p = fm.createPluginInstance (desc, 48000.0, 256, err);
                if (p != nullptr)
                {
                    p->setStateInformation (st.getData(), (int) st.getSize());
                    auto& params = p->getParameters();
                    for (int i = 0; i < params.size(); ++i)
                        s << "  [" << i << "] " << params[i]->getName (80) << " = " << params[i]->getCurrentValueAsText() << " (" << juce::String (params[i]->getValue(), 5) << ")\n";
                }
                else s << "  non caricato: " << err << "\n";
            }
            if (repl.isNotEmpty())
            {
                const auto guid = repl.upToFirstOccurrenceOf ("|", false, false);
                if (auto* info = AuditionFx::findByGuid (guid))
                {
                    auto fx = AuditionFx::create (AuditionFx::describe (*info));
                    for (auto& kv : juce::StringArray::fromTokens (repl.fromFirstOccurrenceOf ("|", false, false), ",", ""))
                        for (auto* q : fx->getParameters())
                            if (auto* rq = dynamic_cast<juce::RangedAudioParameter*> (q); rq != nullptr && rq->getParameterID() == kv.upToFirstOccurrenceOf ("=", false, false))
                                rq->setValueNotifyingHost (rq->convertTo0to1 (kv.fromFirstOccurrenceOf ("=", false, false).getFloatValue()));
                    juce::MemoryBlock mb; fx->getStateInformation (mb);
                    auto* e = outChain->createNewChildElement ("SLOT");
                    e->setAttribute ("bypass", 0);
                    e->addChildElement (AuditionFx::describe (*info).createXml().release());
                    e->setAttribute ("state", mb.toBase64Encoding());
                    s << "  -> sostituito con " << info->name << "\n";
                    continue;
                }
            }
            outChain->addChildElement (new juce::XmlElement (*sl));
        }
        const auto outPath = juce::SystemStats::getEnvironmentVariable ("BQ_CHAIN_OUT", "");
        if (outPath.isNotEmpty()) outChain->writeTo (juce::File (outPath));
        log.replaceWithText (s);
        quit();
    }
    void pluginParams (const juce::String& path, const juce::File& out)
    {
        juce::AudioPluginFormatManager fm;
        juce::addDefaultFormatsToManager (fm);
        juce::OwnedArray<juce::PluginDescription> found;
        for (auto* f : fm.getFormats())
            if (f->fileMightContainThisPluginType (path))
                f->findAllTypesForFile (found, path);
        juce::String err, s;
        std::unique_ptr<juce::AudioPluginInstance> p;
        if (! found.isEmpty()) p = fm.createPluginInstance (*found[0], 48000.0, 256, err);
        if (p == nullptr) { out.replaceWithText ("non caricato: " + err); quit(); return; }
        auto& params = p->getParameters();
        s << "parametri: " << params.size() << "\n";
        for (int i = 0; i < params.size(); ++i)
        {
            auto* q = params[i];
            const float cur = q->getValue();
            s << "[" << i << "] " << q->getName (80) << " | passi " << q->getNumSteps() << " | attuale " << juce::String (cur, 4) << " = " << q->getCurrentValueAsText()
              << " | def " << juce::String (q->getDefaultValue(), 4) << " |";
            for (float v : { 0.0f, 0.25f, 0.5f, 0.75f, 1.0f }) s << " " << q->getText (v, 40);
            s << "\n";
        }
        out.replaceWithText (s);
        p = nullptr;
        quit();
    }
    std::unique_ptr<PluginSlot> fxSlot;
    std::unique_ptr<PluginWindow> fxWin;
    void uiLiveTest (int k, const juce::File& logFile, const juce::File& png)
    {
        shotPlugin = AuditionFx::create (AuditionFx::describe (AuditionFx::infos()[(size_t) k]));
        shotPlugin->setRateAndBufferSizeDetails (48000.0, 480);
        shotPlugin->prepareToPlay (48000.0, 480);
        if (auto* g = dynamic_cast<AuditionFx::Glitch*> (shotPlugin.get())) *g->scene = juce::SystemStats::getEnvironmentVariable ("BQ_SCENE", "0").getIntValue();
        auto* ed = shotPlugin->createEditorAndMakeActive();
        shotWin = std::make_unique<juce::DocumentWindow> ("prova", juce::Colours::black, 0);
        shotWin->setUsingNativeTitleBar (true);
        shotWin->setContentNonOwned (ed, true);
        shotWin->setTopLeftPosition (40, 40);
        shotWin->setVisible (true);
        bqTestActivity = true; bqTestActiveWindow = shotWin->getWindowHandle();   // fotogrammi pieni anche se non ha il fuoco
        WindowActivity::recheckNow();
        liveStop = false;
        liveThread = std::thread ([this]
        {
            juce::AudioBuffer<float> b (2, 480);
            juce::MidiBuffer m;
            juce::Random rnd (5);
            double t = 0.0;
            while (! liveStop)
            {
                for (int i = 0; i < 480; ++i, t += 1.0 / 48000.0)
                {
                    const double env = std::pow (0.5 + 0.5 * std::sin (juce::MathConstants<double>::twoPi * 1.7 * t), 2.0);
                    // voce finta: armoniche di 180 Hz, un po' di soffio e uno stereo che si apre e si chiude
                    double v = 0.0;
                    for (int h = 1; h <= 24; ++h) v += std::sin (juce::MathConstants<double>::twoPi * 180.0 * h * t) / h;
                    const float n = (rnd.nextFloat() - 0.5f) * 0.08f;
                    const float s = (float) (0.35 * env * v), w = (float) (0.3 * std::sin (t * 0.9));
                    b.setSample (0, i, s * (1.0f + w) + n); b.setSample (1, i, s * (1.0f - w) - n);
                }
                shotPlugin->processBlock (b, m);
                std::this_thread::sleep_for (std::chrono::milliseconds (10));
            }
        });
        juce::Timer::callAfterDelay (1500, [] { AuditionFx::EditorBase::dbgFrames = 0; AuditionFx::EditorBase::dbgMaxGap = 0.0; });
        // foto in momenti precisi (BQ_SHOTS="300,800" in ms) e interazione simulata (BQ_POKE=1: gira una manopola, preme un pulsante)
        for (auto& ms : juce::StringArray::fromTokens (juce::SystemStats::getEnvironmentVariable ("BQ_SHOTS", ""), ",", ""))
            juce::Timer::callAfterDelay (ms.getIntValue(), [this, png, ms]
            {
                if (shotWin != nullptr && png != juce::File())
                    if (auto* peer = shotWin->getContentComponent()->getPeer())
                        captureWindowToPng (peer->getNativeHandle(), png.getSiblingFile (png.getFileNameWithoutExtension() + "-" + ms + ".png"));
            });
        if (juce::SystemStats::getEnvironmentVariable ("BQ_POKE", "0") == "1")
            for (int f = 0; f < 40; ++f)
                juce::Timer::callAfterDelay (2500 + f * 16, [this, f]
                {
                    if (shotWin == nullptr) return;
                    auto* ed = shotWin->getContentComponent();
                    int n = 0;
                    for (auto* c : ed->getChildren())
                        if (auto* s = dynamic_cast<juce::Slider*> (c); s != nullptr && s->isVisible() && s->isRotary() && n++ == 0)
                            s->setValue (s->proportionOfLengthToValue (0.2 + 0.6 * f / 40.0), juce::sendNotificationSync);
                    if (f == 30)
                        for (auto* c : ed->getChildren())
                            if (auto* t = dynamic_cast<juce::ToggleButton*> (c); t != nullptr && t->isVisible()) { t->setToggleState (! t->getToggleState(), juce::sendNotificationSync); break; }
                });
        juce::Timer::callAfterDelay (6500, [this, logFile, png]
        {
            const int frames = AuditionFx::EditorBase::dbgFrames;
            logFile.replaceWithText ("fotogrammi al secondo: " + juce::String (frames / 5.0, 1) + "\npausa massima: "
                                     + juce::String (AuditionFx::EditorBase::dbgMaxGap * 1000.0, 1) + " ms\n");
            if (png != juce::File())
                if (auto* peer = shotWin->getContentComponent()->getPeer())
                    captureWindowToPng (peer->getNativeHandle(), png);
            liveStop = true;
            liveThread.join();
            shotWin->clearContentComponent();
            shotWin = nullptr;
            shotPlugin = nullptr;
            quit();
        });
    }
    std::thread liveThread;
    std::atomic<bool> liveStop { false };
    std::unique_ptr<juce::AudioPluginFormatManager> shotFm;
    std::unique_ptr<juce::AudioPluginInstance> shotPlugin;
    std::unique_ptr<juce::DocumentWindow> shotWin;

    void runPluginTest (const juce::String& path, const juce::File& logFile)
    {
        test = std::make_unique<TestState>();
        test->logFile = logFile;
        auto& fm = test->fm;
        auto& log = test->log;
        juce::addDefaultFormatsToManager (fm);

        juce::OwnedArray<juce::PluginDescription> found;
        for (auto* f : fm.getFormats())
            if (f->fileMightContainThisPluginType (path))
                f->findAllTypesForFile (found, path);

        log << "Trovati: " << found.size() << "\n";
        if (found.isEmpty()) { finishTest(); return; }

        auto& d = *found[0];
        log << "Plugin: " << d.name << " | " << d.manufacturerName << " | " << d.pluginFormatName << "\n";

        test->engine = std::make_unique<AudioEngine> (fm);
        test->engine->prepareForTest (48000.0, 256, 2, 2);
        auto* t = test->engine->addTrack ("Test", juce::Colours::white);
        t->inRoute = { "", 0, true };
        test->engine->applyRouting (*t, nullptr, nullptr, true, false);

        juce::String err;
        test->slot = test->engine->addPlugin (*t, d, err);
        log << "Caricato: " << (test->slot != nullptr ? "SI" : "NO " + err) << "\n";
        if (test->slot == nullptr) { finishTest(); return; }

        juce::Timer::callAfterDelay (3000, [this] { processTest(); });
    }

    void processTest()
    {
        auto& log = test->log;
        auto& engine = *test->engine;
        auto& p = *test->slot->instance;
        log << "Canali in/out: " << test->slot->numIns << "/" << test->slot->numOuts << "  latenza: " << p.getLatencySamples() << "\n";

        juce::AudioBuffer<float> in (2, 256), out (2, 256);
        double sumIn = 0, sumOut = 0, seg = 0;
        for (int block = 0; block < 2000; ++block)
        {
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < 256; ++i)
                    in.setSample (c, i, 0.25f * std::sin ((float) (block * 256 + i) * 0.0577f));
            engine.audioDeviceIOCallbackWithContext (in.getArrayOfReadPointers(), 2, out.getArrayOfWritePointers(), 2, 256, {});
            seg += out.getRMSLevel (0, 0, 256);
            if (block % 200 == 199) { log << "  seg " << block / 200 << ": " << seg / 200 << "\n"; seg = 0; }
            if (block >= 200 && block < 400) { sumIn += in.getRMSLevel (0, 0, 256); sumOut += out.getRMSLevel (0, 0, 256); }
        }
        log << "RMS in: " << sumIn / 200 << "  RMS out: " << sumOut / 200 << "\n";
        log << "Stato salvato: " << (int) engine.createState()->toString().length() << " caratteri\n";

        // allineamento L/R: impulso identico su entrambi i canali, cerca il picco in uscita
        {
            const int total = 48000;
            juce::AudioBuffer<float> outAll (2, total);
            outAll.clear();
            for (int pos = 0; pos < total; pos += 256)
            {
                in.clear();
                if (pos == 0) { in.setSample (0, 10, 1.0f); in.setSample (1, 10, 1.0f); }
                engine.audioDeviceIOCallbackWithContext (in.getArrayOfReadPointers(), 2, out.getArrayOfWritePointers(), 2, 256, {});
                for (int c = 0; c < 2; ++c)
                    outAll.copyFrom (c, pos, out, c, 0, juce::jmin (256, total - pos));
            }
            int peak[2] = { -1, -1 };
            for (int c = 0; c < 2; ++c)
            {
                float best = 0.0f;
                for (int i = 0; i < total; ++i)
                    if (std::abs (outAll.getSample (c, i)) > best) { best = std::abs (outAll.getSample (c, i)); peak[c] = i; }
            }
            log << "Impulso: picco L a " << peak[0] - 10 << " campioni, R a " << peak[1] - 10
                << " -> differenza L/R = " << (peak[0] - peak[1]) << " campioni\n";
        }
        // MONO: segnale solo a sinistra -> deve arrivare uguale su L e R
        {
            auto* t = engine.getTracks().front().get();
            for (auto& sl : t->plugins) sl->bypassed = true;
            t->monoToStereo = true;
            double diff = 0, rmsL = 0, rmsR = 0;
            for (int block = 0; block < 50; ++block)
            {
                in.clear();
                for (int i = 0; i < 256; ++i) in.setSample (0, i, 0.3f * std::sin ((float) (block * 256 + i) * 0.05f));
                engine.audioDeviceIOCallbackWithContext (in.getArrayOfReadPointers(), 2, out.getArrayOfWritePointers(), 2, 256, {});
                for (int i = 0; i < 256; ++i) diff = juce::jmax (diff, (double) std::abs (out.getSample (0, i) - out.getSample (1, i)));
                if (block > 10) { rmsL += out.getRMSLevel (0, 0, 256); rmsR += out.getRMSLevel (1, 0, 256); }
            }
            log << "MONO (ingresso solo sinistra): RMS L " << rmsL / 39 << "  R " << rmsR / 39 << "  differenza max L-R " << diff << "\n";
            // MONO riguarda solo l'ingresso: un effetto stereo dopo (vocoder con larghezza) deve poter uscire stereo
            juce::String err2;
            for (auto& inf : AuditionFx::infos())
                if (inf.kind == AuditionFx::Kind::autoVocoder)
                    if (auto* vs = engine.addPlugin (*t, AuditionFx::describe (inf), err2))
                        if (auto* pp = dynamic_cast<AuditionFx::EffectBase*> (vs->instance.get()))
                            for (auto* q : pp->getParameters())
                                if (auto* rq = dynamic_cast<juce::RangedAudioParameter*> (q); rq != nullptr && rq->getParameterID() == "mix") rq->setValueNotifyingHost (1.0f);
            double diff2 = 0;
            for (int block = 0; block < 200; ++block)
            {
                in.clear();
                for (int i = 0; i < 256; ++i)
                {
                    const float ph = (float) (block * 256 + i) * (float) (2.0 * juce::MathConstants<double>::pi * 220.0 / 48000.0);
                    float v = 0; for (int h = 1; h < 20; ++h) v += std::sin (ph * (float) h) / (float) h;
                    in.setSample (0, i, 0.1f * v);
                }
                engine.audioDeviceIOCallbackWithContext (in.getArrayOfReadPointers(), 2, out.getArrayOfWritePointers(), 2, 256, {});
                if (block > 100) for (int i = 0; i < 256; ++i) diff2 = juce::jmax (diff2, (double) std::abs (out.getSample (0, i) - out.getSample (1, i)));
            }
            log << "MONO + vocoder stereo dopo: differenza max L-R " << diff2 << (diff2 > 1.0e-3 ? "  (stereo conservato: OK)" : "  (ERRORE: schiacciato in mono)") << "\n";
        }
        finishTest();
    }

    void finishTest()
    {
        test->logFile.replaceWithText (test->log);
        test->engine.reset();
        test.reset();
        quit();
    }

    void shutdown() override
    {
        trayIcon.reset();
        mainWindow.reset();
    }

    void systemRequestedQuit() override
    {
        if (mainWindow != nullptr)
        {
            auto* sc = dynamic_cast<ScaledContent*> (mainWindow->getContentComponent());
            if (auto* mc = sc != nullptr ? dynamic_cast<MainComponent*> (sc->getContent()) : nullptr)
                mc->saveSessionOnExit();
        }
        quit();
    }

    class MainWindow : public juce::DocumentWindow
    {
    public:
        explicit MainWindow (bool startVisible = true)
            : DocumentWindow ("BACKQUALIZER", Palette::background, DocumentWindow::allButtons)
        {
            setUsingNativeTitleBar (false);   // barra del titolo disegnata da noi (StudioLookAndFeel)
            setTitleBarHeight (0);   // la barra in alto dell'app fa da barra del titolo (trascina, doppio clic, pulsanti)
            // il contenuto ha una dimensione minima di progetto: sotto quella si rimpicciolisce tutto in proporzione
            auto* mc = new MainComponent();
            auto* sc = new ScaledContent (mc, 760, 520, ScaledContent::Mode::fill);
            sc->onZoomChanged = [mc] (float z) { mc->saveZoom (z); };
            sc->onKey = [mc] (const juce::KeyPress& k) { return mc->handleShortcut (k); };
            sc->setZoom (mc->getSavedZoom());
            setContentOwned (sc, false);
            // all'avvio automatico (logon, RDP) lo schermo principale puo' non esserci ancora: dimensioni di riserva
            const auto* display = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay();
            const auto area = display != nullptr ? display->userBounds.toNearestInt() : juce::Rectangle<int> (0, 0, 1540, 920);
            setSize (juce::jmax (480, juce::jmin (1500, area.getWidth() - 40)),
                     juce::jmax (260, juce::jmin (860, area.getHeight() - 60)));
            setResizable (true, false);
            setResizeLimits (760, 260, 10000, 10000);   // sotto 760 i pulsanti riduci/ingrandisci/chiudi uscivano dalla vista
            setTitleBarButtonsRequired (0, false);
            centreWithSize (getWidth(), getHeight());
            if (startVisible) setVisible (true); else park();
            applyIcon();
            DarkTitleBar::apply (*this);
        }

        void applyIcon()
        {
            // icona della finestra/barra di Windows impostata sulla finestra vera (dopo che esiste)
            setIcon (juce::ImageCache::getFromMemory (BinaryData::logo_png, BinaryData::logo_pngSize));
            if (auto* peer = getPeer())
                peer->setIcon (juce::ImageCache::getFromMemory (BinaryData::logo_png, BinaryData::logo_pngSize));
        }

        /** La X non chiude il programma: nasconde la finestra e l'audio continua in background.
            Per uscire davvero: icona nella tray -> Esci. */
        void closeButtonPressed() override
        {
            if (auto* sc = dynamic_cast<ScaledContent*> (getContentComponent()))
                if (auto* mc = dynamic_cast<MainComponent*> (sc->getContent()))
                    mc->saveSessionOnExit();
            setVisible (false);
            if (onHiddenToTray) onHiddenToTray();
        }

        // tasti premuti senza nessun controllo attivo: vanno comunque al contenuto (scorciatoie e zoom)
        bool keyPressed (const juce::KeyPress& k) override
        {
            if (auto* sc = dynamic_cast<ScaledContent*> (getContentComponent())) return sc->keyPressed (k);
            return false;
        }

        /** Nella tray la finestra sta fuori da ogni schermo: cosi' JUCE non sveglia il programma a ogni quadro del monitor.
            Quando torna riprende posto e misura di prima. */
        void setVisible (bool shouldBeVisible) override
        {
            if (shouldBeVisible && parked) { parked = false; setBounds (parkedBounds); }
            DocumentWindow::setVisible (shouldBeVisible);
            if (! shouldBeVisible) park();
        }
        void park()
        {
            if (parked || isVisible() || getPeer() == nullptr) return;
            parkedBounds = getBounds();
            parked = true;
            setTopLeftPosition (-30000, -30000);
        }
        juce::Rectangle<int> parkedBounds;
        bool parked = false;

        void showAndFocus()
        {
            setVisible (true);
            DarkTitleBar::apply (*this);
            applyIcon();
            setMinimised (false);
            toFront (true);
        }

        // massimizza senza barra del titolo: si occupa l'area utile dello schermo (la barra delle applicazioni resta visibile)
        void maximiseButtonPressed() override
        {
            const bool isMax = (bool) getProperties()["bq.maximised"];
            if (isMax)
            {
                getProperties().set ("bq.maximised", false);
                setBounds (restoreBounds);
            }
            else
            {
                restoreBounds = getBounds();
                if (const auto* d = juce::Desktop::getInstance().getDisplays().getDisplayForRect (getBounds()))
                {
                    getProperties().set ("bq.maximised", true);
                    setBounds (d->userBounds.toNearestInt());
                }
            }
            repaint();
        }
        bool isMaximisedLike() const { return (bool) getProperties()["bq.maximised"]; }

        // ridimensionata dai bordi dopo la massimizzazione: non e' piu' massimizzata (si puo' di nuovo trascinare)
        void resized() override
        {
            DocumentWindow::resized();
            if (! isMaximisedLike()) return;
            if (const auto* d = juce::Desktop::getInstance().getDisplays().getDisplayForRect (getBounds()))
                if (getBounds() != d->userBounds.toNearestInt())
                {
                    getProperties().set ("bq.maximised", false);
                    restoreBounds = getBounds();
                    if (auto* c = getContentComponent()) c->repaint();
                }
        }
        juce::Rectangle<int> restoreBounds;

        // clic sul nome del progetto nella barra del titolo: menu del progetto
        void mouseUp (const juce::MouseEvent& e) override
        {
            DocumentWindow::mouseUp (e);
            const auto p = e.getEventRelativeTo (this).position;
            if (e.mouseWasClicked() && p.y < (float) getTitleBarHeight() && getProperties().contains ("bq.menuX0")
                && p.x >= (float) (double) getProperties()["bq.menuX0"] && p.x <= (float) (double) getProperties()["bq.menuX1"])
                if (auto* sc = dynamic_cast<ScaledContent*> (getContentComponent()))
                    if (auto* mc = dynamic_cast<MainComponent*> (sc->getContent()))
                        mc->showProjectMenu (e.getScreenPosition());
        }

        std::function<void()> onHiddenToTray;
    };

    void anotherInstanceStarted (const juce::String&) override
    {
        if (mainWindow != nullptr) mainWindow->showAndFocus();   // riaperto mentre era in background
    }

private:
    std::unique_ptr<MainWindow> mainWindow;
    std::unique_ptr<BackgroundTest> background;
    std::unique_ptr<TrayIcon> trayIcon;
    std::unique_ptr<ScaledContent> snapHolder;
    bool bubbleShown = false;
};

START_JUCE_APPLICATION (BackqualizerApp)

#if JUCE_WINDOWS
// poche funzioni Win32 dichiarate a mano (windows.h qui andrebbe in conflitto con JUCE)
#pragma comment (lib, "gdi32.lib")
#pragma comment (lib, "user32.lib")
namespace bqwin
{
    struct Rect { long l, t, r, b; };
    struct BmpHeader { unsigned long size; long w, h; unsigned short planes, bits; unsigned long compr, sizeImg; long xppm, yppm; unsigned long used, important; };
    struct BmpInfo { BmpHeader h; unsigned long colors[1]; };
}
extern "C"
{
    __declspec(dllimport) int __stdcall GetClientRect (void*, bqwin::Rect*);
    __declspec(dllimport) int __stdcall GetWindowRect (void*, bqwin::Rect*);
    __declspec(dllimport) void* __stdcall GetWindowDC (void*);
    __declspec(dllimport) int __stdcall BitBlt (void*, int, int, int, int, void*, int, int, unsigned long);
    __declspec(dllimport) void* __stdcall GetDC (void*);
    __declspec(dllimport) int __stdcall ReleaseDC (void*, void*);
    __declspec(dllimport) int __stdcall PrintWindow (void*, void*, unsigned int);
    __declspec(dllimport) void* __stdcall CreateCompatibleDC (void*);
    __declspec(dllimport) void* __stdcall CreateCompatibleBitmap (void*, int, int);
    __declspec(dllimport) void* __stdcall SelectObject (void*, void*);
    __declspec(dllimport) int __stdcall DeleteObject (void*);
    __declspec(dllimport) int __stdcall DeleteDC (void*);
    __declspec(dllimport) int __stdcall GetDIBits (void*, void*, unsigned int, unsigned int, void*, bqwin::BmpInfo*, unsigned int);
}
namespace bqwin
{
    struct MemoryCounters { unsigned long cb, faults; size_t peakWorkingSet, workingSet, peakPaged, paged, peakNonPaged, nonPaged, pagefile, peakPagefile, privateBytes; };
}
extern "C"
{
    __declspec(dllimport) void* __stdcall GetCurrentProcess();
    __declspec(dllimport) int __stdcall GetProcessHandleCount (void*, unsigned long*);
    __declspec(dllimport) unsigned long __stdcall GetGuiResources (void*, unsigned long);
    __declspec(dllimport) int __stdcall K32GetProcessMemoryInfo (void*, bqwin::MemoryCounters*, unsigned long);
}
bool processUsage (juce::int64& privateBytes, int& gdi, int& user, int& handles)
{
    bqwin::MemoryCounters m {}; m.cb = sizeof (m);
    unsigned long n = 0;
    if (! K32GetProcessMemoryInfo (GetCurrentProcess(), &m, sizeof (m)) || ! GetProcessHandleCount (GetCurrentProcess(), &n)) return false;
    privateBytes = (juce::int64) m.privateBytes; handles = (int) n;
    gdi = (int) GetGuiResources (GetCurrentProcess(), 0); user = (int) GetGuiResources (GetCurrentProcess(), 1);
    return true;
}
bool captureWindowToPng (void* hwnd, const juce::File& png, bool withFrame)
{
    bqwin::Rect rc {};
    if (withFrame) GetWindowRect (hwnd, &rc); else GetClientRect (hwnd, &rc);
    const int w = (int) (rc.r - rc.l), h = (int) (rc.b - rc.t);
    if (w <= 0 || h <= 0) return false;
    const bool fromScreen = png.getFileName().contains ("_schermo");   // copia dallo schermo: angoli e ombra li disegna Windows
    void* wdc = fromScreen ? GetDC (nullptr) : withFrame ? GetWindowDC (hwnd) : GetDC (hwnd); void* mdc = CreateCompatibleDC (wdc);
    void* bmp = CreateCompatibleBitmap (wdc, w, h);
    void* old = SelectObject (mdc, bmp);
    if (fromScreen) BitBlt (mdc, 0, 0, w, h, wdc, rc.l, rc.t, 0x00CC0020);
    else PrintWindow (hwnd, mdc, withFrame ? 2 : 1 | 2);   // solo l'area interna, anche il contenuto disegnato dalla GPU
    bqwin::BmpInfo bi {}; bi.h.size = sizeof (bi.h); bi.h.w = w; bi.h.h = -h; bi.h.planes = 1; bi.h.bits = 32; bi.h.compr = 0;
    std::vector<juce::uint32> px ((size_t) (w * h));
    GetDIBits (mdc, bmp, 0, (unsigned int) h, px.data(), &bi, 0);
    SelectObject (mdc, old); DeleteObject (bmp); DeleteDC (mdc); ReleaseDC (fromScreen ? nullptr : hwnd, wdc);
    juce::Image img (juce::Image::ARGB, w, h, false);
    for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) img.setPixelAt (x, y, juce::Colour (px[(size_t) (y * w + x)] | 0xff000000u));
    png.deleteFile();
    juce::FileOutputStream os (png);
    return juce::PNGImageFormat().writeImageToStream (img, os);
}
#else
bool captureWindowToPng (void*, const juce::File&, bool) { return false; }
bool processUsage (juce::int64& m, int& g, int& u, int& h) { m = 0; g = u = h = 0; return false; }
#endif
