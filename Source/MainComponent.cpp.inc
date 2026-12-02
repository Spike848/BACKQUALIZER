#include "ApoImportPanel.h"
// Implementazione di MainComponent e TrackRow (incluso da Main.cpp)

using namespace juce;

//==============================================================================
//  TrackRow
//==============================================================================
TrackRow::TrackRow (MainComponent& ownerIn, Track& trackIn)
    : track (trackIn), owner (ownerIn)
{
    nameLabel.setText (track.name, dontSendNotification);
    nameLabel.setFont (FontOptions (15.0f, Font::bold));
    nameLabel.setEditable (! track.isMaster, ! track.isMaster, false);
    nameLabel.setTooltip (track.isMaster ? "Bus master" : "Doppio clic per rinominare");
    nameLabel.onTextChange = [this] { track.name = nameLabel.getText(); };
    nameLabel.setInterceptsMouseClicks (! track.isMaster, false);
    addAndMakeVisible (nameLabel);

    inBox.setTooltip ("Ingresso della traccia (dispositivo e canale)");
    inBox.onChange = [this]
    {
        const int i = inBox.getSelectedId() - 1;
        if (i >= 0 && i < (int) inOptions.size()) owner.setRoute (track, true, inOptions[(size_t) i]);
    };
    outBox.setTooltip (track.isMaster ? "Uscita del master (es. il tuo cavo virtuale)" : "Uscita della traccia: Master oppure direttamente un dispositivo");
    outBox.onChange = [this]
    {
        const int i = outBox.getSelectedId() - 1;
        if (i >= 0 && i < (int) outOptions.size()) owner.setRoute (track, false, outOptions[(size_t) i]);
    };
    if (! track.isMaster) addAndMakeVisible (inBox);
    addAndMakeVisible (outBox);

    muteButton.setClickingTogglesState (true);
    muteButton.setColour (TextButton::buttonOnColourId, Palette::mute);
    muteButton.setColour (TextButton::textColourOnId, Colours::black);
    muteButton.setToggleState (track.mute, dontSendNotification);
    muteButton.setTooltip ("Mute");
    muteButton.onClick = [this] { track.mute = muteButton.getToggleState(); };
    addAndMakeVisible (muteButton);

    if (! track.isMaster)
    {
        soloButton.setClickingTogglesState (true);
        soloButton.setColour (TextButton::buttonOnColourId, Palette::solo);
        soloButton.setColour (TextButton::textColourOnId, Colours::black);
        soloButton.setToggleState (track.solo, dontSendNotification);
        soloButton.setTooltip ("Solo");
        soloButton.onClick = [this] { track.solo = soloButton.getToggleState(); };
        addAndMakeVisible (soloButton);

        monoButton.setClickingTogglesState (true);
        monoButton.setColour (TextButton::buttonOnColourId, Palette::fireRed);
        monoButton.setColour (TextButton::textColourOnId, Colours::white);
        monoButton.setToggleState (track.monoToStereo, dontSendNotification);
        monoButton.setTooltip ("MONO: il segnale in ingresso (es. microfono che entra solo da sinistra)\narriva identico su entrambe le orecchie");
        monoButton.onClick = [this] { track.monoToStereo = monoButton.getToggleState(); };
        addAndMakeVisible (monoButton);

        removeButton.setButtonText (String::fromUTF8 ("\xc3\x97"));
        removeButton.setTooltip ("Elimina traccia");
        removeButton.setColour (TextButton::textColourOffId, Palette::textDim);
        removeButton.onClick = [this] { owner.removeTrack (track); };
        addAndMakeVisible (removeButton);
    }

    fader.setSliderStyle (Slider::LinearHorizontal);
    fader.setTextBoxStyle (Slider::TextBoxRight, false, 64, 20);
    fader.setRange (-60.0, 12.0, 0.1);
    fader.setSkewFactorFromMidPoint (-12.0);
    fader.setDoubleClickReturnValue (true, 0.0);
    fader.textFromValueFunction = [] (double v) { return v <= -60.0 ? String ("-inf dB") : String (v, 1) + " dB"; };
    fader.valueFromTextFunction = [] (const String& s) { return s.retainCharacters ("-0123456789.").getDoubleValue(); };
    fader.setValue (track.gainDb, dontSendNotification);
    fader.updateText();
    fader.setTooltip ("Volume (doppio clic = 0 dB)");
    fader.onValueChange = [this] { track.gainDb = (float) fader.getValue(); };
    addAndMakeVisible (fader);

    panKnob.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
    panKnob.setTextBoxStyle (Slider::TextBoxBelow, false, 46, 16);
    panKnob.setRange (-1.0, 1.0, 0.01);
    panKnob.setDoubleClickReturnValue (true, 0.0);
    panKnob.textFromValueFunction = [] (double v)
    {
        const int p = roundToInt (v * 100.0);
        return p == 0 ? String ("C") : (p < 0 ? "L" + String (-p) : "R" + String (p));
    };
    panKnob.valueFromTextFunction = [] (const String& s)
    {
        auto v = s.retainCharacters ("0123456789").getDoubleValue() / 100.0;
        return s.containsIgnoreCase ("L") ? -v : v;
    };
    panKnob.setValue (track.pan, dontSendNotification);
    panKnob.updateText();
    panKnob.setTooltip ("Pan (doppio clic = centro)");
    panKnob.onValueChange = [this] { track.pan = (float) panKnob.getValue(); };
    addAndMakeVisible (panKnob);

    addAndMakeVisible (meter);
    dbMeter.setTooltip ("Livello in dB (il numero e' il picco: clic per azzerarlo)");
    addAndMakeVisible (dbMeter);

    fxLabel.setText ("FX", dontSendNotification);
    fxLabel.setColour (Label::textColourId, Palette::textDim);
    fxLabel.setFont (FontOptions (12.0f, Font::bold));
    addAndMakeVisible (fxLabel);

    addFxButton.setTooltip ("Aggiungi un plugin VST/VST3");
    addFxButton.setColour (TextButton::textColourOffId, Palette::fireOrange);
    addFxButton.onClick = [this] { owner.showAddPluginMenu (track, addFxButton); };
    addAndMakeVisible (addFxButton);
    fxToggle.setTooltip ("Clic: apri/chiudi l'elenco degli effetti");
    fxToggle.setColour (TextButton::buttonColourId, Palette::panelLight);
    fxToggle.setColour (TextButton::textColourOffId, Palette::text);
    fxToggle.onClick = [this]
    {
        track.fxExpanded = ! track.fxExpanded;
        rebuildFx();
        owner.resized();
    };
    addAndMakeVisible (fxToggle);

    refreshRouting();
    rebuildFx();
}

void TrackRow::refreshRouting()
{
    auto select = [] (juce::ComboBox& box, std::vector<Route>& opts, Route current, const String& mainName)
    {
        if (current.device == mainName && mainName.isNotEmpty()) current.device = {};
        for (size_t i = 0; i < opts.size(); ++i)
        {
            auto o = opts[i];
            if (o == current || (o.channel < 0 && current.channel < 0 && o.device == current.device))
            {
                box.setSelectedId ((int) i + 1, dontSendNotification);
                return;
            }
        }
        opts.push_back (current);
        box.addItem ("(non disponibile) " + current.device + " " + String (current.channel + 1), (int) opts.size());
        box.setSelectedId ((int) opts.size(), dontSendNotification);
    };

    auto setup = owner.getDeviceSetup();
    if (! track.isMaster)
    {
        inOptions = owner.fillRouteBox (inBox, MainComponent::RouteKind::input);
        select (inBox, inOptions, track.inRoute, setup.inputDeviceName);
    }
    outOptions = owner.fillRouteBox (outBox, track.isMaster ? MainComponent::RouteKind::masterOutput : MainComponent::RouteKind::trackOutput);
    select (outBox, outOptions, track.outRoute, setup.outputDeviceName);
}

void TrackRow::rebuildFx()
{
    fxRows.clear();
    const int n = (int) track.plugins.size();
    const String arrowRight = String (CharPointer_UTF8 ("\xe2\x96\xb8")), arrowDown = String (CharPointer_UTF8 ("\xe2\x96\xbe"));

    StringArray names;
    for (auto& s : track.plugins) names.add (s->description.name);
    if (track.fxExpanded)
        fxToggle.setButtonText (arrowDown + "  Effetti (" + String (n) + ")");
    else
        fxToggle.setButtonText (arrowRight + "  Effetti (" + String (n) + ")" + (n > 0 ? ":  " + names.joinIntoString ("  >  ") : String()));
    fxToggle.setConnectedEdges (0);

    if (track.fxExpanded)
    {
        int index = 0;
        for (auto& s : track.plugins)
        {
            auto* row = fxRows.add (new FxSlotRow());
            auto* slot = s.get();
            const bool byp = slot->bypassed.load();
            const int lat = slot->instance != nullptr ? slot->instance->getLatencySamples() : 0;
            const double sr = owner.getEngine().getSampleRate();
            row->name.setButtonText (String (++index) + ".  " + slot->description.name
                                     + (lat > 0 && sr > 0 ? "   (latenza " + String (lat * 1000.0 / sr, 1) + " ms)" : String()));
            row->name.setTooltip (slot->description.name + " (" + slot->description.manufacturerName + ", "
                                  + slot->description.pluginFormatName + ")\nClic: apri  -  Clic destro: opzioni");
            row->name.setColour (TextButton::buttonColourId, byp ? Palette::panel : track.colour.withMultipliedSaturation (0.85f).darker (0.75f));
            row->name.setColour (TextButton::textColourOffId, byp ? Palette::textDim : Palette::text);
            row->name.onLeftClick  = [this, slot] { owner.openPluginWindow (*slot, track.name); };
            row->name.onRightClick = [this, slot, row] { owner.showSlotMenu (track, *slot, row->name); };
            row->power.setButtonText (byp ? "OFF" : "ON");
            row->power.setTooltip ("Accendi/spegni l'effetto (bypass)");
            row->power.setColour (TextButton::buttonColourId, byp ? Palette::panel : Colour (0xff1f6b2a));
            row->power.setColour (TextButton::textColourOffId, byp ? Palette::textDim : Colours::white);
            row->power.onClick = [this, slot]
            {
                slot->bypassed = ! slot->bypassed.load();
                MessageManager::callAsync ([safe = Component::SafePointer<TrackRow> (this)] { if (safe != nullptr) safe->rebuildFx(); });
            };
            row->remove.setTooltip ("Rimuovi l'effetto");
            row->remove.setColour (TextButton::textColourOffId, Palette::textDim);
            row->remove.onClick = [this, slot]
            {
                auto* t = &track;
                auto* o = &owner;
                MessageManager::callAsync ([o, t, slot] { o->removeSlot (*t, slot); });
            };
            addAndMakeVisible (row);
        }
    }
    resized();
}

void TrackRow::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (4.0f, 3.0f);
    g.setColour (track.isMaster ? Palette::panelLight : Palette::panel);
    g.fillRoundedRectangle (r, 6.0f);
    g.setColour (Palette::outline);
    g.drawRoundedRectangle (r, 6.0f, 1.0f);

    auto stripe = r.removeFromLeft (6.0f);
    if (track.isMaster) g.setGradientFill (Palette::fireGradient (stripe));
    else                g.setColour (track.colour);
    g.fillRoundedRectangle (stripe, 3.0f);
}

void TrackRow::mouseDown (const MouseEvent& e)
{
    if (e.mods.isPopupMenu() && ! track.isMaster)
        showTrackMenu();
}

void TrackRow::showTrackMenu()
{
    PopupMenu m;
    m.addItem (1, "Rinomina");
    m.addItem (2, "Sposta su");
    m.addItem (3, "Sposta giu'");
    m.addSeparator();
    m.addItem (5, "Preset catena effetti...");
    m.addItem (6, "Importa preset Equalizer APO (.txt)...");
    m.addSeparator();
    m.addItem (4, "Elimina traccia");
    m.showMenuAsync (PopupMenu::Options(), [this, safe = Component::SafePointer<TrackRow> (this)] (int r)
    {
        if (safe == nullptr) return;
        if (r == 1) nameLabel.showEditor();
        if (r == 2) owner.moveTrack (track, -1);
        if (r == 3) owner.moveTrack (track, 1);
        if (r == 4) owner.removeTrack (track);
        if (r == 5) owner.showChainPresetMenu (track, nameLabel);
        if (r == 6) owner.importApoInto (track);
    });
}

void TrackRow::resized()
{
    auto r = getLocalBounds().withHeight (100).reduced (4, 3);
    const int fullBottom = getHeight() - 10;
    r.removeFromLeft (12);
    r.reduce (4, 7);

    auto left = r.removeFromLeft (200);
    nameLabel.setBounds (left.removeFromTop (22));
    left.removeFromTop (3);
    if (! track.isMaster) { inBox.setBounds (left.removeFromTop (22)); left.removeFromTop (3); }
    outBox.setBounds (left.removeFromTop (22));

    r.removeFromLeft (10);
    auto ms = r.removeFromLeft (30);
    muteButton.setBounds (ms.removeFromTop (22));
    ms.removeFromTop (4);
    if (! track.isMaster)
    {
        soloButton.setBounds (ms.removeFromTop (22));
        ms.removeFromTop (4);
    }

    if (! track.isMaster)
    {
        r.removeFromLeft (6);
        monoButton.setBounds (r.removeFromLeft (52).withSizeKeepingCentre (52, 22).withY (r.getY()));
        removeButton.setBounds (r.removeFromRight (26).withSizeKeepingCentre (26, 26));
    }

    r.removeFromLeft (10);
    meter.setBounds (r.removeFromLeft (14));
    r.removeFromLeft (8);
    auto fcol = r.removeFromLeft (270);
    fader.setBounds (fcol.removeFromTop (30));
    fcol.removeFromTop (4);
    dbMeter.setBounds (fcol.removeFromTop (26).withTrimmedRight (70));
    r.removeFromLeft (6);
    panKnob.setBounds (r.removeFromLeft (56).withSizeKeepingCentre (56, 64));
    r.removeFromLeft (10);

    fxLabel.setBounds (r.removeFromLeft (24).withHeight (30));
    r.removeFromLeft (2);
    auto col = r.withBottom (fullBottom);
    auto header = col.removeFromTop (30);
    if (! track.fxExpanded)
    {
        // chiuso: intestazione a tendina + "+ FX" al centro della riga
        header = col.getUnion (header).withSizeKeepingCentre (col.getWidth(), 30).withY (r.getY() + (r.getHeight() - 30) / 2);
        addFxButton.setBounds (header.removeFromRight (60));
        header.removeFromRight (6);
        fxToggle.setBounds (header);

        // testo che entra nel pulsante: niente scritte rimpicciolite, i nomi in eccesso diventano "..."
        const Font f (FontOptions (14.0f));
        const float maxW = (float) header.getWidth() - 30.0f;
        String text = String (CharPointer_UTF8 ("\xe2\x96\xb8")) + "  Effetti (" + String ((int) track.plugins.size()) + ")";
        int shown = 0;
        for (auto& s : track.plugins)
        {
            const String next = text + (shown == 0 ? ":  " : "  >  ") + s->description.name;
            const int left = (int) track.plugins.size() - shown - 1;
            const String tail = left > 0 ? "  >  +" + String (left) : String();
            if (GlyphArrangement::getStringWidth (f, next + tail) > maxW)
            {
                text += (shown == 0 ? ":  +" : "  >  +") + String ((int) track.plugins.size() - shown) + " ...";
                break;
            }
            text = next;
            ++shown;
        }
        fxToggle.setButtonText (text);
    }
    else
    {
        fxToggle.setBounds (header);
        col.removeFromTop (4);
        for (auto* row : fxRows)
        {
            row->setBounds (col.removeFromTop (26).withTrimmedLeft (12));
            col.removeFromTop (3);
        }
        addFxButton.setBounds (col.removeFromTop (26).withTrimmedLeft (12).withWidth (70));
    }
}

//==============================================================================
//  MainComponent
//==============================================================================
MainComponent::MainComponent()
{
    LookAndFeel::setDefaultLookAndFeel (&lnf);

    // nuovo nome: porta con sé impostazioni, lista plugin e ultima sessione del vecchio "BackMultitrack LIVE"
    {
        auto base = File::getSpecialLocation (File::userApplicationDataDirectory);
        auto oldDir = base.getChildFile ("BackMultitrackLIVE"), newDir = base.getChildFile ("BACKQUALIZER");
        if (! newDir.exists() && oldDir.isDirectory())
        {
            oldDir.copyDirectoryTo (newDir);
            auto oldSettings = newDir.getChildFile ("BackMultitrackLIVE.settings");
            if (oldSettings.existsAsFile()) oldSettings.moveFileTo (newDir.getChildFile ("BACKQUALIZER.settings"));
        }
    }

    PropertiesFile::Options opts;
    opts.applicationName = "BACKQUALIZER";
    opts.filenameSuffix = ".settings";
    opts.folderName = "BACKQUALIZER";
    opts.osxLibrarySubFolder = "Application Support";
    appProperties.setStorageParameters (opts);

    addDefaultFormatsToManager (formatManager);

    auto* settings = appProperties.getUserSettings();

    // cartelle di scansione predefinite (modificabili da Gestione plugin > Opzioni)
    if (! settings->containsKey ("lastPluginScanPath_VST"))
        settings->setValue ("lastPluginScanPath_VST", "C:\\Program Files\\Steinberg\\Vstplugins;C:\\Program Files\\VstPlugins");
    if (! settings->containsKey ("lastPluginScanPath_VST3"))
        settings->setValue ("lastPluginScanPath_VST3", "C:\\Program Files\\Common Files\\VST3;C:\\Program Files\\VstPlugins;C:\\Program Files\\Steinberg\\Vstplugins");

    if (auto xml = settings->getXmlValue ("knownPlugins"))
        knownPlugins.recreateFromXml (*xml);
    knownPlugins.addChangeListener (this);

    // dispositivo audio
    auto savedAudio = settings->getXmlValue ("audioDevice");
    deviceManager.initialise (16, 16, savedAudio.get(), true);
    deviceManager.addAudioCallback (&engine);
    deviceManager.addChangeListener (this);

    // toolbar
    for (auto* b : { &newButton, &openButton, &saveButton, &saveAsButton, &addTrackButton, &audioButton, &pluginsButton, &presetButton, &testButton, &apoButton, &zoomButton })
        addAndMakeVisible (b);
    zoomButton.onClick = [this] { showZoomMenu(); };
    zoomButton.setTooltip ("Dimensione dell'interfaccia (anche Ctrl + / Ctrl - / Ctrl 0)");
    apoButton.onClick = [this] { showApoPanel(); };
    apoButton.setTooltip ("Importa i set creati in Equalizer APO (.txt)");
    presetButton.onClick = [this] { showPresetMenu(); };
    presetButton.setTooltip ("Importa/esporta preset e sessioni (anche Adobe Audition .sesx)");
    testButton.onClick = [this] { engine.testSamplesRemaining = (int) (engine.getSampleRate() * 2.0); };
    testButton.setTooltip ("Manda 2 secondi di click identici su L e R:\nse li senti al centro, il programma e' perfettamente sincronizzato");

    newButton.onClick      = [this] { newProject(); };
    openButton.onClick     = [this] { openProject(); };
    saveButton.onClick     = [this] { saveProject (false); };
    saveAsButton.onClick   = [this] { saveProject (true); };
    addTrackButton.onClick = [this] { addTrack(); };
    audioButton.onClick    = [this] { showAudioSettings(); };
    pluginsButton.onClick  = [this] { showPluginManager(); };
    addTrackButton.setColour (TextButton::textColourOffId, Palette::fireYellow);
    addTrackButton.setColour (TextButton::buttonColourId, Palette::fireRed.darker (0.55f));

    {
        // il logo ha fondo nero: rendi trasparenti i pixel scuri, con bordo morbido
        auto src = ImageCache::getFromMemory (BinaryData::logo_png, BinaryData::logo_pngSize);
        if (src.isValid())
        {
            logo = Image (Image::ARGB, src.getWidth(), src.getHeight(), true);
            for (int y = 0; y < src.getHeight(); ++y)
                for (int x = 0; x < src.getWidth(); ++x)
                {
                    auto c = src.getPixelAt (x, y);
                    logo.setPixelAt (x, y, c);   // il PNG ha già la trasparenza
                }

            // filigrana opaca già miscelata con lo sfondo (niente alpha parziale = niente artefatti)
            watermark = Image (Image::RGB, src.getWidth(), src.getHeight(), false);
            for (int y = 0; y < src.getHeight(); ++y)
                for (int x = 0; x < src.getWidth(); ++x)
                {
                    auto c = src.getPixelAt (x, y);
                    auto m = jmax (c.getFloatRed(), c.getFloatGreen(), c.getFloatBlue());
                    auto a = jlimit (0.0f, 1.0f, (m - 0.04f) / 0.16f) * 0.08f;
                    watermark.setPixelAt (x, y, Palette::background.interpolatedWith (c.withAlpha (1.0f), a));
                }
        }
    }

    statusLabel.setColour (Label::textColourId, Palette::textDim);
    statusLabel.setJustificationType (Justification::centredRight);
    addAndMakeVisible (statusLabel);
    cpuLabel.setColour (Label::textColourId, Palette::textDim);
    cpuLabel.setJustificationType (Justification::centredRight);
    addAndMakeVisible (cpuLabel);

    viewport.setViewedComponent (&trackList, false);
    viewport.setScrollBarsShown (true, true);
    addAndMakeVisible (viewport);

    // sessione precedente
    if (! loadFromFile (getSessionFile(), false))
    {
        addTrack();
        addTrack();
    }
    if (auto last = settings->getValue ("currentFile"); last.isNotEmpty() && File (last).existsAsFile())
        currentFile = File (last);

    rebuildRows();
    changeListenerCallback (&deviceManager);
    setSize (1280, 720);
    startTimerHz (30);

    if (knownPlugins.getNumTypes() == 0)
        MessageManager::callAsync ([safe = Component::SafePointer<MainComponent> (this)]
        {
            if (safe != nullptr) safe->showPluginManager();
        });
}

MainComponent::~MainComponent()
{
    stopTimer();
    pluginWindows.clear();
    pluginManagerWindow.reset();
    audioSettingsWindow.reset();
    deviceManager.removeAudioCallback (&engine);
    deviceManager.closeAudioDevice();
    knownPlugins.removeChangeListener (this);
    deviceManager.removeChangeListener (this);
    rows.clear();
    masterRow.reset();
    LookAndFeel::setDefaultLookAndFeel (nullptr);
}

File MainComponent::getAppDataFolder() const
{
    auto f = File::getSpecialLocation (File::userApplicationDataDirectory).getChildFile ("BACKQUALIZER");
    f.createDirectory();
    return f;
}

void MainComponent::saveSessionOnExit()
{
    saveToFile (getSessionFile());
    appProperties.getUserSettings()->setValue ("currentFile", currentFile.getFullPathName());
    appProperties.saveIfNeeded();
}

//==============================================================================
void MainComponent::paint (Graphics& g)
{
    g.fillAll (Palette::background);

    // filigrana del logo nell'area tracce
    if (watermark.isValid())
    {
        auto vb = viewport.getBounds().toFloat();
        auto s = jmin (vb.getWidth(), vb.getHeight()) * 0.8f;
        g.drawImage (watermark, Rectangle<float> (s, s).withCentre (vb.getCentre()), RectanglePlacement::centred);
    }

    auto top = getLocalBounds().removeFromTop (56);
    g.setGradientFill (ColourGradient (Palette::panelLight, 0.0f, 0.0f, Palette::panel, 0.0f, (float) top.getBottom(), false));
    g.fillRect (top);
    g.setGradientFill (ColourGradient (Palette::fireYellow, 0.0f, 0.0f, Palette::fireRed, (float) getWidth(), 0.0f, false));
    g.fillRect (top.withTop (top.getBottom() - 2));

    if (logo.isValid())
        g.drawImage (logo, Rectangle<float> (8.0f, 3.0f, 50.0f, 50.0f), RectanglePlacement::centred);

    auto titleArea = Rectangle<float> (62.0f, 0.0f, 172.0f, 56.0f);
    GlyphArrangement ga;
    ga.addFittedText (Font (FontOptions (20.0f, Font::bold)), "BACKQUALIZER", titleArea.getX(), 16.0f, titleArea.getWidth(), 26.0f, Justification::left, 1, 1.0f);
    Path p; ga.createPath (p);
    g.setGradientFill (ColourGradient (Palette::fireYellow, 0.0f, 16.0f, Palette::fireRed, 0.0f, 42.0f, false));
    g.fillPath (p);

    if (engine.getTracks().empty())
    {
        g.setColour (Palette::textDim);
        g.setFont (FontOptions (16.0f));
        g.drawText ("Nessuna traccia - premi \"+ Traccia\" per iniziare",
                    viewport.getBounds(), Justification::centred);
    }
}

void MainComponent::resized()
{
    auto r = getLocalBounds();
    auto top = r.removeFromTop (56).reduced (10, 12);

    top.removeFromLeft (236);
    for (auto* b : { &newButton, &openButton, &saveButton, &saveAsButton })
    {
        b->setBounds (top.removeFromLeft (b == &saveAsButton ? 120 : 70));
        top.removeFromLeft (6);
    }
    top.removeFromLeft (14);
    addTrackButton.setBounds (top.removeFromLeft (90));
    top.removeFromLeft (6);
    audioButton.setBounds (top.removeFromLeft (80));
    top.removeFromLeft (6);
    pluginsButton.setBounds (top.removeFromLeft (80));
    top.removeFromLeft (6);
    presetButton.setBounds (top.removeFromLeft (80));
    top.removeFromLeft (6);
    testButton.setBounds (top.removeFromLeft (80));
    top.removeFromLeft (6);
    apoButton.setBounds (top.removeFromLeft (84));

    zoomButton.setBounds (top.removeFromRight (56));
    top.removeFromRight (6);
    cpuLabel.setBounds (top.removeFromRight (170).expanded (0, 6));
    statusLabel.setBounds (top);
    statusLabel.setVisible (top.getWidth() >= 150);   // se non ci sta, si legge nel tooltip di CPU/latenza

    if (masterRow != nullptr)
        masterRow->setBounds (r.removeFromBottom (jmin (masterRow->getPreferredHeight() - 4, r.getHeight() / 2)).reduced (6, 2));

    viewport.setBounds (r.reduced (6, 6));
    repaint();

    const int minW = 1340;
    const int contentW = jmax (minW, viewport.getMaximumVisibleWidth());
    int y = 0;
    for (auto* row : rows)
    {
        const int h = row->getPreferredHeight();
        row->setBounds (0, y, contentW, h);
        y += h;
    }
    trackList.setSize (contentW, y);
}

//==============================================================================
void MainComponent::rebuildRows()
{
    rows.clear();
    for (auto& t : engine.getTracks())
        trackList.addAndMakeVisible (rows.add (new TrackRow (*this, *t)));

    if (masterRow == nullptr)
    {
        masterRow = std::make_unique<TrackRow> (*this, engine.getMaster());
        addAndMakeVisible (*masterRow);
    }
    else
    {
        masterRow->refreshRouting();
        masterRow->rebuildFx();
    }

    resized();
    repaint();
    updateTitle();
}

void MainComponent::refreshRouting()
{
    for (auto* r : rows) r->refreshRouting();
    if (masterRow) masterRow->refreshRouting();
}

std::vector<Route> MainComponent::fillRouteBox (ComboBox& box, RouteKind kind)
{
    box.clear (dontSendNotification);
    std::vector<Route> opts;
    auto add = [&] (const String& text, Route r) { opts.push_back (r); box.addItem (text, (int) opts.size()); };

    const bool input = kind == RouteKind::input;
    if (input) add ("Nessun ingresso", { "", -1, false });
    if (kind == RouteKind::trackOutput) add ("Master", { AudioEngine::masterBus, 0, true });

    auto setup = deviceManager.getAudioDeviceSetup();
    const String mainName = input ? setup.inputDeviceName : setup.outputDeviceName;
    const String p = input ? "In " : "Out ";

    if (auto* dev = deviceManager.getCurrentAudioDevice())
    {
        auto names  = input ? dev->getInputChannelNames() : dev->getOutputChannelNames();
        auto active = input ? dev->getActiveInputChannels() : dev->getActiveOutputChannels();
        if (! names.isEmpty())
        {
            box.addSectionHeading (mainName.isNotEmpty() ? mainName : String ("Dispositivo principale"));
            for (int c = 0; c + 1 < names.size(); ++c)
                if (active[c] && active[c + 1])
                    add (p + String (c + 1) + "+" + String (c + 2) + " (stereo)", { "", c, true });
            for (int c = 0; c < names.size(); ++c)
                if (active[c])
                    add (p + String (c + 1) + " (mono)" + (names[c].isNotEmpty() ? "  " + names[c] : String()), { "", c, false });
        }
    }

    // tutti i dispositivi: prima quelli del driver attuale, poi quelli di Windows (es. il cavo virtuale VB-Audio
    // quando la scheda principale usa ASIO)
    StringArray listed;
    listed.add (mainName);
    for (auto* type : auxDeviceTypes())
    {
        for (auto& name : type->getDeviceNames (input))
        {
            if (listed.contains (name)) continue;
            listed.add (name);
            String shown = name;
            if (! input && name.containsIgnoreCase ("CABLE Input"))
                shown = name + "  ->  CABLE Output";
            box.addSectionHeading (shown);
            const String shortName = name.upToFirstOccurrenceOf (" (", false, false);
            add (shortName + "  " + p + "1+2", { name, 0, true });
            add (shortName + "  " + p + "1", { name, 0, false });
            add (shortName + "  " + p + "2", { name, 1, false });
        }
    }
    return opts;
}

juce::Array<juce::AudioIODeviceType*> MainComponent::auxDeviceTypes()
{
    Array<AudioIODeviceType*> result;
    auto* current = deviceManager.getCurrentDeviceTypeObject();
    if (current != nullptr) result.add (current);
    // "Windows Audio" condiviso e' il modo piu' compatibile per affiancare un secondo dispositivo
    // ordine di preferenza: bassa latenza condivisa, poi condivisa normale, DirectSound; l'esclusiva per ultima
    // (bloccherebbe il dispositivo per gli altri programmi, es. Discord che legge CABLE Output)
    for (auto* order : { "Windows Audio (Low Latency Mode)", "Windows Audio", "DirectSound", "Windows Audio (Exclusive Mode)", "ASIO" })
        for (auto* t : deviceManager.getAvailableDeviceTypes())
            if (t != current && t->getTypeName() == order && ! result.contains (t))
            {
                if (! scannedTypes.contains (t)) { t->scanForDevices(); scannedTypes.add (t); }
                result.add (t);
            }
    return result;
}

juce::Array<juce::AudioIODeviceType*> MainComponent::findTypesFor (const String& name, bool input)
{
    Array<AudioIODeviceType*> r;
    for (auto* t : auxDeviceTypes())
        if (t->getDeviceNames (input).contains (name))
            r.add (t);
    return r;
}

void MainComponent::setRoute (Track& t, bool input, const Route& r)
{
    (input ? t.inRoute : t.outRoute) = r;
    MessageManager::callAsync ([safe = Component::SafePointer<MainComponent> (this)]
    {
        if (safe != nullptr) safe->resolveRouting (false);
    });
}

void MainComponent::resolveRouting (bool forceReopen)
{
    auto setup = deviceManager.getAudioDeviceSetup();
    auto* type = deviceManager.getCurrentDeviceTypeObject();
    auto* dev = deviceManager.getCurrentAudioDevice();
    const double sr = dev != nullptr ? dev->getCurrentSampleRate() : 48000.0;
    const int bs = dev != nullptr ? dev->getCurrentBufferSizeSamples() : 512;

    std::vector<std::unique_ptr<AuxDevice>> old = std::move (auxDevices);
    auxDevices.clear();
    StringArray errors;

    auto getAux = [&] (const String& name, bool input) -> AuxDevice*
    {
        for (auto& a : auxDevices) if (a->name == name && a->isInput == input) return a.get();
        if (! forceReopen)
            for (auto& a : old)
                if (a != nullptr && a->name == name && a->isInput == input && a->isOpen())
                {
                    auxDevices.push_back (std::move (a));
                    return auxDevices.back().get();
                }
        if (type == nullptr || dev == nullptr) return nullptr;
        auto a = std::make_unique<AuxDevice> (name, input);
        String err = "dispositivo non trovato";
        for (auto* devType : findTypesFor (name, input))   // se un driver rifiuta il dispositivo prova il successivo
            if ((err = a->open (*devType, sr, bs)).isEmpty())
                break;
        if (err.isNotEmpty()) { errors.addIfNotAlreadyThere (name + ": " + err); return nullptr; }
        auxDevices.push_back (std::move (a));
        return auxDevices.back().get();
    };

    auto resolve = [&] (Track& t)
    {
        AuxDevice* ai = nullptr;
        AuxDevice* ao = nullptr;
        bool inMain = false, outMain = false;

        if (! t.isMaster && t.inRoute.channel >= 0)
        {
            if (t.inRoute.device.isEmpty() || t.inRoute.device == setup.inputDeviceName) inMain = true;
            else ai = getAux (t.inRoute.device, true);
        }
        if (t.isMaster || t.outRoute.device != AudioEngine::masterBus)
        {
            if (t.outRoute.device.isEmpty() || t.outRoute.device == setup.outputDeviceName) outMain = true;
            else ao = getAux (t.outRoute.device, false);
        }
        engine.applyRouting (t, ai, ao, inMain, outMain);
    };

    for (auto& t : engine.getTracks()) resolve (*t);
    resolve (engine.getMaster());

    std::vector<AuxDevice*> raw;
    for (auto& a : auxDevices) raw.push_back (a.get());
    engine.setAuxDevices (raw);
    old.clear();   // chiude i dispositivi non più usati (il motore non li referenzia più)

    if (! errors.isEmpty())
        showWarnings ("Dispositivo audio non disponibile", errors);
}

void MainComponent::addTrack()
{
    const int index = (int) engine.getTracks().size();
    engine.addTrack ("Traccia " + String (++trackCounter), Palette::trackColour (index));
    resolveRouting (false);
    rebuildRows();
    viewport.setViewPosition (0, trackList.getHeight());
}

bool MainComponent::trackExists (const Track* t) const
{
    if (t == &engine.getMaster()) return true;
    for (auto& x : engine.getTracks())
        if (x.get() == t) return true;
    return false;
}

void MainComponent::removeTrack (Track& t)
{
    MessageManager::callAsync ([safe = Component::SafePointer<MainComponent> (this), tp = &t]
    {
        if (safe == nullptr || ! safe->trackExists (tp)) return;
        safe->rows.clear();   // le righe fanno riferimento alla traccia: eliminale prima
        safe->closeWindowsFor (*tp);
        safe->engine.removeTrack (tp);
        safe->rebuildRows();
    });
}

void MainComponent::moveTrack (Track& t, int delta)
{
    engine.moveTrack (&t, delta);
    MessageManager::callAsync ([safe = Component::SafePointer<MainComponent> (this)]
    {
        if (safe != nullptr) safe->rebuildRows();
    });
}

//==============================================================================
void MainComponent::showAddPluginMenu (Track& track, Component& target)
{
    auto types = knownPlugins.getTypes();
    types.removeIf ([] (const PluginDescription& d) { return d.isInstrument; });

    PopupMenu m;
    const auto internalFx = AuditionFx::allDescriptions();
    {
        PopupMenu sub;
        for (int i = 0; i < internalFx.size(); ++i)
            sub.addItem (1 + i, internalFx.getReference (i).name);
        m.addSubMenu ("Effetti Audition (integrati)", sub);
        m.addSeparator();
    }
    if (types.isEmpty())
    {
        m.addItem (-1, "Nessun plugin trovato: apri Gestione plugin e premi \"Scansiona\"", true);
    }
    else
    {
        KnownPluginList::addToMenu (m, types, KnownPluginList::sortByManufacturer);
        m.addSeparator();
        m.addItem (-1, "Gestione plugin...");
    }

    auto* trackPtr = &track;
    m.showMenuAsync (PopupMenu::Options().withTargetComponent (&target),
                     [this, types, internalFx, trackPtr] (int result)
    {
        if (result == -1) { showPluginManager(); return; }
        PluginDescription chosen;
        if (result >= 1 && result <= internalFx.size())
            chosen = internalFx.getReference (result - 1);
        else
        {
            const int index = KnownPluginList::getIndexChosenByMenu (types, result);
            if (index < 0) return;
            chosen = types.getReference (index);
        }

        if (! trackExists (trackPtr)) return;   // eliminata nel frattempo

        String error;
        auto* slot = engine.addPlugin (*trackPtr, chosen, error);
        if (slot == nullptr)
        {
            AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "Plugin", "Impossibile caricare il plugin:\n" + error);
            return;
        }
        rebuildRows();
        openPluginWindow (*slot, trackPtr->name);
    });
}

void MainComponent::showSlotMenu (Track& track, PluginSlot& slot, Component& target)
{
    PopupMenu m;
    m.addItem (1, "Apri editor");
    m.addItem (2, "Bypass", true, slot.bypassed.load());
    m.addSeparator();
    m.addItem (3, "Sposta su");
    m.addItem (4, "Sposta giu'");
    m.addSeparator();
    m.addItem (6, "Importa preset (.fxp / .vstpreset / .bmpreset)...");
    m.addItem (7, "Esporta preset...");
    m.addSeparator();
    m.addItem (5, "Rimuovi");

    auto* trackPtr = &track;
    auto* slotPtr = &slot;
    m.showMenuAsync (PopupMenu::Options().withTargetComponent (&target), [this, trackPtr, slotPtr] (int r)
    {
        if (r == 0 || ! trackExists (trackPtr)) return;
        if (r == 1) { openPluginWindow (*slotPtr, trackPtr->name); return; }
        if (r == 2) slotPtr->bypassed = ! slotPtr->bypassed.load();
        if (r == 3) engine.movePlugin (*trackPtr, slotPtr, -1);
        if (r == 4) engine.movePlugin (*trackPtr, slotPtr, 1);
        if (r == 5) { closeWindowFor (*slotPtr); engine.removePlugin (*trackPtr, slotPtr); }
        if (r == 6)
        {
            launchChooser ("Importa preset plugin", "*.fxp;*.fxb;*.vstpreset;*.bmpreset;*.txt", false, {}, [this, trackPtr, slotPtr] (const File& f)
            {
                if (! trackExists (trackPtr) || slotPtr->instance == nullptr) return;
                if (auto* apo = dynamic_cast<AuditionFx::ApoEQ*> (slotPtr->instance.get()))
                {
                    showWarnings ("Equalizer APO", apo->importFile (f));
                    return;
                }
                if (! PresetIO::loadPluginPreset (*slotPtr->instance, f))
                    showWarnings ("Preset", { "Impossibile caricare " + f.getFileName() + " in " + slotPtr->description.name });
            });
            return;
        }
        if (r == 7)
        {
            auto ext = PresetIO::presetExtensionFor (*slotPtr->instance);
            launchChooser ("Esporta preset plugin", "*" + ext + ";*.bmpreset", true, slotPtr->description.name + ext, [this, trackPtr, slotPtr] (const File& f)
            {
                if (! trackExists (trackPtr) || slotPtr->instance == nullptr) return;
                if (! PresetIO::savePluginPreset (*slotPtr->instance, f))
                    showWarnings ("Preset", { "Impossibile salvare il preset di " + slotPtr->description.name });
            });
            return;
        }
        rebuildRows();
    });
}

void MainComponent::openPluginWindow (PluginSlot& slot, const String& trackName)
{
    for (auto* w : pluginWindows)
    {
        if (&w->slot == &slot)
        {
            w->setMinimised (false);
            w->toFront (true);
            return;
        }
    }

    pluginWindows.add (new PluginWindow (slot, slot.description.name + "  -  " + trackName,
                                         [this] (PluginWindow* w) { pluginWindows.removeObject (w); }));
}

void MainComponent::closeWindowFor (PluginSlot& slot)
{
    for (int i = pluginWindows.size(); --i >= 0;)
        if (&pluginWindows[i]->slot == &slot)
            pluginWindows.remove (i);
}

void MainComponent::closeWindowsFor (Track& t)
{
    for (auto& s : t.plugins)
        closeWindowFor (*s);
}

//==============================================================================
void MainComponent::showPluginManager()
{
    if (pluginManagerWindow != nullptr)
    {
        pluginManagerWindow->toFront (true);
        return;
    }

    auto* list = new PluginManagerPanel (formatManager, knownPlugins,
                                         getAppDataFolder().getChildFile ("ScanCrash.txt"),
                                         appProperties.getUserSettings());
    pluginManagerWindow = std::make_unique<SimpleWindow> ("Gestione plugin VST / VST3", list,
        [this] { MessageManager::callAsync ([this] { pluginManagerWindow.reset(); }); });
}

void MainComponent::showAudioSettings()
{
    if (audioSettingsWindow != nullptr)
    {
        audioSettingsWindow->toFront (true);
        return;
    }

    auto* sel = new AudioDeviceSelectorComponent (deviceManager, 0, 16, 0, 16, false, false, true, false);
    sel->setSize (560, 480);
    audioSettingsWindow = std::make_unique<SimpleWindow> ("Impostazioni audio", sel,
        [this] { MessageManager::callAsync ([this] { audioSettingsWindow.reset(); }); });
}

//==============================================================================
void MainComponent::changeListenerCallback (ChangeBroadcaster* source)
{
    auto* settings = appProperties.getUserSettings();

    if (source == &knownPlugins)
    {
        if (auto xml = knownPlugins.createXml())
            settings->setValue ("knownPlugins", xml.get());
        appProperties.saveIfNeeded();
        return;
    }

    if (source == &deviceManager)
    {
        if (auto xml = deviceManager.createStateXml())
            settings->setValue ("audioDevice", xml.get());
        appProperties.saveIfNeeded();

        if (auto* d = deviceManager.getCurrentAudioDevice())
        {
            auto setup = deviceManager.getAudioDeviceSetup();
            String in = setup.inputDeviceName.isNotEmpty() ? setup.inputDeviceName : String ("-");
            String out = setup.outputDeviceName.isNotEmpty() ? setup.outputDeviceName : String ("-");
            statusLabel.setText (d->getTypeName() + "  |  In: " + in + "  |  Out: " + out + "  |  "
                                 + String (d->getCurrentSampleRate() / 1000.0, 1) + " kHz  "
                                 + String (d->getCurrentBufferSizeSamples()) + " smp  ("
                                 + String (1000.0 * (d->getInputLatencyInSamples() + d->getOutputLatencyInSamples()
                                                     + d->getCurrentBufferSizeSamples())
                                           / jmax (1.0, d->getCurrentSampleRate()), 1) + " ms)",
                                 dontSendNotification);
        }
        else
        {
            statusLabel.setText ("Nessun dispositivo audio - clicca \"Audio...\"", dontSendNotification);
        }

        auto* d = deviceManager.getCurrentAudioDevice();
        const double sr = d != nullptr ? d->getCurrentSampleRate() : 0.0;
        const int bs = d != nullptr ? d->getCurrentBufferSizeSamples() : 0;
        const String typeName = d != nullptr ? d->getTypeName() : String();
        const bool changed = sr != lastSampleRate || bs != lastBlockSize || typeName != lastTypeName;
        lastSampleRate = sr; lastBlockSize = bs; lastTypeName = typeName;
        resolveRouting (changed);
        refreshRouting();
    }
}

void MainComponent::timerCallback()
{
    for (auto* r : rows) r->updateMeter();
    if (masterRow) masterRow->updateMeter();

    static int counter = 0;
    if (++counter % 15 == 0)
    {
        const float d = engine.lrMaxDiff.exchange (0.0f);
        const float p = engine.lrPeak.exchange (0.0f);
        String lr;
        Colour c = Palette::textDim;
        if (p < 1.0e-4f)                { lr = "L/R: silenzio"; }
        else if (d <= p * 1.0e-5f)      { lr = "L/R identici"; c = Colour (0xff5ad15a); }
        else                            { lr = "L/R diversi (" + String (Decibels::gainToDecibels (d / p), 0) + " dB)"; c = Palette::fireOrange; }
        String latText;
        if (auto* dev = deviceManager.getCurrentAudioDevice())
        {
            const double sr = dev->getCurrentSampleRate();
            const int bs = dev->getCurrentBufferSizeSamples();
            const int io = dev->getInputLatencyInSamples() + dev->getOutputLatencyInSamples();
            int worst = 0;
            for (auto& t : engine.getTracks())
            {
                int l = 0;
                for (auto& s : t->plugins) if (s->instance != nullptr && ! s->bypassed.load()) l += s->instance->getLatencySamples();
                worst = jmax (worst, l);
            }
            for (auto& s : engine.getMaster().plugins) if (s->instance != nullptr && ! s->bypassed.load()) worst += s->instance->getLatencySamples();
            if (sr > 0)
            {
                const double ms = (io + bs + worst) * 1000.0 / sr;
                latText = "  Lat. " + String (ms, 1) + " ms";
                cpuLabel.setTooltip (statusLabel.getText() + "\n\n" + "Latenza totale stimata (ingresso -> uscita): " + String (ms, 1) + " ms\n"
                                     "  scheda audio (driver + buffer " + String (bs) + "): " + String ((io + bs) * 1000.0 / sr, 1) + " ms\n"
                                     "  plugin (catena peggiore): " + String (worst * 1000.0 / sr, 1) + " ms\n"
                                     "Per ridurla: driver ASIO con buffer piccolo (64-128) e plugin a latenza zero.");
            }
        }
        cpuLabel.setText ("CPU " + String (deviceManager.getCpuUsage() * 100.0, 1) + "%" + latText + "\n" + lr, dontSendNotification);
        cpuLabel.setColour (Label::textColourId, c);
    }
}

void MainComponent::updateTitle()
{
    if (auto* w = findParentComponentOfClass<DocumentWindow>())
        w->setName ("BACKQUALIZER" + (currentFile.existsAsFile() ? "  -  " + currentFile.getFileNameWithoutExtension() : String()));
}

//==============================================================================
PluginDescription MainComponent::resolveDescription (const PluginDescription& d) const
{
    if (File (d.fileOrIdentifier).exists() || ! File::isAbsolutePath (d.fileOrIdentifier))
        return d;

    for (auto& k : knownPlugins.getTypes())
        if (k.pluginFormatName == d.pluginFormatName && k.name == d.name && k.manufacturerName == d.manufacturerName)
            return k;

    return d;
}

bool MainComponent::loadFromFile (const File& f, bool showErrors)
{
    if (! f.existsAsFile()) return false;

    auto xml = XmlDocument::parse (f);
    if (xml == nullptr || ! xml->hasTagName ("BACKMULTITRACK_LIVE"))
    {
        if (showErrors)
            AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "Apri", "File non valido:\n" + f.getFullPathName());
        return false;
    }

    pluginWindows.clear();
    auto errors = engine.loadState (*xml, [this] (const PluginDescription& d) { return resolveDescription (d); },
                                    [] (int i) { return Palette::trackColour (i); });
    trackCounter = (int) engine.getTracks().size();
    resolveRouting (false);
    rebuildRows();

    if (! errors.isEmpty())
        AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "Alcuni plugin non sono stati caricati",
                                          errors.joinIntoString ("\n"));
    return true;
}

bool MainComponent::saveToFile (const File& f)
{
    auto xml = engine.createState();
    return xml->writeTo (f);
}

void MainComponent::newProject()
{
    AlertWindow::showOkCancelBox (MessageBoxIconType::QuestionIcon, "Nuovo progetto",
        "Vuoi chiudere il progetto attuale e iniziarne uno nuovo?\nLe modifiche non salvate andranno perse.",
        "Nuovo", "Annulla", nullptr,
        ModalCallbackFunction::create ([this] (int r)
        {
            if (r == 0) return;
            pluginWindows.clear();
            engine.clearAll();
            trackCounter = 0;
            currentFile = File();
            addTrack();
            rebuildRows();
        }));
}

void MainComponent::openProject()
{
    chooser = std::make_unique<FileChooser> ("Apri progetto", currentFile.existsAsFile() ? currentFile : File::getSpecialLocation (File::userDocumentsDirectory), "*.bmlive");
    chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& fc)
    {
        auto f = fc.getResult();
        if (f == File()) return;
        if (loadFromFile (f, true))
        {
            currentFile = f;
            updateTitle();
        }
    });
}

void MainComponent::saveProject (bool saveAs)
{
    if (! saveAs && currentFile != File())
    {
        if (! saveToFile (currentFile))
            AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "Salva", "Impossibile salvare il file.");
        return;
    }

    chooser = std::make_unique<FileChooser> ("Salva progetto",
                                             currentFile != File() ? currentFile : File::getSpecialLocation (File::userDocumentsDirectory).getChildFile ("Progetto.bmlive"),
                                             "*.bmlive");
    chooser->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::canSelectFiles | FileBrowserComponent::warnAboutOverwriting,
                          [this] (const FileChooser& fc)
    {
        auto f = fc.getResult();
        if (f == File()) return;
        f = f.withFileExtension ("bmlive");
        if (saveToFile (f))
        {
            currentFile = f;
            updateTitle();
        }
        else
        {
            AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "Salva", "Impossibile salvare il file.");
        }
    });
}

//==============================================================================
//  Preset e compatibilità Adobe Audition
//==============================================================================
void MainComponent::launchChooser (const String& title, const String& patterns, bool save,
                                   const String& defaultName, std::function<void (const File&)> onChosen)
{
    auto start = File::getSpecialLocation (File::userDocumentsDirectory);
    if (defaultName.isNotEmpty()) start = start.getChildFile (File::createLegalFileName (defaultName));
    chooser = std::make_unique<FileChooser> (title, start, patterns);
    auto flags = (save ? FileBrowserComponent::saveMode | FileBrowserComponent::warnAboutOverwriting
                       : FileBrowserComponent::openMode) | FileBrowserComponent::canSelectFiles;
    chooser->launchAsync (flags, [onChosen] (const FileChooser& fc)
    {
        auto f = fc.getResult();
        if (f != File()) onChosen (f);
    });
}

void MainComponent::showWarnings (const String& title, const StringArray& lines)
{
    if (lines.isEmpty()) return;
    AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, title, lines.joinIntoString ("\n"));
}

void MainComponent::showPresetMenu()
{
    PopupMenu m;
    m.addSectionHeader ("Adobe Audition");
    m.addItem (1, "Importa sessione Audition (.sesx)...");
    m.addItem (2, "Esporta progetto come sessione Audition (.sesx)...");
    m.addSectionHeader ("BACKQUALIZER");
    m.addItem (3, "Apri progetto (.bmlive)...");
    m.addItem (4, "Salva progetto con nome (.bmlive)...");
    m.addSeparator();
    m.addItem (5, "Suggerimento: preset catena FX -> clic destro sul nome della traccia", false);
    m.addItem (6, "Suggerimento: preset di un plugin -> clic destro sullo slot FX", false);

    m.showMenuAsync (PopupMenu::Options().withTargetComponent (&presetButton), [this] (int r)
    {
        if (r == 1) launchChooser ("Importa sessione Audition", "*.sesx", false, {}, [this] (const File& f) { importAuditionSession (f); });
        if (r == 2) launchChooser ("Esporta per Audition", "*.sesx", true, "BACKQUALIZER.sesx", [this] (const File& f) { exportAuditionSession (f.withFileExtension ("sesx")); });
        if (r == 3) openProject();
        if (r == 4) saveProject (true);
    });
}

void MainComponent::showChainPresetMenu (Track& track, Component& target)
{
    PopupMenu m;
    m.addItem (1, "Importa catena FX (.bmfx o traccia da sessione Audition .sesx)...");
    m.addItem (2, "Esporta catena FX (.bmfx)...");
    m.addItem (3, "Esporta catena FX per Audition (.sesx)...");
    m.addSeparator();
    m.addItem (5, "Importa preset Equalizer APO (.txt)...");
    m.addSeparator();
    m.addItem (4, "Svuota catena FX");

    auto* tp = &track;
    m.showMenuAsync (PopupMenu::Options().withTargetComponent (&target), [this, tp] (int r)
    {
        if (! trackExists (tp)) return;
        if (r == 1) launchChooser ("Importa catena FX", "*.bmfx;*.sesx", false, {}, [this, tp] (const File& f) { if (trackExists (tp)) importChainInto (*tp, f); });
        if (r == 2) launchChooser ("Esporta catena FX", "*.bmfx", true, tp->name + ".bmfx", [this, tp] (const File& f) { if (trackExists (tp)) exportChain (*tp, f.withFileExtension ("bmfx")); });
        if (r == 3) launchChooser ("Esporta catena FX per Audition", "*.sesx", true, tp->name + ".sesx", [this, tp] (const File& f) { if (trackExists (tp)) exportChain (*tp, f.withFileExtension ("sesx")); });
        if (r == 5) importApoInto (*tp);
        if (r == 4)
        {
            closeWindowsFor (*tp);
            std::vector<PluginSlot*> slots;
            for (auto& s : tp->plugins) slots.push_back (s.get());
            for (auto* s : slots) engine.removePlugin (*tp, s);
            rebuildRows();
        }
    });
}

void MainComponent::importAuditionSession (const File& f)
{
    String error;
    auto tracks = PresetIO::readAuditionSession (f, error);
    if (tracks.empty()) { showWarnings ("Importa da Audition", { error.isNotEmpty() ? error : "Nessuna traccia trovata" }); return; }

    pluginWindows.clear();
    rows.clear();
    engine.clearAll();
    trackCounter = 0;

    StringArray warnings;
    const auto known = knownPlugins.getTypes();
    for (auto& at : tracks)
    {
        Track* t = nullptr;
        if (at.isMaster) t = &engine.getMaster();
        else
        {
            t = engine.addTrack (at.name.isNotEmpty() ? at.name : "Traccia " + String (trackCounter + 1), Palette::trackColour (trackCounter));
            ++trackCounter;
            t->solo = at.solo;
        }
        t->gainDb = at.gainDb;
        t->pan = at.pan;
        t->mute = at.mute;
        for (auto& w : PresetIO::loadAuditionRack (engine, *t, at, known))
            warnings.add ((at.isMaster ? String ("Master") : at.name) + " - " + w);
    }

    currentFile = File();
    resolveRouting (false);
    rebuildRows();
    if (! warnings.isEmpty()) showWarnings ("Sessione Audition importata (con avvisi)", warnings);
    else AlertWindow::showMessageBoxAsync (MessageBoxIconType::InfoIcon, "Importa da Audition",
                                           "Importate " + String ((int) tracks.size()) + " tracce da " + f.getFileName()
                                           + ".\nScegli ora gli ingressi e le uscite di ogni traccia.");
}

void MainComponent::importChainInto (Track& track, const File& f)
{
    if (f.hasFileExtension ("sesx"))
    {
        String error;
        auto tracks = PresetIO::readAuditionSession (f, error);
        std::vector<PresetIO::AuditionTrack> withFx;
        for (auto& t : tracks) if (! t.slots.empty()) withFx.push_back (t);
        if (withFx.empty()) { showWarnings ("Importa catena FX", { error.isNotEmpty() ? error : "La sessione non contiene effetti" }); return; }

        auto apply = [this, tp = &track, withFx] (int index)
        {
            if (! trackExists (tp) || index < 0 || index >= (int) withFx.size()) return;
            auto warnings = PresetIO::loadAuditionRack (engine, *tp, withFx[(size_t) index], knownPlugins.getTypes());
            rebuildRows();
            showWarnings ("Catena FX importata (con avvisi)", warnings);
        };

        if (withFx.size() == 1) { apply (0); return; }

        PopupMenu m;
        m.addSectionHeader ("Da quale traccia di Audition?");
        for (size_t i = 0; i < withFx.size(); ++i)
            m.addItem ((int) i + 1, (withFx[i].isMaster ? String ("Mix (master)") : withFx[i].name) + "  (" + String ((int) withFx[i].slots.size()) + " effetti)");
        m.showMenuAsync (PopupMenu::Options(), [apply] (int r) { apply (r - 1); });
        return;
    }

    auto xml = XmlDocument::parse (f);
    if (xml == nullptr || ! xml->hasTagName ("BMLIVE_FXCHAIN")) { showWarnings ("Importa catena FX", { "File non valido" }); return; }
    auto warnings = PresetIO::loadChainXml (engine, track, *xml, [this] (const PluginDescription& d) { return resolveDescription (d); });
    rebuildRows();
    showWarnings ("Catena FX importata (con avvisi)", warnings);
}

void MainComponent::exportChain (Track& track, const File& f)
{
    if (f.hasFileExtension ("sesx"))
    {
        StringArray warnings;
        if (! PresetIO::writeAuditionSession (f, engine, { &track }, false, warnings))
            warnings.insert (0, "Impossibile scrivere il file");
        showWarnings ("Esporta per Audition", warnings);
        return;
    }
    if (! PresetIO::chainToXml (track)->writeTo (f))
        showWarnings ("Esporta catena FX", { "Impossibile scrivere il file" });
}

void MainComponent::exportAuditionSession (const File& f)
{
    std::vector<const Track*> list;
    for (auto& t : engine.getTracks()) list.push_back (t.get());
    StringArray warnings;
    if (! PresetIO::writeAuditionSession (f, engine, list, true, warnings))
        warnings.insert (0, "Impossibile scrivere il file");
    if (warnings.isEmpty())
        AlertWindow::showMessageBoxAsync (MessageBoxIconType::InfoIcon, "Esporta per Audition", "Sessione salvata: " + f.getFullPathName());
    else
        showWarnings ("Esporta per Audition (con avvisi)", warnings);
}

void MainComponent::removeSlot (Track& track, PluginSlot* slot)
{
    if (! trackExists (&track)) return;
    closeWindowFor (*slot);
    engine.removePlugin (track, slot);
    rebuildRows();
}

void MainComponent::importApoInto (Track& track)
{
    auto* tp = &track;
    launchChooser ("Importa preset Equalizer APO", "*.txt;*.cfg", false, {}, [this, tp] (const File& f)
    {
        if (trackExists (tp)) importApoFile (*tp, f, false);
    });
}

void MainComponent::importApoFile (Track& track, const File& f, bool replaceExisting)
{
    AuditionFx::ApoEQ* apo = nullptr;
    if (replaceExisting)
        for (auto& s : track.plugins)
            if (auto* a = dynamic_cast<AuditionFx::ApoEQ*> (s->instance.get())) { apo = a; break; }

    if (apo == nullptr)
    {
        String err;
        auto* slot = engine.addPlugin (track, AuditionFx::describe (AuditionFx::infos()[4]), err);
        if (slot == nullptr) { showWarnings ("Equalizer APO", { err }); return; }
        apo = dynamic_cast<AuditionFx::ApoEQ*> (slot->instance.get());
    }
    auto warnings = apo->importFile (f);
    track.fxExpanded = true;
    rebuildRows();
    showWarnings ("Equalizer APO: " + f.getFileName() + " (avvisi)", warnings);
}

void MainComponent::showApoPanel()
{
    if (apoWindow != nullptr) { apoWindow->toFront (true); return; }
    apoWindow = std::make_unique<SimpleWindow> ("Importa da Equalizer APO", new ApoImportPanel (*this, appProperties.getUserSettings()),
        [this] { MessageManager::callAsync ([this] { apoWindow.reset(); }); });
}

bool MainComponent::isInterestedInFileDrag (const StringArray& files)
{
    for (auto& f : files)
        if (f.endsWithIgnoreCase (".txt") || f.endsWithIgnoreCase (".sesx") || f.endsWithIgnoreCase (".bmlive")) return true;
    return false;
}

void MainComponent::filesDropped (const StringArray& files, int x, int y)
{
    // trova la traccia sotto il punto di rilascio
    Track* target = nullptr;
    const auto pos = Point<int> (x, y);
    for (auto* row : rows)
        if (row->getScreenBounds().contains (localPointToGlobal (pos))) target = &row->track;
    if (masterRow != nullptr && masterRow->getScreenBounds().contains (localPointToGlobal (pos))) target = &masterRow->track;

    for (auto& path : files)
    {
        File f (path);
        if (f.hasFileExtension ("sesx")) { importAuditionSession (f); return; }
        if (f.hasFileExtension ("bmlive")) { loadFromFile (f, true); return; }
        if (f.hasFileExtension ("txt"))
        {
            if (target == nullptr)
            {
                if (engine.getTracks().empty()) addTrack();
                target = engine.getTracks().front().get();
            }
            importApoFile (*target, f, false);
        }
    }
}

float MainComponent::getSavedZoom()
{
    auto* s = appProperties.getUserSettings();
    return s != nullptr ? (float) s->getDoubleValue ("uiZoom", 1.0) : 1.0f;
}

void MainComponent::saveZoom (float z)
{
    if (auto* s = appProperties.getUserSettings()) s->setValue ("uiZoom", (double) z);
    zoomButton.setButtonText (String (roundToInt (z * 100.0f)) + "%");
}

void MainComponent::showZoomMenu()
{
    auto* sc = findParentComponentOfClass<ScaledContent>();
    if (sc == nullptr) return;
    PopupMenu m;
    const int cur = roundToInt (sc->getZoom() * 100.0f);
    for (int z : { 70, 80, 90, 100, 110, 125, 150, 175, 200 })
        m.addItem (z, String (z) + "%", true, z == cur);
    m.addSeparator();
    m.addItem (1, "Scorciatoie: Ctrl +  /  Ctrl -  /  Ctrl 0", false);
    m.showMenuAsync (PopupMenu::Options().withTargetComponent (&zoomButton), [sc = Component::SafePointer<ScaledContent> (sc)] (int r)
    {
        if (sc != nullptr && r >= 50) sc->setZoom ((float) r / 100.0f);
    });
}
