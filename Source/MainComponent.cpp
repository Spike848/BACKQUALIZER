// Implementazione di MainComponent e TrackRow (unita' di compilazione separata da Main.cpp)
#include "MainComponent.h"
#include "ApoImportPanel.h"

namespace
{
    struct HeldTrack
    {
        std::unique_ptr<Track> t;
        ~HeldTrack() { if (t != nullptr) AudioEngine::disposeTrack (std::move (t)); }
    };
    struct HeldSlot
    {
        std::unique_ptr<PluginSlot> s;
        int index = 0, owner = 0;
        ~HeldSlot() { if (s != nullptr) s->release(); }
    };
}


using namespace juce;

//==============================================================================
//  TrackRow
//==============================================================================
TrackRow::TrackRow (MainComponent& ownerIn, Track& trackIn)
    : track (trackIn), owner (ownerIn)
{
    nameLabel.setText (track.name, dontSendNotification);
    nameLabel.setFont (FontOptions (14.0f, Font::bold));
    nameLabel.setEditable (! track.isMaster, ! track.isMaster, false);
    nameLabel.setTooltip (track.isMaster ? "Bus master" : "Doppio clic per rinominare");
    nameLabel.onTextChange = [this]
    {
        const auto before = track.name;
        const auto name = nameLabel.getText().trim();
        if (name.isEmpty() || name == before) { nameLabel.setText (before, dontSendNotification); return; }   // nome vuoto: si tiene il vecchio
        track.name = name;
        nameLabel.setText (name, dontSendNotification);
        updateTitles();
        owner.recordRename (track, before, track.name);
    };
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

    Ui::style (muteButton, "pill");
    Ui::style (soloButton, "pill");
    Ui::style (monoButton, "pill");
    muteButton.setClickingTogglesState (true);
    muteButton.setColour (TextButton::buttonOnColourId, Palette::mute);
    muteButton.getProperties().set ("bq.tint", (juce::int64) Palette::violet.getARGB());
    soloButton.getProperties().set ("bq.tint", (juce::int64) Palette::fireOrange.getARGB());
    muteButton.setColour (TextButton::textColourOnId, Colours::white);
    muteButton.setToggleState (track.mute, dontSendNotification);
    muteButton.setTooltip ("Mute");
    muteButton.onClick = [this] { const bool b = track.mute; track.mute = muteButton.getToggleState(); owner.recordValue (track, 2, b, track.mute); };
    addAndMakeVisible (muteButton);

    if (! track.isMaster)
    {
        soloButton.setClickingTogglesState (true);
        soloButton.setColour (TextButton::buttonOnColourId, Palette::solo);
        soloButton.setColour (TextButton::textColourOnId, Colours::black);
        soloButton.setToggleState (track.solo, dontSendNotification);
        soloButton.setTooltip ("Solo");
        soloButton.onClick = [this] { const bool b = track.solo; track.solo = soloButton.getToggleState(); owner.recordValue (track, 3, b, track.solo); };
        addAndMakeVisible (soloButton);

        monoButton.setClickingTogglesState (true);
        monoButton.setColour (TextButton::buttonOnColourId, Palette::fireRed);
        monoButton.setColour (TextButton::textColourOnId, Colours::white);
        monoButton.setToggleState (track.monoToStereo, dontSendNotification);
        monoButton.setTooltip ("MONO: solo l'ingresso diventa mono (es. microfono che entra solo da sinistra: arriva identico su entrambe le orecchie).\nGli effetti dopo restano liberi di lavorare in stereo (allargamento, vocoder, riverberi...).");
        monoButton.onClick = [this] { const bool b = track.monoToStereo; track.monoToStereo = monoButton.getToggleState(); owner.recordValue (track, 4, b, track.monoToStereo); };
        addAndMakeVisible (monoButton);

        Ui::style (removeButton, "ghost");
        Ui::icon (removeButton, "chev-down");
        removeButton.setColour (TextButton::textColourOffId, Palette::textDim);
        removeButton.getProperties().set ("bq.hover", (juce::int64) Palette::fireOrange.getARGB());
        removeButton.setTooltip ("Opzioni traccia: rinomina, sposta, preset, elimina");
        removeButton.onClick = [this] { showTrackMenu(); };
        addAndMakeVisible (removeButton);
    }

    fader.setSliderStyle (Slider::LinearVertical);
    fader.setTextBoxStyle (Slider::TextBoxBelow, false, 58, 18);
    fader.setRange (-60.0, 12.0, 0.1);
    fader.setSkewFactorFromMidPoint (-12.0);
    fader.setDoubleClickReturnValue (true, 0.0);
    fader.textFromValueFunction = [] (double v) { return v <= -60.0 ? String ("-inf dB") : String (v, 1) + " dB"; };
    fader.valueFromTextFunction = [this] (const String& s)
    {
        // "-3,5", "-inf", "inf dB": virgola come punto, infinito = silenzio, sempre dentro la scala del fader
        const auto t = s.trim().toLowerCase().replaceCharacter (',', '.');
        if (t.contains ("inf")) return fader.getMinimum();
        return jlimit (fader.getMinimum(), fader.getMaximum(), t.retainCharacters ("-0123456789.").getDoubleValue());
    };
    fader.setValue (track.gainDb, dontSendNotification);
    fader.updateText();
    fader.setTooltip ("Volume (doppio clic = 0 dB)");
    fader.onValueChange = [this] { const float b = track.gainDb; track.gainDb = (float) fader.getValue(); owner.recordValue (track, 0, b, track.gainDb); };
    addAndMakeVisible (fader);

    panKnob.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
    panKnob.setTextBoxStyle (Slider::TextBoxLeft, false, 36, 16);
    panKnob.setRange (-1.0, 1.0, 0.01);
    panKnob.setDoubleClickReturnValue (true, 0.0);
    panKnob.textFromValueFunction = [] (double v)
    {
        const int p = roundToInt (v * 100.0);
        return p == 0 ? String ("C") : (p < 0 ? "L" + String (-p) : "R" + String (p));
    };
    panKnob.valueFromTextFunction = [] (const String& s)
    {
        // "L50" / "R50" oppure un numero con segno ("-50" = L50)
        auto v = s.retainCharacters ("-0123456789.").getDoubleValue() / 100.0;
        return jlimit (-1.0, 1.0, s.containsIgnoreCase ("L") ? -std::abs (v) : v);
    };
    panKnob.setValue (track.pan, dontSendNotification);
    panKnob.updateText();
    panKnob.setTooltip ("Pan (doppio clic = centro)");
    panKnob.onValueChange = [this] { const float b = track.pan; track.pan = (float) panKnob.getValue(); owner.recordValue (track, 1, b, track.pan); };
    addAndMakeVisible (panKnob);

    // meter verticale accanto al fader (con scala e picco)
    dbMeter.setVertical (true);
    dbMeter.setTooltip ("Livello in dB: barre = picco, linea bianca = livello medio (RMS).\nIl numero e' il picco degli ultimi secondi (clic per azzerarlo).");
    addAndMakeVisible (dbMeter);

    addFxButton.setButtonText ({});
    Ui::icon (addFxButton, "plus");
    addFxButton.setTooltip ("Aggiungi un effetto: plugin VST/VST3 o effetti integrati");
    Ui::style (addFxButton, "ghost");
    addFxButton.setColour (TextButton::textColourOffId, Palette::textDim);
    addFxButton.getProperties().set ("bq.hover", (juce::int64) Palette::text.getARGB());
    addFxButton.onClick = [this] { owner.showAddPluginMenu (track, addFxButton); };
    Ui::style (addFxButton, "dashed");
    fxList.addAndMakeVisible (addFxButton);   // in fondo all'elenco degli effetti
    presetBox.setTooltip ("Preset: scegline uno per cambiare al volo tutta la catena effetti della traccia.\n"
                          "La libreria dei preset e' comune a tutte le tracce e a tutti i progetti.\n"
                          "Importa .bmfx, tracce da sessioni Audition (.sesx) o preset Equalizer APO (.txt), anche piu' file insieme.\n"
                          "Le modifiche fatte agli effetti restano nel preset quando passi a un altro.");
    presetBox.onChange = [this]
    {
        const int id = presetBox.getSelectedId();
        if (id <= 0) return;
        // il preset si risolve per nome: la cartella puo' cambiare prima che arrivi la chiamata asincrona
        const auto name = id < MainComponent::presetImport ? presetBox.getItemText (presetBox.indexOfItemId (id)) : String();
        presetBox.setSelectedId (presetActiveId, dontSendNotification);   // le azioni non restano selezionate
        auto* t = &track;
        // asincrono: cambiare preset ricostruisce le righe (e quindi questa ComboBox)
        MessageManager::callAsync ([safe = Component::SafePointer<MainComponent> (&owner), t, id, name]
        {
            if (safe != nullptr && safe->trackExists (t)) safe->handlePresetAction (*t, id, name);
        });
    };
    addAndMakeVisible (presetBox);

    fxToggle.setTooltip ("Apri/chiudi l'elenco degli effetti (accensione, ordine, rimozione)");
    Ui::style (fxToggle, "ghost");
    fxToggle.setColour (TextButton::textColourOffId, Palette::textDim);
    Ui::style (moreChip, "chip");
    moreChip.setColour (TextButton::buttonColourId, Palette::panelLight);
    moreChip.setColour (TextButton::textColourOffId, Palette::textDim);
    moreChip.setTooltip ("Mostra tutti gli effetti");
    moreChip.onLeftClick = moreChip.onRightClick = [this] { fxToggle.triggerClick(); };
    addChildComponent (moreChip);
    addAndMakeVisible (fxList);
    fxList.onScroll = [this] { layoutFx(); };
    setRepaintsOnMouseActivity (true);
    fxToggle.onClick = [this]
    {
        track.fxExpanded = ! track.fxExpanded;
        rebuildFx();
        owner.resized();
    };
    addAndMakeVisible (fxToggle);

    updateTitles();
    refreshRouting();
    rebuildFx();

    // i clic sui controlli della riga non rubano la tastiera: frecce, M, S, Canc restano scorciatoie
    // (un menu a tendina selezionato cambierebbe l'instradamento con le frecce)
    for (auto* ch : getChildren())
        if (ch != &nameLabel) ch->setMouseClickGrabsKeyboardFocus (false);
    setMouseClickGrabsKeyboardFocus (false);
    addMouseListener (&selector, true);
}

void TrackRow::SelectOnClick::mouseDown (const MouseEvent& e)
{
    if (! e.mods.isPopupMenu() || e.eventComponent == &row)
        row.owner.selectTrack (&row.track);
}

void TrackRow::openAddFx()
{
    owner.showAddPluginMenu (track, addFxButton);
}

void TrackRow::updateTitles()
{
    fader.setTitle ("Volume " + track.name);
    muteButton.setTitle ("Mute " + track.name);
    soloButton.setTitle ("Solo " + track.name);
    monoButton.setTitle ("Mono " + track.name);
    removeButton.setTitle ("Elimina traccia " + track.name);
    inBox.setTitle ("Ingresso " + track.name);
    outBox.setTitle ("Uscita " + track.name);
    panKnob.setTitle ("Bilanciamento " + track.name);
    presetBox.setTitle ("Preset " + track.name);
}

void TrackRow::refreshControls()
{
    nameLabel.setText (track.name, dontSendNotification);
    updateTitles();
    fader.setValue (track.gainDb, dontSendNotification);
    panKnob.setValue (track.pan, dontSendNotification);
    muteButton.setToggleState (track.mute, dontSendNotification);
    soloButton.setToggleState (track.solo, dontSendNotification);
    monoButton.setToggleState (track.monoToStereo, dontSendNotification);
    repaint();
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
        box.addItem ("(non disponibile) " + current.device + (current.channel >= 0 ? " " + String (current.channel + 1) : String()), (int) opts.size());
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
    // il nome completo resta leggibile nel tooltip anche quando il menu e' stretto
    inBox.setTooltip ("Ingresso: " + inBox.getText());
    outBox.setTooltip ("Uscita: " + outBox.getText());
}

void TrackRow::rebuildFx()
{
    fxRows.clear();
    chips.clear();
    Ui::icon (fxToggle, track.fxExpanded ? "chev-down" : "chev-right");
    const double sr = owner.getEngine().getSampleRate();

    auto describeSlot = [sr] (PluginSlot& slot)
    {
        const int lat = slot.instance != nullptr ? slot.instance->getLatencySamples() : 0;
        return slot.description.name + " (" + slot.description.manufacturerName + ", " + slot.description.pluginFormatName + ")"
             + (lat > 0 && sr > 0 ? "\nLatenza " + String (lat * 1000.0 / sr, 1) + " ms" : String())
             + (slot.crashed.load() ? "\nBloccato: escluso dall'audio" : slot.bypassed.load() ? "\nSpento (bypass)" : String())
             + "\nClic: apri  -  Clic destro: opzioni"
             + "\nTrascina per cambiare l'ordine o spostarlo su un'altra traccia";
    };
    // trascinamento libero: riordino nella traccia o spostamento su un'altra traccia / sul master
    auto makeDraggable = [this] (FxSlotButton& b, PluginSlot* slot, Component& source)
    {
        b.canDrag     = [this] { return ! owner.isLocked(); };
        b.onDragStart = [this, slot, src = &source] (Point<int> sp) { owner.beginFxDrag (track, *slot, *src, sp); };
        b.onDragMove  = [this] (Point<int> sp) { owner.updateFxDrag (sp); };
        b.onDragEnd   = [this] (Point<int> sp) { owner.endFxDrag (sp); };
    };
    // chip neutri con un punto del colore della traccia: leggibili e coerenti (spenti = punto e testo grigi)
    auto chipColour = [] (bool byp) { return byp ? Palette::panel : Palette::panelLight.brighter (0.06f); };
    auto chipDot = [this] (Component& c, bool byp)
    {
        const auto col = byp ? Palette::outline.brighter (0.6f) : Colour (0xff3dd68c);   // verde = acceso, grigio = spento
        c.getProperties().set ("bq.dot", (juce::int64) col.getARGB());
    };

    // accende/spegne un effetto (anche dal quadratino colorato del chip), con annulla
    auto togglePower = [this] (PluginSlot* slot)
    {
        if (slot->crashed.load()) return;
        const bool before = slot->bypassed.load();
        slot->bypassed = ! before;
        owner.recordPower (track, *slot, before);
        MessageManager::callAsync ([safe = Component::SafePointer<TrackRow> (this)] { if (safe != nullptr) safe->rebuildFx(); });
    };

    for (auto& s : track.plugins)
    {
        auto* slot = s.get();
        const bool byp = slot->bypassed.load() || slot->crashed.load();   // bloccato = escluso, anche se non spento dall'utente
        const int lat = slot->instance != nullptr ? slot->instance->getLatencySamples() : 0;
        const String latText = lat > 0 && sr > 0 ? "   " + String (lat * 1000.0 / sr, 1) + " ms" : String();

        if (track.fxExpanded)
        {
            auto* row = fxRows.add (new FxSlotRow());
            row->name.setButtonText (slot->description.name + latText);
            row->name.setTooltip (describeSlot (*slot));
            Ui::style (row->name, "chip");
            row->name.setColour (TextButton::buttonColourId, chipColour (byp));
            row->name.setColour (TextButton::textColourOffId, byp ? Palette::textDim : Palette::text);
            chipDot (row->name, byp);
            row->name.onLeftClick  = [this, slot] { owner.openPluginWindow (*slot, track.name); };
            row->name.onRightClick = [this, slot, row] { owner.showSlotMenu (track, *slot, row->name); };
            row->power.setButtonText (byp ? "OFF" : "ON");
            Ui::style (row->power, "pill");
            row->power.setToggleState (! byp, dontSendNotification);
            row->power.setColour (TextButton::buttonOnColourId, Palette::panelLight);
            row->power.setColour (TextButton::textColourOnId, Colour (0xff3dd68c));
            row->power.setColour (TextButton::textColourOffId, Palette::textDim);
            row->power.setTooltip ("Accendi/spegni l'effetto (bypass)");
            makeDraggable (row->name, slot, *row);
            row->power.setEnabled (! slot->crashed.load());   // bloccato: l'accensione non avrebbe effetto
            row->power.onClick = [togglePower, slot] { togglePower (slot); };
            row->name.onDotClick = [togglePower, slot] { togglePower (slot); };
            Ui::style (row->remove, "ghost");
            Ui::icon (row->remove, "close");
            row->remove.setButtonText ({});
            row->remove.setTooltip ("Rimuovi l'effetto");
            row->remove.setColour (TextButton::textColourOffId, Palette::textDim);
            row->remove.onClick = [this, slot]
            {
                auto* t = &track;
                MessageManager::callAsync ([safe = Component::SafePointer<MainComponent> (&owner), t, slot]
                {
                    if (safe != nullptr) safe->removeSlot (*t, slot);   // removeSlot verifica che la traccia esista ancora
                });
            };
            for (auto* ch : row->getChildren()) ch->setMouseClickGrabsKeyboardFocus (false);
            fxList.addAndMakeVisible (row);
        }
        else
        {
            // chiuso: ogni effetto e' un "chip" cliccabile, senza dover aprire l'elenco
            auto* chip = chips.add (new FxSlotButton());
            chip->setButtonText (slot->description.name);
            chip->setTooltip (describeSlot (*slot));
            Ui::style (*chip, "chip");
            chip->setColour (TextButton::buttonColourId, chipColour (byp));
            chip->setColour (TextButton::textColourOffId, byp ? Palette::textDim : Palette::text);
            chipDot (*chip, byp);
            chip->onLeftClick  = [this, slot] { owner.openPluginWindow (*slot, track.name); };
            chip->onRightClick = [this, slot, chip] { owner.showSlotMenu (track, *slot, *chip); };
            chip->onDotClick = [togglePower, slot] { togglePower (slot); };
            makeDraggable (*chip, slot, *chip);
            chip->setMouseClickGrabsKeyboardFocus (false);
            fxList.addAndMakeVisible (chip);
        }
    }
    resized();
    applyLock();   // aggiorna anche il menu dei preset
}

void TrackRow::refreshPresets()
{
    presetBox.clear (dontSendNotification);
    presetActiveId = 0;
    const auto list = owner.presetsForRows();
    for (int i = 0; i < list.size(); ++i)
    {
        const auto name = list[i].getFileNameWithoutExtension();
        presetBox.addItem (name, i + 1);
        if (name == track.activePreset) presetActiveId = i + 1;
    }
    presetBox.setTextWhenNothingSelected (list.isEmpty() ? "Preset: nessuno" : "Preset: -");
    if (owner.isLocked())   // bloccato: si possono solo scegliere i preset
    {
        presetBox.setSelectedId (presetActiveId, dontSendNotification);
        return;
    }
    if (! list.isEmpty()) presetBox.addSeparator();
    presetBox.addItem ("Importa preset (.bmfx / .sesx / .txt)...", MainComponent::presetImport);
    presetBox.addItem ("Salva la catena attuale come nuovo preset...", MainComponent::presetSaveNew);
    if (presetActiveId > 0)
    {
        const auto& name = track.activePreset;
        presetBox.addItem ("Sovrascrivi \"" + name + "\" con la catena attuale", MainComponent::presetUpdate);
        presetBox.addItem ("Rinomina \"" + name + "\"...", MainComponent::presetRename);
        presetBox.addItem ("Elimina \"" + name + "\" (va nel Cestino)", MainComponent::presetRemove);
    }
    presetBox.addItem ("Apri la cartella dei preset", MainComponent::presetOpenFolder);
    presetBox.setSelectedId (presetActiveId, dontSendNotification);
}

void TrackRow::paint (Graphics& g)
{
    // pannello di vetro arrotondato; il bordo brilla: arancio se selezionata, viola per il master
    auto r = getLocalBounds().toFloat().reduced (4.0f, 3.0f);
    const bool hover = isMouseOver (true);
    const bool selected = owner.isSelected (&track);
    const auto tc = track.isMaster ? Palette::violet : track.colour;
    const float rad = 12.0f;
    g.setGradientFill (ColourGradient (Colour (0xe01b1826), 0.0f, r.getY(), Colour (0xe00d0b13), 0.0f, r.getBottom(), false));
    g.fillRoundedRectangle (r, rad);
    // luce del colore della traccia dall'alto
    g.setGradientFill (ColourGradient (tc.withAlpha (selected ? 0.20f : (hover ? 0.14f : 0.08f)), 0.0f, r.getY(), tc.withAlpha (0.0f), 0.0f, r.getY() + 140.0f, false));
    g.fillRoundedRectangle (r, rad);

    const auto glow = selected ? Palette::fireOrange : (track.isMaster ? Palette::violet : Colour());
    if (! glow.isTransparent())
    {
        // alone esterno (nel margine) e interno
        for (int i = 3; i >= 1; --i)
        {
            g.setColour (glow.withAlpha (0.16f / (float) i));
            g.drawRoundedRectangle (r.expanded ((float) i), rad + (float) i, 1.5f);
        }
        ColourGradient bg (glow.brighter (0.4f), 0.0f, r.getY(), glow.darker (0.2f).withAlpha (0.8f), 0.0f, r.getBottom(), false);
        g.setGradientFill (bg);
        g.drawRoundedRectangle (r.reduced (0.5f), rad, 1.6f);
        g.setGradientFill (ColourGradient (glow.withAlpha (0.18f), r.getX(), 0.0f, glow.withAlpha (0.0f), r.getX() + 14.0f, 0.0f, false));
        g.fillRoundedRectangle (r, rad);
        g.setGradientFill (ColourGradient (glow.withAlpha (0.18f), r.getRight(), 0.0f, glow.withAlpha (0.0f), r.getRight() - 14.0f, 0.0f, false));
        g.fillRoundedRectangle (r, rad);
    }
    else
    {
        g.setGradientFill (ColourGradient (Colours::white.withAlpha (hover ? 0.22f : 0.12f), 0.0f, r.getY(), Palette::violet.withAlpha (hover ? 0.35f : 0.18f), 0.0f, r.getBottom(), false));
        g.drawRoundedRectangle (r.reduced (0.5f), rad, 1.0f);
    }

    // etichette piccole delle colonne
    g.setFont (FontOptions (11.0f));
    g.setColour (Palette::textDim);
    {
        // icona accanto al nome: corona per il master, microfono per le voci, nota per il resto
        const auto n = track.name.toLowerCase();
        const char* ic = track.isMaster ? "crown" : (n.contains ("mic") || n.contains ("voc") || n.contains ("vox") || n.contains ("canto") ? "mic" : "note");
        Ui::drawIcon (g, ic, Rectangle<float> (17.0f, 17.0f).withCentre ({ (float) nameLabel.getX() - 7.0f, (float) nameLabel.getBounds().getCentreY() }),
                      track.isMaster ? Palette::fireYellow : Palette::fireOrange);
    }
    // ingresso e uscita: icone (microfono, altoparlante); il nome completo e' nel tooltip dei menu
    auto capIcon = [&g] (Rectangle<int> c, const char* name)
    {
        if (c.isEmpty()) return;
        Ui::drawIcon (g, name, c.toFloat().withWidth (16.0f).withSizeKeepingCentre (14.0f, 14.0f).translated (2.0f, 0.0f), Palette::textDim);
    };
    if (! track.isMaster) capIcon (inCaption, "mic");
    capIcon (outCaption, "audio");
    g.drawText ("PAN", panCaption, Justification::centredLeft, false);
}

void TrackRow::setSilenced (bool s)
{
    if (s == silenced) return;
    silenced = s;
    repaint();
}

void TrackRow::paintOverChildren (Graphics& g)
{
    if (! silenced && shownAsleep)
    {
        // traccia sospesa (silenzio in ingresso e in uscita): plugin fermi, ripartono da soli col segnale
        const Font f (FontOptions (10.5f, Font::bold));
        const String badge = "PAUSA";
        const float w = GlyphArrangement::getStringWidth (f, badge) + 12.0f;
        auto nb = nameLabel.getBounds().toFloat();
        juce::Rectangle<float> pill (nb.getRight() - w, nb.getCentreY() - 8.0f, w, 16.0f);
        g.setColour (Palette::panelLight);
        g.fillRect (pill);
        g.setColour (Palette::textDim);
        g.drawRect (pill, 1.0f);
        g.setFont (f);
        g.drawText (badge, pill, Justification::centred, false);
        return;
    }
    if (! silenced) return;
    // traccia muta (o esclusa dal solo): velo scuro su tutto tranne M/S, e un'etichetta accanto al nome
    Graphics::ScopedSaveState ss (g);
    g.excludeClipRegion (muteButton.getBounds());   // M e S restano leggibili per riattivare la traccia
    if (! track.isMaster) g.excludeClipRegion (soloButton.getBounds());
    g.setColour (Palette::background.withAlpha (0.5f));
    g.fillRect (getLocalBounds().toFloat().reduced (2.0f, 1.0f));
    const String badge = track.mute.load() ? "MUTA" : "ESCLUSA (SOLO)";
    const Font f (FontOptions (10.5f, Font::bold));
    const float w = GlyphArrangement::getStringWidth (f, badge) + 14.0f;
    auto nb = nameLabel.getBounds().toFloat();
    juce::Rectangle<float> pill (nb.getRight() - w, nb.getCentreY() - 8.0f, w, 16.0f);
    g.setColour (track.mute.load() ? Palette::mute : Palette::solo.darker (0.3f));
    g.fillRect (pill);
    g.setColour (track.mute.load() ? Colours::white : Colours::black);
    g.setFont (f);
    g.drawText (badge, pill, Justification::centred, false);
}

void TrackRow::mouseDown (const MouseEvent& e)
{
    if (e.mods.isPopupMenu() && ! track.isMaster && ! owner.isLocked())
        showTrackMenu();
}

void TrackRow::applyLock()
{
    // modalita' "Blocca" (live): restano attivi solo mute, solo, volume e cambio preset
    const bool on = ! owner.isLocked();
    for (Component* c : { (Component*) &inBox, (Component*) &outBox, (Component*) &monoButton, (Component*) &panKnob,
                          (Component*) &removeButton, (Component*) &fxToggle, (Component*) &addFxButton, (Component*) &moreChip })
        { c->setEnabled (on); c->setAlpha (on ? 1.0f : 0.3f); }
    for (auto* c : chips)  { c->setEnabled (on); c->setAlpha (on ? 1.0f : 0.3f); }
    for (auto* c : fxRows) { c->setEnabled (on); c->setAlpha (on ? 1.0f : 0.3f); }
    nameLabel.setEditable (! track.isMaster && on, ! track.isMaster && on, false);
    refreshPresets();
}

int TrackRow::dropTargetAt (Point<int> p, Rectangle<int>& line, Rectangle<int>& header) const
{
    line = header = {};
    const int n = (int) track.plugins.size();
    // elenco chiuso o vuoto: si evidenzia l'intestazione "Effetti" e si inserisce in fondo
    auto atEnd = [&] { header = fxToggle.getBounds().expanded (1); return n; };
    if (! track.fxExpanded || fxRows.isEmpty()) return atEnd();

    // posizione dalle righe reali (quelle visibili: le altre sono nel "+N")
    int lastVisible = -1;
    const auto lp = fxList.getPosition();
    for (int i = 0; i < fxRows.size(); ++i)
    {
        const auto rb = fxRows[i]->getBounds();
        if (rb.getBottom() <= 0) continue;                 // scorso via in alto
        if (rb.getY() >= fxList.getHeight()) break;        // sotto l'area visibile
        lastVisible = i;
        const auto b = rb + lp;
        if (p.y < b.getCentreY())
        {
            line = { b.getX(), b.getY() - 2, b.getWidth(), 2 };   // nello spazio tra due righe
            return jmin (i, n);
        }
    }
    if (lastVisible < 0) return atEnd();
    const auto b = fxRows[lastVisible]->getBounds() + lp;
    line = { b.getX(), b.getBottom(), b.getWidth(), 2 };
    return jmin (lastVisible + 1, n);
}

void TrackRow::showTrackMenu()
{
    PopupMenu m;
    m.addItem (1, "Rinomina");
    m.addItem (2, "Sposta a sinistra");
    m.addItem (3, "Sposta a destra");
    m.addSeparator();
    m.addItem (5, "Preset catena effetti...");
    m.addItem (6, "Importa preset Equalizer APO (.txt)...");
    m.addItem (7, "Importa preset da alternare (menu Preset della traccia)...");
    m.addSeparator();
    m.addItem (8, "Registra diagnosi audio (20 s, sul Desktop)");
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
        if (r == 7) owner.importTrackPresets (track);
        if (r == 8) owner.startDiagnosis (track);
    });
}

void TrackRow::resized()
{
    // colonna verticale, dall'alto:
    //   nome [elimina] / IN / OUT / M S MONO / preset / Effetti N [+ FX] / effetti... / PAN / fader + meter
    auto r = getLocalBounds().reduced (2, 1);
    r.removeFromTop (3);   // striscia col colore della traccia
    r.reduce (5, 4);

    auto head = r.removeFromTop (20);
    if (! track.isMaster) { removeButton.setBounds (head.removeFromRight (20)); head.removeFromRight (2); }
    head.removeFromLeft (20);   // icona accanto al nome
    nameLabel.setBounds (head.translated (-4, 0));
    r.removeFromTop (4);
    auto line = [&r] { auto a = r.removeFromTop (22); r.removeFromTop (3); return a; };

    const bool narrow = narrowStrips;   // colonne strette: senza le scritte IN/OUT (restano nel tooltip)
    const int capW = narrow ? 0 : 28;
    if (! track.isMaster) { auto a = line(); inCaption = a.removeFromLeft (capW); inBox.setBounds (a); }
    else inCaption = {};
    { auto a = line(); outCaption = a.removeFromLeft (capW); outBox.setBounds (a); }
    {
        auto a = line();
        if (track.isMaster) muteButton.setBounds (a.removeFromLeft (30));
        else
        {
            const int pw = narrow ? 26 : 30, gap = narrow ? 2 : 3;
            muteButton.setBounds (a.removeFromLeft (pw)); a.removeFromLeft (gap);
            soloButton.setBounds (a.removeFromLeft (pw)); a.removeFromLeft (gap);
            monoButton.setBounds (a);
            monoButton.setButtonText (narrow ? "MN" : "MONO");
        }
    }
    presetBox.setBounds (line());
    {
        auto a = line();
        fxToggle.setBounds (a);
        fxToggle.setButtonText ((narrow ? "FX " : "Effetti  ") + String ((int) track.plugins.size()));
    }

    // in basso: fader e meter affiancati, sopra il pan; gli effetti prendono lo spazio che resta
    const int n = (int) track.plugins.size();
    const int panH = 40;
    const int fxWanted = jmax (1, n) * (track.fxExpanded ? 24 : 22);
    const int faderH = jlimit (130, 260, r.getHeight() - panH - 6 - fxWanted);
    auto strip = r.removeFromBottom (faderH);
    fader.setBounds (strip.removeFromLeft (narrow ? 54 : 58));
    fader.setTextBoxStyle (Slider::TextBoxBelow, false, narrow ? 54 : 58, 18);
    strip.removeFromLeft (narrow ? 2 : 4);
    dbMeter.setBounds (strip);
    r.removeFromBottom (6);
    auto pan = r.removeFromBottom (panH);
    panCaption = narrow ? Rectangle<int>() : pan.removeFromLeft (30).withSizeKeepingCentre (30, 14);
    panKnob.setBounds (pan);
    r.removeFromBottom (4);

    // effetti: elenco scorrevole con la rotella (tutti raggiungibili, niente "+N")
    moreChip.setVisible (false);
    fxList.setBounds (r);
    layoutFx();
}

void TrackRow::layoutFx()
{
    const int h = track.fxExpanded ? 22 : 20, gap = 2;
    const int count = track.fxExpanded ? fxRows.size() : chips.size();
    fxList.contentH = count * (h + gap) + 24;   // + riga "Aggiungi effetto"
    fxList.scroll = jlimit (0, jmax (0, fxList.contentH - fxList.getHeight()), fxList.scroll);
    const int w = fxList.getWidth() - (fxList.canScroll() ? 6 : 0);   // spazio per la barra di scorrimento
    for (int i = 0; i < count; ++i)
    {
        Component* c = track.fxExpanded ? (Component*) fxRows[i] : (Component*) chips[i];
        c->setBounds (0, i * (h + gap) - fxList.scroll, w, h);
        c->setVisible (true);
    }
    addFxButton.setButtonText (narrowStrips ? "Effetto" : "Aggiungi effetto");
    addFxButton.setBounds (0, count * (h + gap) - fxList.scroll, w, 24);
    fxList.repaint();
}

//==============================================================================
//  MainComponent
//==============================================================================
MainComponent::MainComponent()
{
    LookAndFeel::setDefaultLookAndFeel (&lnf);

    // nuovo nome: porta con sé impostazioni, lista plugin e ultima sessione del vecchio "BackMultitrack LIVE"
    if (! previewMode)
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
    opts.folderName = previewMode ? "BACKQUALIZER-anteprima" : "BACKQUALIZER";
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
    if (! previewMode)   // l'anteprima non tocca la scheda audio (il programma vero puo' essere aperto)
    {
        auto savedAudio = settings->getXmlValue ("audioDevice");
        deviceManager.initialise (16, 16, savedAudio.get(), true);
        deviceManager.addAudioCallback (&engine);
    }
    deviceManager.addChangeListener (this);

    // toolbar
    for (auto* b : { &newButton, &openButton, &saveButton, &saveAsButton, &addTrackButton, &audioButton, &pluginsButton, &presetButton, &testButton, &zoomButton, &lockButton })
        addAndMakeVisible (b);
    // file: niente pulsanti nella barra, stanno nel menu del progetto (clic sul nome) e nelle scorciatoie Ctrl+N/O/S
    for (auto* b : { &newButton, &openButton, &saveButton, &saveAsButton }) b->setVisible (false);
    addAndMakeVisible (projectButton);
    Ui::style (projectButton, "ghost");
    Ui::icon (projectButton, "chev-down");
    projectButton.setTooltip ("Progetto: nuovo, apri, salva, salva come (Ctrl+N / Ctrl+O / Ctrl+S)");
    projectButton.onClick = [this] { showProjectMenu (projectButton.getScreenBounds().getBottomLeft()); };
    // pulsanti della finestra (la barra del titolo di Windows non c'e': questa barra fa da barra del titolo)
    for (auto* b : { (Button*) &minButton, (Button*) &maxButton, (Button*) &closeButton }) { addAndMakeVisible (b); b->setTooltip (b->getName()); }
    minButton.onClick = [this] { if (auto* w = dynamic_cast<DocumentWindow*> (getTopLevelComponent())) w->setMinimised (true); };
    maxButton.onClick = [this] { if (auto* w = dynamic_cast<DocumentWindow*> (getTopLevelComponent())) { w->maximiseButtonPressed(); maxButton.repaint(); } };
    closeButton.onClick = [this] { if (auto* w = dynamic_cast<DocumentWindow*> (getTopLevelComponent())) w->closeButtonPressed(); };
    closeButton.setTooltip ("Chiudi la finestra (l'audio continua: per uscire, icona nella tray -> Esci)");
    Ui::style (lockButton, "ghost");
    Ui::icon (lockButton, "lock");
    lockButton.onClick = [this] { setLocked (! locked); };
    zoomButton.onClick = [this] { showZoomMenu(); };
    zoomButton.setTooltip ("Dimensione dell'interfaccia (anche Ctrl + / Ctrl - / Ctrl 0)");
    presetButton.onClick = [this] { showPresetMenu(); };
    presetButton.setTooltip ("Preset e sessioni: Adobe Audition (.sesx), Equalizer APO (.txt), progetti BACKQUALIZER");
    testButton.onClick = [this] { engine.testSamplesRemaining = (int) (engine.getSampleRate() * 2.0); };
    testButton.setTooltip ("Manda 2 secondi di click identici su L e R:\nse li senti al centro, il programma e' perfettamente sincronizzato");

    newButton.onClick      = [this] { newProject(); };
    openButton.onClick     = [this] { openProject(); };
    saveButton.onClick     = [this] { saveProject (false); };
    saveAsButton.onClick   = [this] { saveProject (true); };
    addTrackButton.onClick = [this] { addTrack(); };
    audioButton.onClick    = [this] { showAudioSettings(); };
    pluginsButton.onClick  = [this] { showPluginManager(); };
    // barra degli strumenti: azione principale in evidenza, il resto con icone e senza bordi
    Ui::style (addTrackButton, "primary");  Ui::icon (addTrackButton, "plus");
    addTrackButton.setColour (TextButton::textColourOffId, Colours::black);
    addTrackButton.setTooltip ("Aggiungi una traccia: ingresso -> effetti -> master (Ctrl+T)");
    for (auto [b, ic, tip] : { std::tuple { &newButton, "new", "Nuovo progetto (Ctrl+N)" }, std::tuple { &openButton, "open", "Apri un progetto .bmlive (Ctrl+O)" },
                               std::tuple { &saveButton, "save", "Salva il progetto (Ctrl+S)" }, std::tuple { &saveAsButton, "saveas", "Salva con un altro nome (Ctrl+Maiusc+S)" },
                               std::tuple { &audioButton, "audio", "Scheda audio: driver, ingressi, uscite, buffer" },
                               std::tuple { &pluginsButton, "plug", "Gestione plugin: cerca VST/VST3 installati" },
                               std::tuple { &presetButton, "preset", "" }, std::tuple { &testButton, "test", "" } })
    {
        Ui::style (*b, "ghost");
        Ui::icon (*b, ic);
        if (String (tip).isNotEmpty()) b->setTooltip (tip);
    }
    Ui::style (zoomButton, "ghost");
    Ui::icon (zoomButton, "zoom");
    Ui::style (configureAudioButton, "primary");
    Ui::icon (configureAudioButton, "audio");
    configureAudioButton.setColour (TextButton::textColourOffId, Colours::black);
    configureAudioButton.onClick = [this] { audioButton.triggerClick(); };
    addChildComponent (configureAudioButton);

    {
        auto src = ImageCache::getFromMemory (BinaryData::logo_png, BinaryData::logo_pngSize);
        if (src.isValid())
        {
            logo = src;   // il PNG ha gia' la trasparenza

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
    statusLabel.setFont (FontOptions (12.0f));
    statusLabel.getProperties().set ("bq.pills", true);
    projectLabel.getProperties().set ("bq.pills", true);
    projectLabel.getProperties().set ("bq.accent", true);
    statusLabel.setJustificationType (Justification::centredLeft);
    statusLabel.setMinimumHorizontalScale (1.0f);
    addAndMakeVisible (statusLabel);
    addAndMakeVisible (cpuLabel);
    cpuLabel.addMouseListener (this, false);
    cpuLabel.setMouseCursor (MouseCursor::PointingHandCursor);
    cpuLabel.setTitle ("CPU e latenza");
    cpuLabel.setDescription ("Clic per vedere la latenza di ogni plugin");

    Ui::style (addRowButton, "dashed");
    addRowButton.setButtonText ({});
    Ui::icon (addRowButton, "plus");
    addRowButton.setColour (TextButton::textColourOffId, Palette::textDim);
    addRowButton.setTooltip ("Aggiungi una traccia (Ctrl+T)");
    addRowButton.onClick = [this] { addTrack(); };
    trackList.addAndMakeVisible (addRowButton);
    viewport.setViewedComponent (&trackList, false);
    // le scorciatoie arrivano prima dello scorrimento con le frecce del viewport
    viewport.setWantsKeyboardFocus (false);
    viewport.setMouseClickGrabsKeyboardFocus (false);
    trackList.setMouseClickGrabsKeyboardFocus (false);
    viewport.addKeyListener (&shortcutKeys);
    viewport.setScrollBarsShown (false, true);
    addAndMakeVisible (viewport);

    // dispositivo gia' aperto: si annota prima di leggere la sessione, cosi' il primo changeListenerCallback
    // non riapre (forceReopen) i dispositivi aggiuntivi appena aperti da loadFromFile
    if (auto* d = deviceManager.getCurrentAudioDevice())
    {
        lastSampleRate = d->getCurrentSampleRate();
        lastBlockSize = d->getCurrentBufferSizeSamples();
        lastTypeName = d->getTypeName();
    }

    // sessione precedente
    if (previewMode)
        buildPreviewSession();
    else if (! loadFromFile (getSessionFile(), false, true))
    {
        addTrack();
        clearUndo();   // la traccia iniziale non e' un passo da annullare
    }
    else
    {
        sessionOnDisk = true;   // finche' non cambia niente, il file di sessione e' gia' aggiornato
    }
    if (auto last = settings->getValue ("currentFile"); last.isNotEmpty() && File (last).existsAsFile())
        currentFile = File (last);

    projectLabel.setFont (FontOptions (12.0f, Font::bold));
    projectLabel.setMinimumHorizontalScale (1.0f);
    addAndMakeVisible (projectLabel);
    undoToast.button.onClick = [this]
    {
        if (locked) { showStatus ("Interfaccia bloccata: Ctrl+L per sbloccare"); return; }   // come Ctrl+Z
        undoLast();
    };
    addChildComponent (undoToast);
    fxDragOverlay.onTick = [this] { fxDragTick(); };
    addChildComponent (fxDragOverlay);   // invisibile finche' non si trascina un effetto

    rebuildRows();
    // la sessione ripristinata puo' avere modifiche non ancora salvate nel progetto
    dirty = ! previewMode && settings->getBoolValue ("sessionDirty", false);
    setLocked (! previewMode && settings->getBoolValue ("locked", false));
    engine.multiCoreEnabled = settings->getBoolValue ("multiCore", true);
    engine.sleepWhenSilent = settings->getBoolValue ("sleepSilent", true);
    TrackRow::narrowStrips = settings->getBoolValue ("narrowStrips", false);
    pluginWatcher.changed = false;
    updateTitle();
    changeListenerCallback (&deviceManager);
    setSize (1280, 720);
    startTimerHz (60);   // meter fluidi: 60 aggiornamenti al secondo (si ridisegna solo cio' che cambia)
    addAndMakeVisible (spectrum);
    spectrum.onSourceMenu = [this] (Rectangle<int> a) { showSourceMenu (a); };
    chainStrip = std::make_unique<ChainStrip> (*this);
    addAndMakeVisible (*chainStrip);
    addAndMakeVisible (sparkLayer);
    addMouseListener (&sparkLayer, true);
    if (! previewMode) sparkLayer.startIntro();
    showWatcher = std::make_unique<ShowWatcher> (this, [this] { if (isShowing()) startTimerHz (60); });

    if (knownPlugins.getNumTypes() == 0 && ! previewMode)
        MessageManager::callAsync ([safe = Component::SafePointer<MainComponent> (this)]
        {
            if (safe != nullptr) safe->showPluginManager();
        });
}

MainComponent::~MainComponent()
{
    removeMouseListener (&sparkLayer);
    stopTimer();
    pendingLoader.stopTimer();
    pluginWindows.clear();
    pluginManagerWindow.reset();
    audioSettingsWindow.reset();
    apoWindow.reset();
    deviceManager.removeAudioCallback (&engine);
    deviceManager.closeAudioDevice();
    clearUndo();
    knownPlugins.removeChangeListener (this);
    deviceManager.removeChangeListener (this);
    rows.clear();
    masterRow.reset();
    LookAndFeel::setDefaultLookAndFeel (nullptr);
}

File MainComponent::getAppDataFolder() const
{
    auto f = previewMode ? File::getSpecialLocation (File::tempDirectory).getChildFile ("BACKQUALIZER-anteprima")
                         : File::getSpecialLocation (File::userApplicationDataDirectory).getChildFile ("BACKQUALIZER");
    f.createDirectory();
    return f;
}

bool MainComponent::saveSessionOnExit()
{
    if (previewMode) return true;
    // modifiche dentro le finestre dei plugin non ancora raccolte dal timer (es. finestra nascosta nella tray)
    if (pluginWatcher.changed.exchange (false)) markDirty();
    bool ok = true;
    // plugin ancora in caricamento progressivo e nessuna modifica dalla sessione appena letta: il file su disco
    // e' gia' quello giusto, non si forza il caricamento (lento) solo per riscriverlo uguale
    if (! (sessionOnDisk && ! pendingPlugins.empty()))
        ok = saveToFile (getSessionFile());
    appProperties.getUserSettings()->setValue ("currentFile", currentFile.getFullPathName());
    appProperties.getUserSettings()->setValue ("sessionDirty", dirty);
    appProperties.saveIfNeeded();
    return ok;
}

//==============================================================================
void MainComponent::renderBackdrop (float px)
{
    // sfondo: blu notte con onde di seta arancio e viola (come le superfici degli effetti), calcolato una volta sola
    backdropScale = px;
    const int W = jmax (1, roundToInt ((float) getWidth() * px)), H = jmax (1, roundToInt ((float) getHeight() * px));
    backdrop = Image (Image::RGB, W, H, true);
    Graphics g (backdrop);
    g.addTransform (AffineTransform::scale (px));
    const float w = (float) getWidth(), h = (float) getHeight();
    g.setGradientFill (ColourGradient (Colour (0xff0e0c17), 0.0f, 0.0f, Colour (0xff07060b), 0.0f, h, false));
    g.fillAll();
    g.setGradientFill (ColourGradient (Palette::violet.withAlpha (0.22f), w * 0.85f, 0.0f, Palette::violet.withAlpha (0.0f), w * 0.4f, h * 0.5f, true));
    g.fillAll();
    g.setGradientFill (ColourGradient (Palette::fireOrange.withAlpha (0.10f), w * 0.15f, h, Palette::fireOrange.withAlpha (0.0f), w * 0.55f, h * 0.4f, true));
    g.fillAll();

    // onde di seta: curve morbide (campionate fitte, nessuno spigolo) fatte di tanti fili paralleli, con alone
    struct Wave { float y0, y1, amp, freq, phase, spread; Colour a, b; float alpha; };
    const Wave waves[] = {
        { 0.92f, 0.30f, 0.07f, 0.9f, 0.10f, 0.110f, Palette::fireOrange, Palette::violet, 1.00f },
        { 1.02f, 0.52f, 0.06f, 0.8f, 0.35f, 0.035f, Palette::fireRed,    Palette::violet, 0.55f },
        { 0.70f, 0.08f, 0.08f, 0.7f, 0.60f, 0.080f, Palette::violet,     Palette::fireOrange, 0.55f },
        { 1.10f, 0.78f, 0.05f, 1.1f, 0.85f, 0.030f, Palette::violet,     Palette::violet.brighter (0.4f), 0.50f },
    };
    auto smooth = [] (float t) { return t * t * (3.0f - 2.0f * t); };
    for (auto& wv : waves)
    {
        auto curve = [&] (float off)
        {
            Path p;
            for (int i = 0; i <= 160; ++i)
            {
                const float t = (float) i / 160.0f;
                const float y = wv.y0 + (wv.y1 - wv.y0) * smooth (t) + wv.amp * std::sin (MathConstants<float>::twoPi * (wv.freq * t + wv.phase))
                                + off * (0.6f + 0.4f * std::sin (MathConstants<float>::twoPi * (t * 0.8f + wv.phase)));
                const Point<float> pt (-0.05f * w + t * 1.1f * w, y * h);
                if (i == 0) p.startNewSubPath (pt); else p.lineTo (pt);
            }
            return p;
        };
        auto grad = [&] (float al)
        {
            ColourGradient cg (wv.a.withAlpha (0.0f), 0.0f, 0.0f, wv.b.withAlpha (0.0f), w, 0.0f, false);
            cg.addColour (0.18, wv.a.withAlpha (al));
            cg.addColour (0.55, wv.a.interpolatedWith (wv.b, 0.5f).withAlpha (al));
            cg.addColour (0.85, wv.b.withAlpha (al));
            return cg;
        };
        // velo sotto la curva
        {
            Path fillP (curve (0.0f));
            fillP.lineTo (1.05f * w, h * 1.1f);
            fillP.lineTo (-0.05f * w, h * 1.1f);
            fillP.closeSubPath();
            g.setGradientFill (ColourGradient (wv.a.withAlpha (0.045f * wv.alpha), 0.0f, wv.y1 * h, wv.b.withAlpha (0.0f), 0.0f, h, false));
            g.fillPath (fillP);
        }
        const auto main = curve (0.0f);
        for (int k = 3; k >= 1; --k)   // alone
        {
            g.setGradientFill (grad (wv.alpha * 0.09f / (float) k));
            g.strokePath (main, PathStrokeType (6.0f + 10.0f * (float) k, PathStrokeType::curved, PathStrokeType::rounded));
        }
        {
            // nastro tra il filo principale e quello piu' lontano: superficie di seta sfumata
            Path ribbon (curve (0.0f));
            Path far = curve (wv.spread);
            for (int i = 160; i >= 0; --i)
            {
                const float t = (float) i / 160.0f;
                const float y = wv.y0 + (wv.y1 - wv.y0) * smooth (t) + wv.amp * std::sin (MathConstants<float>::twoPi * (wv.freq * t + wv.phase))
                                + wv.spread * (0.6f + 0.4f * std::sin (MathConstants<float>::twoPi * (t * 0.8f + wv.phase)));
                ribbon.lineTo (-0.05f * w + t * 1.1f * w, y * h);
            }
            ribbon.closeSubPath();
            g.setGradientFill (grad (wv.alpha * 0.07f));
            g.fillPath (ribbon);
        }
        for (int k = 0; k < 14; ++k)   // fili di seta
        {
            g.setGradientFill (grad (wv.alpha * (k == 0 ? 1.0f : 0.26f / std::sqrt ((float) k))));
            g.strokePath (curve (wv.spread * (float) k / 13.0f), PathStrokeType (k == 0 ? 1.8f : 0.9f));
        }
    }
    // scintille lungo l'onda principale (pulviscolo luminoso)
    {
        Random rng (7);
        const auto& wv = waves[0];
        for (int i = 0; i < 260; ++i)
        {
            const float t = 0.15f + 0.6f * rng.nextFloat();
            const float y = wv.y0 + (wv.y1 - wv.y0) * smooth (t) + wv.amp * std::sin (MathConstants<float>::twoPi * (wv.freq * t + wv.phase));
            const float spread = (rng.nextFloat() - 0.3f) * 0.12f * (1.0f - std::abs (t - 0.4f));
            const Point<float> pt (-0.05f * w + t * 1.1f * w, (y + spread) * h);
            const float sz = 0.8f + 1.8f * rng.nextFloat() * rng.nextFloat();
            g.setColour (Palette::fireOrange.interpolatedWith (Palette::fireYellow, rng.nextFloat()).withAlpha (0.25f + 0.6f * rng.nextFloat()));
            g.fillEllipse (Rectangle<float> (sz, sz).withCentre (pt));
        }
    }
    // vignettatura ai bordi
    g.setGradientFill (ColourGradient (Colours::transparentBlack, w * 0.5f, h * 0.45f, Colours::black.withAlpha (0.55f), 0.0f, h * 1.1f, true));
    g.fillAll();
    // bordi della finestra: luce arancio a sinistra, viola a destra
    g.setGradientFill (ColourGradient (Palette::fireOrange.withAlpha (0.22f), 0.0f, h * 0.6f, Palette::fireOrange.withAlpha (0.0f), w * 0.12f, h * 0.6f, false));
    g.fillRect (0.0f, 0.0f, w * 0.12f, h);
    g.setGradientFill (ColourGradient (Palette::violet.withAlpha (0.22f), w, h * 0.4f, Palette::violet.withAlpha (0.0f), w * 0.88f, h * 0.4f, false));
    g.fillRect (w * 0.88f, 0.0f, w * 0.12f, h);
    {
        ColourGradient eg (Palette::fireOrange.withAlpha (0.8f), 0.0f, 0.0f, Palette::violet.withAlpha (0.8f), w, 0.0f, false);
        g.setGradientFill (eg);
        g.drawRoundedRectangle (Rectangle<float> (0.5f, 0.5f, w - 1.0f, h - 1.0f), 10.0f, 1.2f);
    }
}

void MainComponent::paint (Graphics& g)
{
    const float px = g.getInternalContext().getPhysicalPixelScaleFactor();
    if (! backdrop.isValid() || backdropScale != px
        || backdrop.getWidth() != jmax (1, roundToInt ((float) getWidth() * px)) || backdrop.getHeight() != jmax (1, roundToInt ((float) getHeight() * px)))
        renderBackdrop (px);
    if (px == 1.0f) g.drawImageAt (backdrop, 0, 0);
    else g.drawImageTransformed (backdrop, AffineTransform::scale (1.0f / px));

    {
        // area libera a destra delle tracce: riquadro di vetro con bordo viola
        const auto vb = viewport.getBounds();
        const int x0 = vb.getX() + trackList.getWidth() - viewport.getViewPositionX() + 6;
        if (x0 < vb.getRight() - 60 && ! engine.getTracks().empty())
        {
            auto fr = Rectangle<int> (x0, vb.getY() + 2, vb.getRight() - x0 - 2, vb.getHeight() - 4).toFloat();
            g.setColour (Colour (0x40100e18));
            g.fillRoundedRectangle (fr, 12.0f);
            g.setGradientFill (ColourGradient (Palette::violet.withAlpha (0.45f), fr.getRight(), fr.getY(), Palette::fireOrange.withAlpha (0.25f), fr.getX(), fr.getBottom(), false));
            g.drawRoundedRectangle (fr.reduced (0.5f), 12.0f, 1.0f);
        }
    }
    auto top = getLocalBounds().removeFromTop (toolbarHeight);
    if (! toolbarGroup.isEmpty())
    {
        // pulsanti principali raccolti in un riquadro di vetro scuro
        auto tg = toolbarGroup.toFloat();
        g.setColour (Colour (0xb0100e18));
        g.fillRoundedRectangle (tg, 10.0f);
        g.setGradientFill (ColourGradient (Colours::white.withAlpha (0.10f), 0.0f, tg.getY(), Colours::white.withAlpha (0.02f), 0.0f, tg.getBottom(), false));
        g.drawRoundedRectangle (tg.reduced (0.5f), 10.0f, 1.0f);
    }

    if (logo.isValid())
        g.drawImage (logo, Rectangle<float> (6.0f, 4.0f, 30.0f, 30.0f), RectanglePlacement::centred);

    if (titlePath.isEmpty())   // il titolo non cambia: il tracciato si crea una volta sola
    {
        GlyphArrangement ga;
        ga.addFittedText (Font (FontOptions (15.0f, Font::bold)), "BACKQUALIZER", 42.0f, 11.0f, 130.0f, 18.0f, Justification::left, 1, 1.0f);
        ga.createPath (titlePath);
    }
    g.setColour (Palette::text);
    if (logoTextVisible) g.fillPath (titlePath);

    for (int x : toolbarSeparators)
    {
        g.setColour (Palette::outline);
        g.drawVerticalLine (x, 9.0f, (float) toolbarHeight - 9.0f);
    }
    if (! noDeviceArea.isEmpty())
    {
        auto b = noDeviceArea.toFloat();
        g.setColour (Palette::fireYellow.withAlpha (0.10f));
        g.fillRoundedRectangle (b, 6.0f);
        g.setColour (Palette::fireYellow);
        g.drawRoundedRectangle (b.reduced (0.5f), 6.0f, 1.2f);
        g.setFont (FontOptions (13.0f, Font::bold));
        g.drawText ("! Nessuna scheda audio attiva: l'audio e' fermo.", b.withTrimmedLeft (10.0f).withTrimmedRight (150.0f), Justification::centredLeft, true);
    }
    {
        // barra di stato: riquadro di vetro con bordo che sfuma dall'arancio al viola
        auto sb = statusBarArea.toFloat().reduced (6.0f, 2.0f);
        g.setColour (Colour (0xc00f0d16));
        g.fillRoundedRectangle (sb, 8.0f);
        g.setGradientFill (ColourGradient (Palette::fireOrange.withAlpha (0.7f), sb.getX(), 0.0f, Palette::violet.withAlpha (0.5f), sb.getRight(), 0.0f, false));
        g.drawRoundedRectangle (sb.reduced (0.5f), 8.0f, 1.0f);
    }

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
    auto top = r.removeFromTop (toolbarHeight).reduced (6, 6);

    // barra in alto (fa anche da barra del titolo): [logo BACKQUALIZER  progetto v]   [+ Traccia | Audio Plugin Preset]   [Test Blocca 100%  _ [] X]
    toolbarSeparators.clear();
    const bool tiny = getWidth() < 980;   // finestra stretta: solo icone e logo senza nome
    logoTextVisible = ! tiny;
    const Font bf (FontOptions (14.0f));
    auto widthOf = [&bf] (TextButton& b) { return (int) GlyphArrangement::getStringWidth (bf, b.getButtonText()) + (b.getButtonText().isEmpty() ? 28 : 40); };
    {
        static const char* const names[] = { "Audio", "Plugin", "Preset", "Test L/R" };
        TextButton* bs[] = { &audioButton, &pluginsButton, &presetButton, &testButton };
        for (int i = 0; i < 4; ++i) bs[i]->setButtonText (tiny ? String() : String (names[i]));
    }
    // destra: pulsanti della finestra, poi zoom, blocca, test
    closeButton.setBounds (top.removeFromRight (44));
    top.removeFromRight (2);
    maxButton.setBounds (top.removeFromRight (40));
    minButton.setBounds (top.removeFromRight (40));
    top.removeFromRight (10);
    zoomButton.setBounds (top.removeFromRight (widthOf (zoomButton)));
    top.removeFromRight (2);
    lockButton.setBounds (top.removeFromRight (widthOf (lockButton)));
    top.removeFromRight (2);
    testButton.setBounds (top.removeFromRight (widthOf (testButton)));
    top.removeFromRight (10);
    // sinistra: logo, nome, progetto
    top.removeFromLeft (tiny ? 40 : 170);
    projectButton.setBounds (top.removeFromLeft (jmin (tiny ? 120 : 220, widthOf (projectButton))));
    top.removeFromLeft (10);
    // centro: azioni principali in un riquadro, centrato nello spazio libero
    const int groupW = widthOf (addTrackButton) + widthOf (audioButton) + widthOf (pluginsButton) + widthOf (presetButton) + 6 + 14 + 16;
    int gx = jmax (top.getX() + 8, top.getCentreX() - groupW / 2);
    auto placeAt = [&] (TextButton& b) { b.setBounds (gx, top.getY(), widthOf (b), top.getHeight()); gx += b.getWidth() + 2; };
    gx += 8;
    const int groupX = gx;
    placeAt (addTrackButton);
    gx += 6; toolbarSeparators.push_back (gx); gx += 8;
    placeAt (audioButton); placeAt (pluginsButton); placeAt (presetButton);
    toolbarGroup = Rectangle<int> (groupX - 8, 4, presetButton.getRight() + 8 - (groupX - 8), toolbarHeight - 8);

    // barra di stato in basso: dispositivo a sinistra, CPU / latenza / L-R a destra
    statusBarArea = r.removeFromBottom (34);
    noDeviceArea = {};
    if (showNoDeviceBanner)
    {
        noDeviceArea = r.removeFromTop (30).reduced (4, 3);
        configureAudioButton.setBounds (noDeviceArea.reduced (3, 2).removeFromRight (140));
    }
    configureAudioButton.setVisible (showNoDeviceBanner);
    {
        auto sb = statusBarArea.reduced (14, 5);
        cpuLabel.setBounds (sb.removeFromRight (jmin (420, sb.getWidth() / 2)));
        const int pw = jmin (sb.getWidth() / 2, (int) GlyphArrangement::getStringWidth (Font (FontOptions (12.5f)), projectLabel.getText()) + 56);
        projectLabel.setBounds (sb.removeFromLeft (pw));
        statusLabel.setBounds (sb);
    }

    // catena effetti della traccia selezionata in basso (se c'e' spazio)
    chainArea = {};
    if (r.getHeight() > 520) chainArea = r.removeFromBottom (112).reduced (4, 4);
    if (chainStrip != nullptr) { chainStrip->setVisible (! chainArea.isEmpty()); chainStrip->setBounds (chainArea); }

    // master: colonna fissa a destra, separata dalle tracce
    if (masterRow != nullptr)
    {
        masterRow->setBounds (r.removeFromRight (TrackRow::stripWidth() + 4).reduced (2, 2));
        r.removeFromRight (2);
    }

    {
        // tracce a sinistra, analizzatore nello spazio che resta (se le tracce sono tante si scorrono)
        const int tracksW = rows.size() * TrackRow::stripWidth() + 44 + 6;   // + margini del viewport: niente barra di scorrimento inutile
        const int minSpec = 380;
        int vw = r.getWidth();
        if (r.getWidth() - tracksW >= minSpec) vw = tracksW;
        else if (r.getWidth() >= 2 * minSpec) vw = r.getWidth() - minSpec;
        spectrum.setVisible (vw < r.getWidth());
        auto vr = r.removeFromLeft (vw);
        if (spectrum.isVisible()) spectrum.setBounds (r.reduced (4, 2));
        r = vr;
    }
    viewport.setBounds (r.reduced (2, 2));
    undoToast.setBounds (Rectangle<int> (jmin (560, r.getWidth() - 20), 34).withCentre ({ r.getCentreX(), r.getBottom() - 30 }));
    fxDragOverlay.setBounds (getLocalBounds());
    {
        const auto vb = viewport.getBounds().toFloat();
        const auto s = jmin (vb.getWidth(), vb.getHeight()) * 0.8f;
        const auto dest = watermark.isValid() ? RectanglePlacement (RectanglePlacement::centred)
                              .appliedTo (watermark.getBounds().toFloat(), Rectangle<float> (s, s).withCentre (vb.getCentre()))
                                              : Rectangle<float>();
        if (dest != watermarkDest)
        {
            watermarkDest = dest;
            watermarkScale = 0.0f;   // la filigrana si rifa' al prossimo paint, alla risoluzione giusta
        }
    }
    repaint();

    // tracce in colonne affiancate; se non ci stanno, si scorre in orizzontale
    const int addW = 40;
    const int totalW = rows.size() * TrackRow::stripWidth() + addW + 4;
    const int contentH = viewport.getHeight() - (totalW > viewport.getWidth() ? viewport.getScrollBarThickness() : 0);
    int x = 0;
    for (auto* row : rows)
    {
        row->setBounds (x, 0, TrackRow::stripWidth(), contentH);
        x += TrackRow::stripWidth();
    }
    addRowButton.setBounds (x + 3, 2, addW - 6, contentH - 4);
    trackList.setSize (x + addW + 4, contentH);
    sparkLayer.setBounds (getLocalBounds());
    sparkLayer.toFront (false);
}

//==============================================================================
void MainComponent::showProjectMenu (Point<int> screenPos)
{
    // menu del progetto dalla barra del titolo (gli stessi comandi dei pulsanti dei file)
    PopupMenu m;
    m.addItem (1, "Nuovo progetto", newButton.isEnabled());
    m.addItem (2, "Apri progetto...", openButton.isEnabled());
    m.addSeparator();
    m.addItem (3, "Salva", saveButton.isEnabled());
    m.addItem (4, "Salva come...", saveAsButton.isEnabled());
    m.showMenuAsync (PopupMenu::Options().withTargetScreenArea (Rectangle<int> (screenPos.x, screenPos.y, 1, 1)), [this] (int r)
    {
        if (r == 1) newButton.triggerClick();
        if (r == 2) openButton.triggerClick();
        if (r == 3) saveButton.triggerClick();
        if (r == 4) saveAsButton.triggerClick();
    });
}

bool MainComponent::isLocked() const { return locked; }

void MainComponent::setLocked (bool shouldLock)
{
    locked = shouldLock;
    if (auto* s = appProperties.getUserSettings()) s->setValue ("locked", locked);
    lockButton.setButtonText (locked ? "Bloccato" : "Blocca");
    lockButton.setTooltip (locked ? "Interfaccia bloccata per il live: funzionano solo mute, solo, volume e preset.\nClic (o Ctrl+L) per sbloccare."
                                  : "Blocca l'interfaccia per il live (Ctrl+L): restano solo mute, solo, volume e preset,\ncosi' niente si cambia per sbaglio.");
    lockButton.setColour (TextButton::buttonColourId, locked ? Palette::solo : Colours::transparentBlack);
    lockButton.setColour (TextButton::textColourOffId, locked ? Colours::black : Palette::text);
    Ui::style (lockButton, locked ? "primary" : "ghost");
    for (auto* b : { &newButton, &openButton, &saveAsButton, &addTrackButton, &audioButton, &pluginsButton, &presetButton, &testButton, &addRowButton, &configureAudioButton })
        { b->setEnabled (! locked); b->setAlpha (locked ? 0.3f : 1.0f); }
    beginPresetCache();
    for (auto* r : rows) r->applyLock();
    if (masterRow != nullptr) masterRow->applyLock();
    endPresetCache();
    resized();
    repaint();
}

void MainComponent::rebuildRows()
{
    // ogni plugin avvisa quando cambiano i suoi parametri (progetto modificato); aggiungerlo due volte non conta
    for (auto& t : engine.getTracks())
        for (auto& p : t->plugins) if (p->instance != nullptr) p->instance->addListener (&pluginWatcher);
    for (auto& p : engine.getMaster().plugins) if (p->instance != nullptr) p->instance->addListener (&pluginWatcher);

    rows.clear();
    beginPresetCache();   // la cartella dei preset si legge una volta, non per ogni riga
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
    endPresetCache();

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
            {
                auto d = name.upToFirstOccurrenceOf (" (", false, false);
                shown = name + "  ->  " + d.replace ("Input", "Output");
            }
            box.addSectionHeading (shown);
            const String shortName = name.upToFirstOccurrenceOf (" (", false, false).replace ("(R)", "").replace ("(TM)", "").trim();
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
    auto& current = input ? t.inRoute : t.outRoute;
    const Route before = current;
    current = r;
    if (! (before == r))
    {
        auto apply = [this, uid = t.uid, input] (const Route& v)
        {
            auto* tr = trackByUid (uid);
            if (tr == nullptr) return false;
            (input ? tr->inRoute : tr->outRoute) = v;
            return true;   // afterUndoRedo ricollega i dispositivi e aggiorna i menu
        };
        UndoStep s;
        s.label = String (input ? "ingresso di " : "uscita di ") + t.name;
        s.undo = [apply, before] { return apply (before); };
        s.redo = [apply, r]      { return apply (r); };
        pushUndo (std::move (s));
    }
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

    if (forceReopen && ! old.empty())
    {
        // prima si staccano i vecchi dal motore e si chiudono, poi si riaprono:
        // certi driver (ASIO) non accettano lo stesso dispositivo aperto due volte
        auto detach = [this] (Track& t)
        {
            if (t.inAux != nullptr || t.outAux != nullptr)
                engine.applyRouting (t, nullptr, nullptr, t.inAux == nullptr && t.inCh >= 0, t.outKind == Track::OutMain);
        };
        for (auto& t : engine.getTracks()) detach (*t);
        detach (engine.getMaster());
        engine.setAuxDevices ({});
        old.clear();   // il motore non li referenzia piu': si possono chiudere
    }

    auto getAux = [&] (const String& name, bool input) -> AuxDevice*
    {
        for (auto& a : auxDevices) if (a->name == name && a->isInput == input) return a.get();
        for (auto& a : old)
            if (a != nullptr && a->name == name && a->isInput == input)
            {
                if (! forceReopen && a->isOpen())
                {
                    auxDevices.push_back (std::move (a));
                    return auxDevices.back().get();
                }
                // fermo (scollegato o driver azzerato): si chiude prima di riaprirlo, mai due istanze aperte insieme.
                // L'oggetto resta vivo finche' il motore lo referenzia (usa solo il FIFO, non il dispositivo)
                a->close();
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

void MainComponent::buildPreviewSession()
{
    using K = AuditionFx::Kind;
    struct Demo { const char* name; std::initializer_list<K> fx; bool open; };
    for (auto& d : { Demo { "Voce", { K::parametricEQ, K::compressor, K::hardLimiter }, true },
                     Demo { "Chitarra", { K::dynamics, K::parametricEQ }, false }, Demo { "Synth", {}, false } })
    {
        auto* t = engine.addTrack (d.name, Palette::trackColour ((int) engine.getTracks().size()));
        t->inRoute = { "", 0, d.open };
        t->fxExpanded = d.open;
        for (auto k : d.fx)
        {
            String err;
            engine.addPlugin (*t, builtinFxDescription (k), err);
        }
    }
    engine.getTracks()[1]->mute = true;
    engine.getTracks()[2]->gainDb = -6.0f;
    engine.getTracks()[2]->pan = 0.3f;
    String err;
    engine.addPlugin (engine.getMaster(), builtinFxDescription (AuditionFx::Kind::hardLimiter), err);
    trackCounter = 3;
}

bool MainComponent::handleShortcut (const KeyPress& k)
{
    const auto mods = k.getModifiers();
    const int code = k.getKeyCode();
    if (fxDrag.active && k.getKeyCode() == KeyPress::escapeKey) { cancelFxDrag(); return true; }   // annulla il trascinamento
    if (mods.isAltDown()) return false;   // AltGr (= Ctrl+Alt su Windows) scrive caratteri come il simbolo dell'euro
    if (mods.isCommandDown())
    {
        const auto key = CharacterFunctions::toLowerCase ((juce_wchar) code);
        if (key == 'l') { setLocked (! locked); return true; }
        if (locked && (key != 's' || mods.isShiftDown())) { showStatus ("Interfaccia bloccata: Ctrl+L per sbloccare"); return true; }
        if (key == 'n') { newProject(); return true; }
        if (key == 'o') { openProject(); return true; }
        if (key == 's') { saveProject (mods.isShiftDown()); return true; }
        if (key == 't') { addTrack(); return true; }
        if (key == 'z') { if (mods.isShiftDown()) redoLast(); else undoLast(); return true; }
        if (key == 'y') { redoLast(); return true; }
        if (key == 'e') { if (auto* row = rowFor (selectedTrack)) row->openAddFx(); return true; }
        return false;
    }

    // senza modificatori: lavorano sulla traccia selezionata (clic su una riga per sceglierla)
    std::vector<Track*> order;
    for (auto& t : engine.getTracks()) order.push_back (t.get());
    order.push_back (&engine.getMaster());
    const auto it = std::find (order.begin(), order.end(), selectedTrack);
    const int pos = it == order.end() ? -1 : (int) (it - order.begin());

    if (code == KeyPress::upKey || code == KeyPress::downKey)
    {
        const int next = pos < 0 ? 0 : jlimit (0, (int) order.size() - 1, pos + (code == KeyPress::upKey ? -1 : 1));
        selectTrack (order[(size_t) next]);
        return true;
    }
    auto* row = rowFor (selectedTrack);
    if (row == nullptr) return false;
    const auto ch = CharacterFunctions::toLowerCase (k.getTextCharacter());
    if (ch == 'm') { row->toggleMute(); return true; }
    if (ch == 's') { row->toggleSolo(); return true; }
    if (code == KeyPress::deleteKey) { if (! locked) removeTrack (*selectedTrack); return true; }
    if (code == KeyPress::escapeKey) { selectTrack (nullptr); return true; }
    return false;
}

void MainComponent::addTrack()
{
    const int index = (int) engine.getTracks().size();
    String name;
    do name = "Traccia " + String (++trackCounter);   // mai un nome gia' usato (anche se rinominata a mano)
    while (std::any_of (engine.getTracks().begin(), engine.getTracks().end(), [&name] (auto& x) { return x->name == name; }));
    auto* t = engine.addTrack (name, Palette::trackColour (index));
    resolveRouting (false);
    rebuildRows();
    viewport.setViewPosition (trackList.getWidth(), 0);
    selectTrack (t);
    auto held = std::make_shared<HeldTrack>();
    UndoStep s;
    s.label = "aggiunta di " + t->name;
    s.undo = [this, h = held.get(), uid = t->uid]
    {
        auto* tr = trackByUid (uid);
        if (tr == nullptr) return false;
        rows.clear();
        closeWindowsFor (*tr);
        int i = 0;
        h->t = engine.detachTrack (tr, i);
        return true;
    };
    s.redo = [this, h = held.get(), index]
    {
        if (h->t == nullptr) return false;
        engine.insertTrack (std::move (h->t), index);
        return true;
    };
    s.keep = held;
    pushUndo (std::move (s));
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
    // niente conferma: c'e' "Annulla" per qualche secondo (piu' rapido durante un live)
    if (! t.isMaster) removeTrackNow (t);
}

void MainComponent::removeTrackNow (Track& t)
{
    // asincrono: spesso parte da un pulsante della riga stessa, che verra' distrutta
    MessageManager::callAsync ([safe = Component::SafePointer<MainComponent> (this), tp = &t]
    {
        if (safe != nullptr) safe->removeTrackImmediately (tp);
    });
}

void MainComponent::removeTrackImmediately (Track* tp)
{
    completePendingLoads();
    if (! trackExists (tp) || tp == &engine.getMaster()) return;
    rows.clear();   // le righe fanno riferimento alla traccia: eliminale prima
    closeWindowsFor (*tp);
    if (selectedTrack == tp) selectedTrack = nullptr;
    const String name = tp->name;
    int index = 0;
    auto held = std::make_shared<HeldTrack>();
    held->t = engine.detachTrack (tp, index);
    rebuildRows();
    UndoStep s;
    s.label = "eliminazione di " + name;
    s.undo = [this, h = held.get(), index]
    {
        if (h->t == nullptr) return false;
        selectedTrack = engine.insertTrack (std::move (h->t), index);
        return true;
    };
    s.redo = [this, h = held.get(), uid = tp->uid]
    {
        auto* t = trackByUid (uid);
        if (t == nullptr || t->isMaster) return false;
        rows.clear();
        closeWindowsFor (*t);
        int i = 0;
        h->t = engine.detachTrack (t, i);
        return true;
    };
    s.keep = held;
    pushUndo (std::move (s), "Traccia \"" + name + "\" eliminata");
}

Track* MainComponent::trackByUid (int uid)
{
    if (engine.getMaster().uid == uid) return &engine.getMaster();
    for (auto& t : engine.getTracks()) if (t->uid == uid) return t.get();
    return nullptr;
}

PluginSlot* MainComponent::slotByUid (int uid, Track** owner)
{
    auto find = [uid, owner] (Track& t) -> PluginSlot*
    {
        for (auto& s : t.plugins) if (s->uid == uid) { if (owner != nullptr) *owner = &t; return s.get(); }
        return nullptr;
    };
    for (auto& t : engine.getTracks()) if (auto* s = find (*t)) return s;
    return find (engine.getMaster());
}

void MainComponent::pushUndo (UndoStep step, const String& toastMessage)
{
    step.time = Time::getMillisecondCounter();
    redoStack.clear();
    undoStack.push_back (std::move (step));
    while (undoStack.size() > 200) undoStack.pop_front();   // i passi piu' vecchi (e cio' che tengono) si liberano
    if (toastMessage.isEmpty())
        undoToast.setVisible (false);   // "Annulla" del messaggio deve annullare proprio l'azione annunciata
    else
    {
        undoUntil = Time::getMillisecondCounter() + 8000;
        undoToast.text.setText (toastMessage, dontSendNotification);
        undoToast.setVisible (true);
        undoToast.toFront (false);
        resized();
    }
    markDirty();
}

void MainComponent::setDeviceStatus (const String& text)
{
    deviceStatus = text;
    if (statusRestoreAt == 0) statusLabel.setText (text, dontSendNotification);
}

void MainComponent::showStatus (const String& message)
{
    statusLabel.setText (message, dontSendNotification);
    statusLabel.setColour (Label::textColourId, Palette::text);
    statusRestoreAt = Time::getMillisecondCounter() + 2500;
}

void MainComponent::clearUndo()
{
    undoStack.clear();
    redoStack.clear();
    undoToast.setVisible (false);
}

void MainComponent::afterUndoRedo (bool valuesOnly)
{
    undoToast.setVisible (false);
    if (valuesOnly)   // volume, pan, mute, solo, mono, nome: niente da ricollegare o ricostruire
    {
        for (auto* r : rows) r->refreshControls();
        if (masterRow != nullptr) masterRow->refreshControls();
        markDirty();
        return;
    }
    if (selectedTrack != nullptr && ! trackExists (selectedTrack)) selectedTrack = nullptr;
    resolveRouting (false);
    rebuildRows();
    markDirty();
}

void MainComponent::undoLast()
{
    if (undoStack.empty()) { showStatus ("Niente da annullare"); return; }
    auto step = std::move (undoStack.back());
    undoStack.pop_back();
    // un passo che non si puo' piu' applicare (es. l'effetto e' stato sostituito da un preset) si scarta,
    // senza passare in silenzio a un'azione piu' vecchia
    if (! step.undo()) { showStatus ("Non piu' annullabile: " + step.label); return; }
    showStatus ("Annullato: " + step.label);
    const bool valuesOnly = step.valuesOnly;
    redoStack.push_back (std::move (step));
    afterUndoRedo (valuesOnly);
}

void MainComponent::redoLast()
{
    if (redoStack.empty()) { showStatus ("Niente da ripetere"); return; }
    auto step = std::move (redoStack.back());
    redoStack.pop_back();
    if (! step.redo()) { showStatus ("Non piu' ripetibile: " + step.label); return; }
    showStatus ("Ripetuto: " + step.label);
    step.coalesceKey = 0;   // non si fonde con i cambi successivi
    const bool valuesOnly = step.valuesOnly;
    undoStack.push_back (std::move (step));
    afterUndoRedo (valuesOnly);
}

void MainComponent::recordValue (Track& t, int what, float before, float after)
{
    markDirty();
    if (before == after) return;
    struct Change { int uid, what; float before, after; };
    const int key = t.uid * 8 + what + 1;
    // fader e pan: i valori di un trascinamento (o della rotella) diventano un solo passo
    if (what <= 1 && ! undoStack.empty() && undoStack.back().coalesceKey == key
        && Time::getMillisecondCounter() - undoStack.back().time < 1500)
    {
        static_cast<Change*> (undoStack.back().keep.get())->after = after;
        undoStack.back().time = Time::getMillisecondCounter();
        redoStack.clear();
        return;
    }
    auto c = std::make_shared<Change> (Change { t.uid, what, before, after });
    auto apply = [this, raw = c.get()] (bool undo)
    {
        auto* tr = trackByUid (raw->uid);
        if (tr == nullptr) return false;
        const float v = undo ? raw->before : raw->after;
        switch (raw->what)
        {
            case 0: tr->gainDb = v; break;
            case 1: tr->pan = v; break;
            case 2: tr->mute = v > 0.5f; break;
            case 3: tr->solo = v > 0.5f; break;
            default: tr->monoToStereo = v > 0.5f; break;
        }
        return true;
    };
    const char* names[] = { "volume", "pan", "mute", "solo", "mono" };
    UndoStep s;
    s.label = String (names[jlimit (0, 4, what)]) + " di " + t.name;
    s.undo = [apply] { return apply (true); };
    s.redo = [apply] { return apply (false); };
    s.keep = c;
    s.coalesceKey = what <= 1 ? key : 0;
    s.valuesOnly = true;
    pushUndo (std::move (s));
}

void MainComponent::recordRename (Track& t, const String& before, const String& after)
{
    if (before == after) return;
    UndoStep s;
    s.label = "nome di " + after;
    // anche i titoli delle finestre dei plugin seguono il nome
    auto apply = [this] (int uid, const String& name)
    {
        auto* tr = trackByUid (uid);
        if (tr == nullptr) return false;
        tr->name = name;
        for (auto& p : tr->plugins) retitlePluginWindow (*p, *tr);
        return true;
    };
    s.undo = [apply, uid = t.uid, before] { return apply (uid, before); };
    s.redo = [apply, uid = t.uid, after]  { return apply (uid, after); };
    s.valuesOnly = true;
    pushUndo (std::move (s));
}

void MainComponent::recordPower (Track& t, PluginSlot& slot, bool before)
{
    UndoStep s;
    s.label = "accensione di " + slot.description.name + " (" + t.name + ")";
    s.undo = [this, uid = slot.uid, before] { auto* p = slotByUid (uid); if (p == nullptr) return false; p->bypassed = before;   return true; };
    s.redo = [this, uid = slot.uid, before] { auto* p = slotByUid (uid); if (p == nullptr) return false; p->bypassed = ! before; return true; };
    pushUndo (std::move (s));
}

std::unique_ptr<XmlElement> MainComponent::chainSnapshot (Track& t)
{
    completePendingLoads();
    return PresetIO::chainToXml (t);
}

bool MainComponent::applyChainXml (Track& t, const XmlElement& xml)
{
    Track tmp;
    const auto warnings = PresetIO::loadChainXml (engine, tmp, xml, [this] (const PluginDescription& d) { return resolveDescription (d); });
    closeWindowsFor (t);
    engine.replacePlugins (t, std::move (tmp.plugins));   // con dissolvenza incrociata
    return warnings.isEmpty();
}

void MainComponent::pushChainChange (Track& t, std::unique_ptr<XmlElement> before, const String& presetBefore, bool incompleteBefore, const String& label)
{
    struct Chains { std::unique_ptr<XmlElement> before, after; String presetBefore, presetAfter; bool incompleteBefore = false, incompleteAfter = false; };
    auto c = std::make_shared<Chains>();
    c->incompleteBefore = incompleteBefore;
    c->before = std::move (before);
    c->after = chainSnapshot (t);
    c->presetBefore = presetBefore;
    c->presetAfter = t.activePreset;
    c->incompleteAfter = t.presetIncomplete;
    auto apply = [this, uid = t.uid, raw = c.get()] (bool undo)
    {
        auto* tr = trackByUid (uid);
        if (tr == nullptr) return false;
        // prima di tornare indietro si fotografa la catena attuale: le regolazioni fatte nel frattempo si rifanno con Ripeti
        auto current = chainSnapshot (*tr);
        const bool currentIncomplete = tr->presetIncomplete;
        const auto& target = undo ? raw->before : raw->after;
        const bool complete = target == nullptr || applyChainXml (*tr, *target);
        (undo ? raw->after : raw->before) = std::move (current);
        (undo ? raw->incompleteAfter : raw->incompleteBefore) = currentIncomplete;
        tr->activePreset = undo ? raw->presetBefore : raw->presetAfter;
        // un preset caricato a meta' (plugin mancanti) non deve essere sovrascritto dalla catena ridotta
        tr->presetIncomplete = (undo ? raw->incompleteBefore : raw->incompleteAfter) || ! complete;
        return true;
    };
    UndoStep s;
    s.label = label;
    s.undo = [apply] { return apply (true); };
    s.redo = [apply] { return apply (false); };
    s.keep = c;
    pushUndo (std::move (s));
}

void MainComponent::movePluginTo (Track& t, PluginSlot* slot, int newIndex)
{
    if (! trackExists (&t)) return;
    completePendingLoads();   // la catena deve essere completa prima di spostare
    const int from = AudioEngine::indexOfPlugin (t, slot);
    if (! engine.movePluginTo (t, slot, newIndex)) { rebuildRows(); return; }   // stessa posizione: niente da salvare
    recordPluginMove (t, *slot, from);
    rebuildRows();
}

void MainComponent::recordPluginMove (Track& t, PluginSlot& slot, int from)
{
    const int to = AudioEngine::indexOfPlugin (t, &slot);
    if (from < 0 || to < 0 || from == to) return;
    auto move = [this, uid = slot.uid] (int index)
    {
        Track* tr = nullptr;
        auto* p = slotByUid (uid, &tr);
        return p != nullptr && engine.movePluginTo (*tr, p, index);
    };
    UndoStep s;
    s.label = "spostamento di " + slot.description.name;
    s.undo = [move, from] { return move (from); };
    s.redo = [move, to]   { return move (to); };
    pushUndo (std::move (s));
}

void MainComponent::movePluginToTrack (Track& from, PluginSlot* slot, Track& to, int index)
{
    if (slot == nullptr || ! trackExists (&from) || ! trackExists (&to)) return;
    if (&from == &to) { movePluginTo (from, slot, index); return; }
    completePendingLoads();   // le catene devono essere complete prima di spostare
    const int fromIndex = AudioEngine::indexOfPlugin (from, slot);
    if (fromIndex < 0 || ! engine.movePluginToTrack (from, slot, to, index)) { rebuildRows(); return; }
    const int toIndex = AudioEngine::indexOfPlugin (to, slot);

    // annulla/ripeti: effetto e tracce si ritrovano per uid
    auto move = [this, uid = slot->uid] (int trackUid, int idx)
    {
        Track* cur = nullptr;
        auto* p = slotByUid (uid, &cur);
        auto* dest = trackByUid (trackUid);
        if (p == nullptr || dest == nullptr) return false;
        const bool ok = cur == dest ? engine.movePluginTo (*dest, p, idx)
                                    : engine.movePluginToTrack (*cur, p, *dest, idx);
        if (ok) retitlePluginWindow (*p, *dest);
        return ok;
    };
    UndoStep s;
    s.label = "spostamento di " + slot->description.name + " su " + to.name;
    s.undo = [move, uid = from.uid, fromIndex] { return move (uid, fromIndex); };
    s.redo = [move, uid = to.uid, toIndex]     { return move (uid, toIndex); };
    pushUndo (std::move (s));
    markDirty();
    retitlePluginWindow (*slot, to);
    rebuildRows();
}

void MainComponent::retitlePluginWindow (PluginSlot& slot, const Track& t)
{
    for (auto* w : pluginWindows)
        if (&w->slot == &slot)
            w->setName (slot.description.name + "  -  " + t.name);   // come in openPluginWindow
}

//==============================================================================
//  Trascinamento degli effetti: riordino nella traccia o spostamento su un'altra traccia / sul master
//==============================================================================
TrackRow* MainComponent::rowAtScreen (Point<int> sp) const
{
    // visibile lungo tutta la catena dei genitori (come isShowing, ma vale anche per le immagini dei test fuori schermo)
    auto visible = [] (const Component& c) { for (auto* x = &c; x->getParentComponent() != nullptr; x = x->getParentComponent()) if (! x->isVisible()) return false; return true; };
    auto contains = [sp, visible] (const Component& c) { return visible (c) && c.getLocalBounds().contains (c.getLocalPoint (nullptr, sp)); };
    if (masterRow != nullptr && contains (*masterRow)) return masterRow.get();
    if (! contains (viewport)) return nullptr;   // le colonne scorse fuori vista non contano
    for (auto* r : rows)
        if (contains (*r)) return r;
    return nullptr;
}

void MainComponent::beginFxDrag (Track& t, PluginSlot& slot, Component& source, Point<int> sp)
{
    if (locked || ! trackExists (&t) || AudioEngine::indexOfPlugin (t, &slot) < 0) return;
    if (fxDrag.active) finishFxDrag();
    fxDrag.active = true;
    fxDrag.slotUid = slot.uid;
    fxDrag.targetUid = 0;
    fxDrag.targetIndex = -1;
    fxDrag.source = &source;
    fxDrag.lastScreen = sp;
    source.setAlpha (0.4f);   // l'originale resta al suo posto, attenuato
    fxDragOverlay.setBounds (getLocalBounds());
    fxDragOverlay.start (slot.description.name);
    updateFxDrag (sp);
}

void MainComponent::updateFxDrag (Point<int> sp)
{
    if (! fxDrag.active) return;
    fxDrag.lastScreen = sp;
    fxDrag.targetUid = 0;
    fxDrag.targetIndex = -1;
    Rectangle<int> line, header;
    if (auto* row = rowAtScreen (sp))
    {
        Rectangle<int> l, h;
        fxDrag.targetIndex = row->dropTargetAt (row->getLocalPoint (nullptr, sp), l, h);
        fxDrag.targetUid = row->track.uid;
        // le colonne delle tracce si vedono solo dentro il viewport
        const auto clip = row == masterRow.get() ? masterRow->getBounds() : viewport.getBounds();
        if (! l.isEmpty()) line   = fxDragOverlay.getLocalArea (row, l).getIntersection (clip);
        if (! h.isEmpty()) header = fxDragOverlay.getLocalArea (row, h).getIntersection (clip);
    }
    fxDragOverlay.update (fxDragOverlay.getLocalPoint (nullptr, sp), line, header, fxDrag.targetUid != 0);
}

void MainComponent::endFxDrag (Point<int> sp)
{
    if (! fxDrag.active) return;   // gia' annullato (Esc)
    updateFxDrag (sp);
    const int slotUid = fxDrag.slotUid, toUid = fxDrag.targetUid, index = fxDrag.targetIndex;
    finishFxDrag();
    if (toUid == 0 || index < 0) { showStatus ("Spostamento annullato"); return; }   // rilasciato fuori da una traccia

    // asincrono: lo spostamento ricostruisce le righe, compreso il pulsante che sta ricevendo il rilascio
    MessageManager::callAsync ([safe = Component::SafePointer<MainComponent> (this), slotUid, toUid, index]
    {
        if (safe == nullptr || safe->locked) return;
        safe->completePendingLoads();
        Track* from = nullptr;
        auto* slot = safe->slotByUid (slotUid, &from);
        auto* to = safe->trackByUid (toUid);
        if (slot == nullptr || from == nullptr || to == nullptr) return;
        if (from == to)
        {
            // index e' la posizione "prima dell'effetto index" nell'elenco di partenza
            const int cur = AudioEngine::indexOfPlugin (*from, slot);
            safe->movePluginTo (*from, slot, index > cur ? index - 1 : index);
        }
        else
            safe->movePluginToTrack (*from, slot, *to, index);
    });
}

void MainComponent::cancelFxDrag()
{
    if (! fxDrag.active) return;
    finishFxDrag();
    showStatus ("Spostamento annullato");
}

void MainComponent::finishFxDrag()
{
    if (fxDrag.source != nullptr) fxDrag.source->setAlpha (1.0f);
    fxDrag.source = nullptr;
    fxDrag.active = false;
    fxDragOverlay.stop();
}

void MainComponent::fxDragTick()
{
    if (! fxDrag.active) return;
    // Esc (anche senza focus da tastiera), riga ricostruita nel frattempo o interfaccia bloccata: si annulla
    if (fxDrag.source == nullptr || locked || KeyPress::isKeyCurrentlyDown (KeyPress::escapeKey))
    {
        cancelFxDrag();
        return;
    }
    // vicino ai bordi del viewport le tracce scorrono, per raggiungere quelle fuori vista
    const auto p = viewport.getLocalPoint (nullptr, fxDrag.lastScreen);
    if (p.y < 0 || p.y >= viewport.getHeight()) return;
    const int edge = 40, w = viewport.getWidth();
    int dx = 0;
    if (p.x >= 0 && p.x < edge)          dx = -jmax (4, (edge - p.x) / 2);
    else if (p.x >= w - edge && p.x < w) dx =  jmax (4, (p.x - (w - edge)) / 2);
    if (dx == 0) return;
    const auto before = viewport.getViewPosition();
    viewport.setViewPosition (before.x + dx, before.y);
    if (viewport.getViewPosition() != before) updateFxDrag (fxDrag.lastScreen);
}

void MainComponent::markDirty()
{
    sessionChanged = true;
    sessionOnDisk = false;
    if (dirty) return;
    dirty = true;
    updateTitle();
}

void MainComponent::setClean()
{
    dirty = false;
    pluginWatcher.changed = false;
    updateTitle();
}

void MainComponent::confirmDiscard (std::function<void()> proceed)
{
    if (! dirty) { proceed(); return; }
    const String name = currentFile != File() ? currentFile.getFileNameWithoutExtension() : String ("il progetto");
    AlertWindow::showAsync (MessageBoxOptions().withIconType (MessageBoxIconType::QuestionIcon)
                                               .withTitle ("Modifiche non salvate")
                                               .withMessage ("Salvare le modifiche a " + name + "?")
                                               .withButton ("Salva", 1)
                                               .withButton ("Non salvare", 2)
                                               .withButton ("Annulla", 0),
        [safe = Component::SafePointer<MainComponent> (this), proceed] (int r)
        {
            if (safe == nullptr || r == 0) return;
            if (r == 1) safe->saveProject (false, proceed);
            else        proceed();
        });
}

void MainComponent::selectTrack (Track* t)
{
    if (t == selectedTrack) return;
    if (auto* old = rowFor (selectedTrack)) old->repaint();
    selectedTrack = t;
    if (auto* row = rowFor (t))
    {
        row->repaint();
        // tienila visibile nell'elenco (selezione da tastiera)
        if (row != masterRow.get())
        {
            const auto b = row->getBounds();
            auto view = viewport.getViewArea();
            if (b.getX() < view.getX())              viewport.setViewPosition (b.getX(), view.getY());
            else if (b.getRight() > view.getRight()) viewport.setViewPosition (b.getRight() - view.getWidth(), view.getY());
        }
    }
}

TrackRow* MainComponent::rowFor (const Track* t) const
{
    if (t == nullptr) return nullptr;
    for (auto* r : rows) if (&r->track == t) return r;
    if (masterRow != nullptr && &masterRow->track == t) return masterRow.get();
    return nullptr;
}

void MainComponent::moveTrack (Track& t, int delta)
{
    const int from = engine.indexOfTrack (&t);
    engine.moveTrack (&t, delta);
    const int to = engine.indexOfTrack (&t);
    if (from != to)
    {
        UndoStep s;
        s.label = "spostamento di " + t.name;
        s.undo = [this, uid = t.uid, from] { auto* tr = trackByUid (uid); return tr != nullptr && engine.moveTrackTo (tr, from); };
        s.redo = [this, uid = t.uid, to]   { auto* tr = trackByUid (uid); return tr != nullptr && engine.moveTrackTo (tr, to); };
        pushUndo (std::move (s));
    }
    MessageManager::callAsync ([safe = Component::SafePointer<MainComponent> (this)]
    {
        if (safe != nullptr) safe->rebuildRows();
    });
}

//==============================================================================
void MainComponent::showAddPluginMenu (Track& track, Component& target)
{
    // completePendingLoads puo' ricostruire le righe e cancellare il pulsante che ha aperto il menu
    Component::SafePointer<Component> safeTarget (&target);
    completePendingLoads();   // il nuovo effetto va dopo quelli della sessione, non in mezzo
    auto types = knownPlugins.getTypes();
    types.removeIf ([] (const PluginDescription& d) { return d.isInstrument; });

    PopupMenu m;
    const auto internalFx = AuditionFx::allDescriptions();
    // effetti integrati in primo piano: funzionano subito, anche senza nessun plugin installato
    m.addSectionHeader ("Effetti integrati");
    for (int i = 0; i < internalFx.size(); ++i)
        m.addItem (1 + i, internalFx.getReference (i).name);
    m.addSeparator();
    if (types.isEmpty())
    {
        m.addItem (-1, "Plugin VST/VST3: nessuno trovato (Gestione plugin -> Scansiona)", true);
    }
    else
    {
        PopupMenu vst;
        KnownPluginList::addToMenu (vst, types, KnownPluginList::sortByManufacturer);
        m.addSubMenu ("Plugin VST/VST3", vst);
        m.addSeparator();
        m.addItem (-1, "Gestione plugin...");
    }

    auto* trackPtr = &track;
    const auto opts = safeTarget != nullptr ? PopupMenu::Options().withTargetComponent (safeTarget.getComponent())
                                            : PopupMenu::Options().withMousePosition();
    m.showMenuAsync (opts,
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
        {
            auto held = std::make_shared<HeldSlot>();
            UndoStep s;
            s.label = "aggiunta di " + chosen.name;
            s.undo = [this, h = held.get(), uid = slot->uid]
            {
                Track* t = nullptr;
                auto* p = slotByUid (uid, &t);
                if (p == nullptr) return false;
                closeWindowFor (*p);
                rows.clear();
                int i = 0;
                h->s = engine.detachPlugin (*t, p, i);
                h->index = i;
                h->owner = t->uid;
                return h->s != nullptr;
            };
            s.redo = [this, h = held.get()]
            {
                auto* t = trackByUid (h->owner);
                if (t == nullptr || h->s == nullptr) return false;
                engine.insertPlugin (*t, std::move (h->s), h->index);
                return true;
            };
            s.keep = held;
            pushUndo (std::move (s));
        }
        openPluginWindow (*slot, trackPtr->name);
    });
}

void MainComponent::showSlotMenu (Track& track, PluginSlot& slot, Component& target)
{
    PopupMenu m;
    m.addItem (1, "Apri editor");
    m.addItem (2, "Bypass", true, slot.bypassed.load());
    m.addSeparator();
    m.addItem (3, "Sposta in alto");
    m.addItem (4, "Sposta in basso");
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
        if (r == 5) { removeSlot (*trackPtr, slotPtr); return; }
        if (slotPtr->crashed.load() && r != 3 && r != 4) { openPluginWindow (*slotPtr, trackPtr->name); return; }   // solo l'avviso
        markDirty();
        if (r == 2) { const bool b = slotPtr->bypassed.load(); slotPtr->bypassed = ! b; recordPower (*trackPtr, *slotPtr, b); }
        if (r == 3 || r == 4)
        {
            completePendingLoads();
            const int from = AudioEngine::indexOfPlugin (*trackPtr, slotPtr);
            engine.movePlugin (*trackPtr, slotPtr, r == 3 ? -1 : 1);
            recordPluginMove (*trackPtr, *slotPtr, from);
        }
        if (r == 6)
        {
            launchChooser ("Importa preset plugin", "*.fxp;*.fxb;*.vstpreset;*.bmpreset;*.txt", false, {}, [this, uid = slotPtr->uid] (const File& f)
            {
                auto* slotPtr = slotByUid (uid);   // lo slot puo' essere stato tolto mentre la finestra era aperta
                if (slotPtr == nullptr || slotPtr->instance == nullptr) return;
                if (auto* apo = dynamic_cast<AuditionFx::ApoEQ*> (slotPtr->instance.get()))
                {
                    showWarnings ("Equalizer APO", apo->importFile (f));
                    return;
                }
                String err;
                if (! PresetIO::loadPluginPreset (*slotPtr->instance, f, &err, slotPtr))
                    showWarnings ("Preset", { "Impossibile caricare " + f.getFileName() + " in " + slotPtr->description.name
                                              + (err.isNotEmpty() ? " (" + err + ")" : String()) });
            });
            return;
        }
        if (r == 7)
        {
            if (slotPtr->instance == nullptr) return;
            auto ext = PresetIO::presetExtensionFor (*slotPtr->instance);
            launchChooser ("Esporta preset plugin", "*" + ext + ";*.bmpreset", true, slotPtr->description.name + ext, [this, uid = slotPtr->uid] (const File& f)
            {
                auto* slotPtr = slotByUid (uid);
                if (slotPtr == nullptr || slotPtr->instance == nullptr) return;
                bool crashed = false;
                if (! PresetIO::savePluginPreset (*slotPtr->instance, f, &crashed))
                {
                    if (crashed) slotPtr->crashed = true;   // come negli altri casi: il plugin bloccato non viene piu' chiamato
                    showWarnings ("Preset", { "Impossibile salvare il preset di " + slotPtr->description.name
                                              + (crashed ? String (" (il plugin si e' bloccato)") : String()) });
                    if (crashed) rebuildRows();
                }
            });
            return;
        }
        rebuildRows();
    });
}

void MainComponent::mouseDown (const MouseEvent& e)
{
    // la barra in alto fa da barra del titolo: trascinandola si sposta la finestra
    draggingWindow = false;
    if (e.eventComponent != this || e.y >= toolbarHeight || e.mods.isPopupMenu()) return;
    if (auto* w = dynamic_cast<ResizableWindow*> (getTopLevelComponent()); w != nullptr && ! w->isFullScreen() && ! (bool) w->getProperties()["bq.maximised"])
    {
        draggingWindow = true;
        windowDragger.startDraggingComponent (w, e.getEventRelativeTo (w));
    }
}

void MainComponent::mouseDrag (const MouseEvent& e)
{
    if (draggingWindow)
        if (auto* w = getTopLevelComponent())
            windowDragger.dragComponent (w, e.getEventRelativeTo (w), nullptr);
}

void MainComponent::mouseDoubleClick (const MouseEvent& e)
{
    if (e.eventComponent == this && e.y < toolbarHeight)
        if (auto* w = dynamic_cast<DocumentWindow*> (getTopLevelComponent())) { w->maximiseButtonPressed(); maxButton.repaint(); }
}

void MainComponent::mouseUp (const MouseEvent& e)
{
    draggingWindow = false;
    if (e.eventComponent == &cpuLabel && ! e.mods.isPopupMenu())
        showLatencyPanel();
}

void MainComponent::checkCrashedPlugins()
{
    StringArray names;
    auto scan = [&names] (Track& t)
    {
        for (auto& s : t.plugins)
            if (s->crashed.load() && ! s->crashReported)
            {
                s->crashReported = true;   // escluso dal motore tramite "crashed": il bypass scelto dall'utente resta com'e' nel salvataggio
                names.add (s->description.name + " (" + t.name + ")");
            }
    };
    for (auto& t : engine.getTracks()) scan (*t);
    scan (engine.getMaster());
    if (names.isEmpty()) return;

    for (auto* r : rows) r->rebuildFx();
    if (masterRow != nullptr) masterRow->rebuildFx();
    AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "Plugin bloccato",
        "Il plugin " + names.joinIntoString (", ") + " si e' bloccato ed e' stato escluso.\n\n"
        "L'audio continua senza quell'effetto. Il plugin resta escluso: rimuovilo e riaggiungilo, "
        "oppure riapri la sessione o riavvia il programma, per riprovarlo; se succede spesso, aggiorna o sostituisci il plugin.");
}

void MainComponent::switchDeviceType (const String& type)
{
    // stesso ingresso e uscita (se esistono col nuovo driver); se qualcosa non va si torna al driver di prima
    const auto before = deviceManager.getAudioDeviceSetup();
    const auto oldType = deviceManager.getCurrentAudioDeviceType();
    deviceManager.setCurrentAudioDeviceType (type, true);
    String error;
    if (auto* t = deviceManager.getCurrentDeviceTypeObject())
    {
        t->scanForDevices();
        auto s = deviceManager.getAudioDeviceSetup();
        if (t->getDeviceNames (false).contains (before.outputDeviceName)) s.outputDeviceName = before.outputDeviceName;
        if (t->getDeviceNames (true).contains (before.inputDeviceName))   s.inputDeviceName  = before.inputDeviceName;
        s.sampleRate = 0.0;   // si prova a tenere la stessa frequenza solo se il nuovo driver la supporta (vedi sotto)
        s.bufferSize = 0;   // il predefinito del nuovo driver (di solito piccolo)
        s.inputChannels = before.inputChannels;   s.useDefaultInputChannels = before.useDefaultInputChannels;
        s.outputChannels = before.outputChannels; s.useDefaultOutputChannels = before.useDefaultOutputChannels;
        error = deviceManager.setAudioDeviceSetup (s, true);
        // frequenze lette dal dispositivo attivo (niente seconda istanza dello stesso driver: con ASIO non si puo')
        if (error.isEmpty())
            if (auto* d = deviceManager.getCurrentAudioDevice())
                if (d->getAvailableSampleRates().contains (before.sampleRate) && std::abs (d->getCurrentSampleRate() - before.sampleRate) > 0.5)
                {
                    auto same = deviceManager.getAudioDeviceSetup();
                    same.sampleRate = before.sampleRate;
                    if (deviceManager.setAudioDeviceSetup (same, true).isNotEmpty())
                        error = deviceManager.setAudioDeviceSetup (s, true);   // non va: si torna alla frequenza del driver
                }
    }
    if (error.isNotEmpty() || deviceManager.getCurrentAudioDevice() == nullptr)
    {
        deviceManager.setCurrentAudioDeviceType (oldType, true);
        const auto restoreError = deviceManager.setAudioDeviceSetup (before, true);
        const bool restored = restoreError.isEmpty() && deviceManager.getCurrentAudioDevice() != nullptr;
        AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "Driver audio",
                                          "\"" + type + "\" non funziona con questi dispositivi" + (error.isNotEmpty() ? ":\n" + error : String())
                                          + (restored ? "\n\nResta il driver di prima (" + oldType + ")."
                                                      : "\n\nAnche il ritorno al driver di prima (" + oldType + ") non e' riuscito"
                                                        + (restoreError.isNotEmpty() ? ":\n" + restoreError : String())
                                                        + "\n\nScegli la scheda audio da Audio..."));
        return;
    }
    showStatus ("Driver audio: " + type + " (per tornare indietro: Audio...)");
}

int MainComponent::currentXRuns()
{
    auto* d = deviceManager.getCurrentAudioDevice();
    return d != nullptr ? d->getXRunCount() : -1;   // -1 = il driver non lo dice
}

void MainComponent::showLatencyPanel()
{
    auto* dev = deviceManager.getCurrentAudioDevice();
    const double sr = dev != nullptr ? jmax (1.0, dev->getCurrentSampleRate()) : 48000.0;
    auto ms = [sr] (int samples) { return String (samples * 1000.0 / sr, 1) + " ms"; };

    PopupMenu m;
    {
        m.addSectionHeader ("Stabilita' dell'audio");
        const int over = engine.overloads.load();
        const auto last = engine.lastOverloadMs.load();
        const float worst = engine.worstBlockLoad.exchange (0.0f) * 100.0f;
        PopupMenu::Item a ("Blocchi troppo lenti: " + String (over)
                           + (over > 0 ? "  (ultimo " + String ((int) ((Time::getMillisecondCounter() - last) / 1000)) + " s fa)" : String()));
        a.itemID = -1; a.isEnabled = false;
        if (over > 0) a.colour = Palette::danger;
        m.addItem (a);
        m.addItem (-1, "Blocco piu' pesante dall'ultima apertura di questo pannello: " + String (worst, 0) + "% del tempo disponibile", false);
        const int x = currentXRuns();
        m.addItem (-1, x < 0 ? String ("Interruzioni segnalate dal driver: non disponibile con questo driver")
                             : "Interruzioni segnalate dal driver: " + String (x), false);
        m.addItem (-2, "Azzera i contatori");
        m.addItem (-1, "Se ci sono buchi: buffer piu' grande, meno plugin pesanti, oppure \"Usa piu' core\" in Audio...", false);
    }

    std::vector<std::pair<PluginSlot*, String>> targets;
    StringArray fasterTypes;
    if (dev != nullptr)
    {
        const int bs = dev->getCurrentBufferSizeSamples();
        const int io = dev->getInputLatencyInSamples() + dev->getOutputLatencyInSamples();
        const String type = deviceManager.getCurrentAudioDeviceType();
        m.addSectionHeader ("Scheda audio (" + type + ")");
        PopupMenu::Item di ("Driver + buffer da " + String (bs) + " campioni:  " + ms (io + bs));
        di.itemID = -1; di.isEnabled = false;
        if ((io + bs) * 1000.0 / sr >= 30.0) di.colour = Palette::fireOrange;
        m.addItem (di);
        // driver piu' rapidi disponibili su questo PC (il condiviso "Windows Audio" ha buffer grandi)
        if (type == "Windows Audio" || type == "DirectSound")
        {
            for (auto* t : deviceManager.getAvailableDeviceTypes())
            {
                const auto name = t->getTypeName();
                if (name == "Windows Audio (Low Latency Mode)")
                    m.addItem (100 + fasterTypes.size(), "Passa a \"" + name + "\": meno ritardo, le altre app continuano a usare l'audio");
                else if (name == "ASIO")
                    m.addItem (100 + fasterTypes.size(), "Passa ad ASIO: il ritardo piu' basso (serve un driver ASIO della scheda)");
                else if (name == "Windows Audio (Exclusive Mode)")
                    m.addItem (100 + fasterTypes.size(), "Passa a \"" + name + "\": meno ritardo, ma i dispositivi diventano esclusivi");
                else continue;
                fasterTypes.add (name);
            }
        }
    }

    // il plugin che ritarda di piu' (spesso basta spegnerlo o cambiarne la modalita' per dimezzare la latenza)
    {
        PluginSlot* worst = nullptr; String worstTrack; int worstLat = 0;
        auto scan = [&] (Track& t)
        {
            for (auto& s : t.plugins)
                if (s->instance != nullptr && ! s->bypassed.load() && ! s->crashed.load() && s->instance->getLatencySamples() > worstLat)
                { worst = s.get(); worstTrack = t.name; worstLat = s->instance->getLatencySamples(); }
        };
        for (auto& t : engine.getTracks()) scan (*t);
        scan (engine.getMaster());
        if (worst != nullptr && worstLat * 1000.0 / sr >= 5.0)
        {
            m.addSectionHeader ("Plugin che ritarda di piu'");
            PopupMenu::Item wi (worst->instance->getName() + " (" + worstTrack + "):  " + ms (worstLat) + "  - clic per aprirlo");
            wi.itemID = 99;
            wi.colour = Palette::fireOrange;
            m.addItem (wi);
        }
        worstSlotForPanel = worst;
        worstInstanceForPanel = worst != nullptr ? worst->instance.get() : nullptr;
        worstTrackForPanel = worstTrack;
    }

    bool anySolo = false;
    for (auto& t : engine.getTracks()) anySolo = anySolo || t->solo.load();
    auto addTrack = [&] (Track& t)
    {
        int total = 0;
        const bool silent = t.mute.load() || (! t.isMaster && anySolo && ! t.solo.load());
        m.addSectionHeader (t.name + (t.plugins.empty() ? String ("  (nessun effetto)") : String())
                            + (silent ? String ("  (muta: non conta, plugin fermi)")
                                      : t.asleep.load() ? String ("  (in pausa: silenzio, plugin fermi)") : String()));
        for (auto& s : t.plugins)
        {
            if (s->instance == nullptr) continue;
            const bool byp = s->bypassed.load(), crashed = s->crashed.load();
            const int lat = (byp || crashed) ? 0 : s->instance->getLatencySamples();
            total += lat;
            targets.push_back ({ s.get(), t.name });
            // CPU: quota del tempo di ogni blocco audio usata dal plugin (media e punta massima)
            const float cpu = s->cpuLoad.load() * 100.0f, cpuMax = s->cpuPeak.exchange (0.0f) * 100.0f;
            const String cpuText = crashed ? String ("  BLOCCATO, escluso")
                                 : byp || silent ? String()
                                 : "   CPU " + String (cpu, cpu < 10.0f ? 1 : 0) + "% (max " + String (cpuMax, 0) + "%)";
            PopupMenu::Item it (s->instance->getName() + (byp && ! crashed ? "  (spento)" : String()) + ":  " + ms (lat) + cpuText);
            it.itemID = 1000 + (int) targets.size();   // 1001...: non si confonde con 99 e 100+
            if (lat > 0) it.colour = lat * 1000.0 / sr >= 5.0 ? Palette::fireOrange : Palette::fireYellow;
            if (crashed || cpuMax >= 50.0f) it.colour = Palette::fireRed;
            m.addItem (it);
        }
        if (! t.plugins.empty())
            m.addItem (-1, "Totale traccia:  " + ms (total), false);
    };
    for (auto& t : engine.getTracks()) addTrack (*t);
    addTrack (engine.getMaster());
    m.addSeparator();
    m.addItem (-1, "Clic su un plugin per aprirlo. In arancione quelli che ritardano di 5 ms o piu'.", false);
    m.addItem (-1, "CPU = parte del tempo di ogni blocco audio usata dal plugin; in rosso se supera il 50%.", false);

    m.showMenuAsync (PopupMenu::Options().withTargetComponent (&cpuLabel).withMinimumWidth (440),
                     [this, targets, fasterTypes] (int r)
    {
        if (r >= 100 && r - 100 < fasterTypes.size()) { switchDeviceType (fasterTypes[r - 100]); return; }
        if (r == 99)
        {
            // il puntatore puo' essere vecchio: si cerca di nuovo tra i plugin vivi
            for (auto* t : [&] { std::vector<Track*> v; for (auto& x : engine.getTracks()) v.push_back (x.get()); v.push_back (&engine.getMaster()); return v; }())
                for (auto& s : t->plugins)
                    if (s.get() == worstSlotForPanel && s->instance.get() == worstInstanceForPanel && t->name == worstTrackForPanel)
                    { openPluginWindow (*s, t->name); return; }
            return;
        }
        if (r == -2) { engine.overloads = 0; engine.lastOverloadMs = 0; lastXRunsSeen = xrunBase = jmax (0, currentXRuns()); lastXRunMs = 0; return; }
        if (r <= 1000 || r > 1000 + (int) targets.size()) return;
        auto [slot, name] = targets[(size_t) (r - 1001)];
        for (auto& t : engine.getTracks())
            for (auto& s : t->plugins) if (s.get() == slot) { openPluginWindow (*slot, name); return; }
        for (auto& s : engine.getMaster().plugins) if (s.get() == slot) { openPluginWindow (*slot, name); return; }
    });
}

void MainComponent::openPluginWindow (PluginSlot& slot, const String& trackName)
{
    if (slot.crashed.load())
    {
        AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "Plugin bloccato",
            slot.description.name + " si e' bloccato ed e' stato disattivato: non si puo' aprire. Rimuovilo e aggiungilo di nuovo.");
        return;
    }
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
        [this] { MessageManager::callAsync ([safe = Component::SafePointer<MainComponent> (this)] { if (safe != nullptr) safe->pluginManagerWindow.reset(); }); });
}

void MainComponent::showAudioSettings()
{
    if (audioSettingsWindow != nullptr)
    {
        audioSettingsWindow->toFront (true);
        return;
    }

    struct AudioPanel : public Component
    {
        AudioPanel (AudioDeviceManager& dm, AudioEngine& eng, PropertiesFile* props) : sel (dm, 0, 16, 0, 16, false, false, true, false)
        {
            addAndMakeVisible (sel);
            multiCore.setToggleState (eng.multiCoreEnabled.load(), dontSendNotification);
            multiCore.setTooltip ("Con tracce pesanti (es. riduzione rumore, molti plugin) le tracce vengono elaborate\n"
                                  "contemporaneamente su piu' core del processore (" + String (eng.numWorkerThreads()) + " core in aiuto).\n"
                                  "Si attiva da solo solo quando serve; il risultato e' identico. Spegnilo se un plugin da' problemi.");
            multiCore.onClick = [this, &eng, props]
            {
                eng.multiCoreEnabled = multiCore.getToggleState();
                if (props != nullptr) props->setValue ("multiCore", multiCore.getToggleState());
            };
            addAndMakeVisible (multiCore);
            sleepSilent.setToggleState (eng.sleepWhenSilent.load(), dontSendNotification);
            sleepSilent.setTooltip ("Una traccia con ingresso e uscita in silenzio da 2 secondi ferma i suoi plugin (niente CPU)\n"
                                    "e riparte da sola appena arriva segnale. Spegnilo se usi plugin che producono suono da soli.");
            sleepSilent.onClick = [this, &eng, props]
            {
                eng.sleepWhenSilent = sleepSilent.getToggleState();
                if (props != nullptr) props->setValue ("sleepSilent", sleepSilent.getToggleState());
            };
            addAndMakeVisible (sleepSilent);
            autostart.setToggleState (Autostart::isEnabled(), dontSendNotification);
            autostart.setTooltip ("All'accensione del PC BACKQUALIZER parte da solo, nascosto nella tray, con l'ultima sessione");
            autostart.onClick = [this]
            {
                Autostart::setEnabled (autostart.getToggleState());
                autostart.setToggleState (Autostart::isEnabled(), dontSendNotification);   // mostra lo stato vero del registro
            };
            addAndMakeVisible (autostart);
            setSize (580, 592);
        }
        void resized() override
        {
            auto r = getLocalBounds();
            autostart.setBounds (r.removeFromBottom (36).reduced (16, 4));
            sleepSilent.setBounds (r.removeFromBottom (36).reduced (16, 4));
            multiCore.setBounds (r.removeFromBottom (36).reduced (16, 4));
            sel.setBounds (r);
        }
        AudioDeviceSelectorComponent sel;
        ToggleButton autostart { "Avvia BACKQUALIZER con Windows (nella tray)" };
        ToggleButton sleepSilent { "Sospendi le tracce in silenzio (risparmia CPU)" };
        ToggleButton multiCore { "Usa piu' core per le tracce pesanti" };
    };
    auto* sel = new AudioPanel (deviceManager, engine, appProperties.getUserSettings());
    audioSettingsWindow = std::make_unique<SimpleWindow> ("Impostazioni audio", sel,
        [this] { MessageManager::callAsync ([safe = Component::SafePointer<MainComponent> (this)] { if (safe != nullptr) safe->audioSettingsWindow.reset(); }); });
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
        lastXRunsSeen = xrunBase = jmax (0, currentXRuns());   // nuovo dispositivo: si conta da qui
        lastXRunMs = 0;
        scannedTypes.clear();   // schede collegate o scollegate: gli altri driver si rileggono al prossimo elenco
        if (auto xml = deviceManager.createStateXml())
            settings->setValue ("audioDevice", xml.get());
        appProperties.saveIfNeeded();

        if (auto* d = deviceManager.getCurrentAudioDevice())
        {
            auto setup = deviceManager.getAudioDeviceSetup();
            String in = setup.inputDeviceName.isNotEmpty() ? setup.inputDeviceName : String ("-");
            String out = setup.outputDeviceName.isNotEmpty() ? setup.outputDeviceName : String ("-");
            setDeviceStatus (d->getTypeName() + "  |  In: " + in + "  |  Out: " + out + "  |  "
                                 + String (d->getCurrentSampleRate() / 1000.0, 1) + " kHz  "
                                 + String (d->getCurrentBufferSizeSamples()) + " smp  ("
                                 + String (1000.0 * (d->getInputLatencyInSamples() + d->getOutputLatencyInSamples()
                                                     + d->getCurrentBufferSizeSamples())
                                           / jmax (1.0, d->getCurrentSampleRate()), 1) + " ms)");
        }
        else
        {
            setDeviceStatus ("Nessun dispositivo audio - clicca \"Audio...\"");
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

void MainComponent::updateWatermark (float px)
{
    watermarkScaled = {};
    watermarkScale = px;
    if (! watermark.isValid()) return;
    // ridimensionata ai pixel reali dello schermo (zoom e DPI compresi): il disegno e' quasi una copia
    const int w = roundToInt (watermarkDest.getWidth() * px), h = roundToInt (watermarkDest.getHeight() * px);
    if (w < 1 || h < 1) return;
    watermarkScaled = watermark.rescaled (w, h, Graphics::highResamplingQuality);
}

void MainComponent::startDiagnosis (Track& t)
{
    diagTrackName = t.name;
    diagXRuns = currentXRuns();
    diagOverloads = engine.overloads.load();
    diagStartMs = Time::getMillisecondCounter();
    AudioEngine::diag.start (t.uid, engine.getSampleRate());
    AlertWindow::showMessageBoxAsync (MessageBoxIconType::InfoIcon, "Diagnosi audio",
        "Registrazione di 20 secondi della traccia \"" + t.name + "\" avviata: canta o parla come al solito.\n"
        "Alla fine trovi la cartella \"Diagnosi BACKQUALIZER\" sul Desktop.");
}

void MainComponent::saveDiagnosisIfReady()
{
    auto& d = AudioEngine::diag;
    if (! d.finished()) return;
    d.uid = -1;
    const auto dir = File::getSpecialLocation (File::userDesktopDirectory).getChildFile ("Diagnosi BACKQUALIZER")
                         .getChildFile (Time::getCurrentTime().formatted ("%Y-%m-%d %H-%M-%S"));
    dir.createDirectory();
    const char* names[] = { "1 ingresso traccia.wav", "2 dopo il primo effetto.wav", "3 uscita catena.wav" };
    WavAudioFormat wav;
    for (int k = 0; k < 3; ++k)
    {
        AudioBuffer<float> buf (2, d.length);
        buf.copyFrom (0, 0, d.ch[(size_t) (2 * k)].data(), d.length);
        buf.copyFrom (1, 0, d.ch[(size_t) (2 * k + 1)].data(), d.length);
        auto out = dir.getChildFile (names[k]).createOutputStream();
        if (out == nullptr) continue;
        std::unique_ptr<OutputStream> os (out.release());
        if (auto w = std::unique_ptr<AudioFormatWriter> (wav.createWriterFor (os.get(), d.sampleRate, 2, 32, {}, 0)))
        {
            os.release();
            w->writeFromAudioSampleBuffer (buf, 0, d.length);
        }
    }
    std::map<int, int> sizes;
    for (int i = 0; i < d.numBlocks.load(); ++i) ++sizes[d.blocks[(size_t) i]];
    String log;
    log << "Traccia: " << diagTrackName << "\nFrequenza: " << d.sampleRate << " Hz\nDurata reale: "
        << String ((Time::getMillisecondCounter() - diagStartMs) / 1000.0, 2) << " s (audio registrato " << d.seconds << " s)\n"
        << "Blocchi: " << d.numBlocks.load() << "\nDimensioni dei blocchi (campioni: quante volte):";
    for (auto& [n, c] : sizes) log << " " << n << ":" << c;
    log << "\nBlocchi con cambio di catena in corso: " << d.fadeBlocks.load()
        << "\nBlocchi in pausa (traccia sospesa): " << d.sleepBlocks.load()
        << "\nBuchi del driver (xrun) durante la registrazione: " << (currentXRuns() - diagXRuns)
        << "\nBlocchi troppo lenti durante la registrazione: " << (engine.overloads.load() - diagOverloads)
        << "\nCatena:";
    for (auto& t : engine.getTracks())
        if (t->name == diagTrackName)
            for (auto& s : t->plugins)
                log << "\n  " << (s->bypassed.load() ? "(spento) " : "") << (s->instance != nullptr ? s->instance->getName() : String ("?"))
                    << "  latenza " << (s->instance != nullptr ? s->instance->getLatencySamples() : 0);
    dir.getChildFile ("4 registro.txt").replaceWithText (log);
    dir.revealToUser();
}

void MainComponent::timerCallback()
{
    saveDiagnosisIfReady();
    // modifiche fatte nelle finestre dei plugin: contano anche con la finestra principale nella tray
    if (pluginWatcher.changed.exchange (false)) markDirty();

    // salvataggio automatico della sessione: se cambia qualcosa, al massimo ogni 90 secondi
    // (protegge il lavoro se il PC o un plugin si bloccano durante un live)
    // (con plugin ancora in caricamento progressivo si rimanda: salvare forzerebbe il caricamento di tutti)
    if (sessionChanged && ! previewMode && pendingPlugins.empty() && Time::getMillisecondCounter() - lastAutosave > 90000u)
    {
        lastAutosave = Time::getMillisecondCounter();
        sessionChanged = false;
        if (! saveSessionOnExit())
        {
            sessionChanged = true;   // si riprova al prossimo giro
            showStatus ("Salvataggio automatico della sessione non riuscito");
        }
    }

    // finestra nascosta nella tray o ridotta a icona: niente meter, il timer rallenta
    if (! isShowing() && ! previewMode)
    {
        if (getTimerInterval() != 500) startTimer (500);
        auto resetMeters = [] (Track& t) { t.peakL = 0.0f; t.peakR = 0.0f; t.energyL = 0.0f; t.energyR = 0.0f; t.energySamples = 0; };
        for (auto& t : engine.getTracks()) resetMeters (*t);
        resetMeters (engine.getMaster());
        checkCrashedPlugins();          // anche con la finestra nella tray
        engine.collectFinishedFades();
        engine.lrMaxDiff = 0.0f;
        engine.lrPeak = 0.0f;
        return;
    }
    if (getTimerInterval() != 16) startTimerHz (60);
    updateAnalysis();

    {
        bool anySolo = false;
        for (auto& t : engine.getTracks()) anySolo = anySolo || t->solo.load();
        for (auto* row : rows) row->setSilenced (row->track.mute.load() || (anySolo && ! row->track.solo.load()));
        if (masterRow != nullptr) masterRow->setSilenced (engine.getMaster().mute.load());
    }

    for (auto* r : rows) r->updateMeter();
    if (masterRow) masterRow->updateMeter();

    if (pluginWatcher.changed.exchange (false)) markDirty();
    if (undoToast.isVisible() && Time::getMillisecondCounter() > undoUntil) undoToast.setVisible (false);   // resta Ctrl+Z
    if (statusRestoreAt != 0 && Time::getMillisecondCounter() > statusRestoreAt)
    {
        statusRestoreAt = 0;
        statusLabel.setColour (Label::textColourId, Palette::textDim);
        statusLabel.setText (deviceStatus, dontSendNotification);
    }

    if (statusCounter++ % 30 == 0)   // due volte al secondo; il primo giro aggiorna subito la barra di stato
    {
        checkCrashedPlugins();
        engine.collectFinishedFades();
        if (const bool noDev = deviceManager.getCurrentAudioDevice() == nullptr; noDev != showNoDeviceBanner)
        {
            showNoDeviceBanner = noDev;
            resized();
            repaint();
        }
        const float d = engine.lrMaxDiff.exchange (0.0f);
        const float p = engine.lrPeak.exchange (0.0f);
        String lr;
        Colour c = Palette::textDim;
        if (p < 1.0e-4f)                { lr = "L/R: silenzio"; }
        else if (d <= p * 1.0e-5f)      { lr = "L/R identici"; c = Colour (0xff5ad15a); }
        else                            { lr = "L/R diversi (" + String (Decibels::gainToDecibels (d / p), 0) + " dB)"; c = Palette::fireOrange; }
        String latText = "Latenza n/d";
        Colour latColour = Palette::textDim;
        if (auto* dev = deviceManager.getCurrentAudioDevice())
        {
            const double sr = dev->getCurrentSampleRate();
            const int bs = dev->getCurrentBufferSizeSamples();
            const int io = dev->getInputLatencyInSamples() + dev->getOutputLatencyInSamples();
            int worst = 0, masterLat = 0;
            for (auto& s : engine.getMaster().plugins) if (s->instance != nullptr && ! s->bypassed.load() && ! s->crashed.load()) masterLat += s->instance->getLatencySamples();
            bool anySolo = false;
            for (auto& t : engine.getTracks()) anySolo = anySolo || t->solo.load();
            for (auto& t : engine.getTracks())
            {
                // una traccia muta (o esclusa dal solo) non suona: non aggiunge latenza
                if (t->mute.load() || (anySolo && ! t->solo.load())) continue;
                int l = t->outKind == Track::OutMaster ? masterLat : 0;   // il master conta solo per chi ci passa
                for (auto& s : t->plugins) if (s->instance != nullptr && ! s->bypassed.load() && ! s->crashed.load()) l += s->instance->getLatencySamples();
                worst = jmax (worst, l);
            }
            if (sr > 0)
            {
                const double ms = (io + bs + worst) * 1000.0 / sr;
                latText = "Latenza " + String (ms, 1) + " ms";
                latColour = ms <= 12.0 ? Colour (0xff5ad15a) : (ms <= 30.0 ? Palette::fireYellow : Palette::fireOrange);
                cpuLabel.setTooltip (statusLabel.getText() + "\n\n" + "Latenza totale stimata (ingresso -> uscita): " + String (ms, 1) + " ms\n"
                                     "  scheda audio (driver + buffer " + String (bs) + "): " + String ((io + bs) * 1000.0 / sr, 1) + " ms\n"
                                     "  plugin (catena peggiore): " + String (worst * 1000.0 / sr, 1) + " ms\n"
                                     "Per ridurla: driver ASIO con buffer piccolo (64-128) e plugin a latenza zero.\n\n"
                                     "Clic qui per la latenza di ogni plugin.");
            }
        }
        const double cpu = deviceManager.getCpuUsage() * 100.0;
        Colour cpuColour = cpu < 50.0 ? Colour (0xff5ad15a) : (cpu < 80.0 ? Palette::fireYellow : Palette::danger);
        // "xN": in questo momento le tracce girano su piu' core (N = core usati)
        const String cores = engine.parallelBlocks.load() > 0 ? "  x" + String (engine.numWorkerThreads() + 1) : String();
        // sovraccarichi (blocchi elaborati troppo lentamente) e interruzioni segnalate dal driver: rosso per 10 secondi
        const int over = engine.overloads.load();
        const int xruns = currentXRuns();
        const bool recent = (over > 0 && Time::getMillisecondCounter() - engine.lastOverloadMs.load() < 10000u)
                            || xruns > lastXRunsSeen;
        if (xruns > lastXRunsSeen) { lastXRunsSeen = xruns; lastXRunMs = Time::getMillisecondCounter(); }
        const bool showAlarm = recent || (lastXRunMs != 0 && Time::getMillisecondCounter() - lastXRunMs < 10000u);
        String overText;
        if (showAlarm) { overText = "  ! " + String (over + jmax (0, xruns - xrunBase)) + " buchi"; cpuColour = Palette::danger; }   // dall'ultimo azzeramento
        cpuLabel.set ({ { "CPU " + String (cpu, 1) + "%" + cores + overText, cpuColour }, { latText, latColour }, { lr, c } });
    }
}

void MainComponent::updateTitle()
{
    const String name = currentFile != File() ? currentFile.getFileNameWithoutExtension() : String ("Senza nome");
    if (auto* w = findParentComponentOfClass<DocumentWindow>())
        w->setName ("BACKQUALIZER  -  " + name + (dirty ? " *" : ""));
    projectLabel.setText (name + (dirty ? "  * modificato" : ""), dontSendNotification);
    projectButton.setButtonText (name + (dirty ? " *" : ""));
    resized();
    projectLabel.setColour (Label::textColourId, dirty ? Palette::fireYellow : Palette::text);
    projectLabel.setTooltip (dirty ? "Ci sono modifiche non salvate nel progetto (Ctrl+S per salvare).\n"
                                     "La sessione resta comunque ripristinata alla prossima apertura."
                                   : (currentFile != File() ? currentFile.getFullPathName() : String ("Progetto non ancora salvato")));
    resized();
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

bool MainComponent::loadFromFile (const File& f, bool showErrors, bool progressive)
{
    if (! f.existsAsFile())
    {
        if (showErrors)
            AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "Apri", "File non trovato:\n" + f.getFullPathName());
        return false;
    }

    auto xml = XmlDocument::parse (f);
    if (xml == nullptr || ! xml->hasTagName ("BACKMULTITRACK_LIVE"))
    {
        if (showErrors)
            AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "Apri", "File non valido:\n" + f.getFullPathName());
        return false;
    }

    cancelPendingLoads();   // solo ora: un file non valido non deve fermare il caricamento della sessione attuale
    clearUndo();
    sessionOnDisk = false;
    selectedTrack = nullptr;
    pluginWindows.clear();
    rows.clear();   // le righe fanno riferimento alle tracce che loadState distrugge
    std::vector<AudioEngine::PendingPlugin> deferred;
    auto errors = engine.loadState (*xml, [this] (const PluginDescription& d) { return resolveDescription (d); },
                                    [] (int i) { return Palette::trackColour (i); }, progressive ? &deferred : nullptr);
    if (! deferred.empty())
    {
        // avvio progressivo: la finestra compare subito, i plugin arrivano uno alla volta (le tracce restano mute
        // finche' la loro catena non e' completa, cosi' non esce mai audio senza effetti)
        pendingPlugins.assign (std::make_move_iterator (deferred.begin()), std::make_move_iterator (deferred.end()));
        pendingTotal = (int) pendingPlugins.size();
        pendingErrors.clear();
        pendingStartMs = Time::getMillisecondCounter();
        pendingLoader.startTimer (5);
    }
    migrateLegacyPresets();
    // il contatore riparte dal numero piu' alto tra i nomi "Traccia N" (contare le tracce dava nomi doppi)
    trackCounter = 0;
    for (auto& t : engine.getTracks())
        if (t->name.startsWith ("Traccia "))
            if (const auto num = t->name.substring (8).trim(); num.isNotEmpty() && num.containsOnly ("0123456789"))
                trackCounter = jmax (trackCounter, num.getIntValue());
    resolveRouting (false);
    rebuildRows();

    if (! errors.isEmpty())
        AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "Alcuni plugin non sono stati caricati",
                                          errors.joinIntoString ("\n"));
    return true;
}

String MainComponent::testProgressiveLoad (const File& tmp)
{
    // salva la sessione d'anteprima, la riapre in modo progressivo e controlla che torni identica
    auto countPlugins = [this]
    {
        int n = (int) engine.getMaster().plugins.size();
        for (auto& t : engine.getTracks()) n += (int) t->plugins.size();
        return n;
    };
    const int before = countPlugins();
    saveToFile (tmp);
    loadFromFile (tmp, false, false);   // riferimento: caricamento normale dello stesso file
    const auto stateBefore = engine.createState()->toString();
    auto t0 = Time::getMillisecondCounterHiRes();
    loadFromFile (tmp, false, true);
    const double readyMs = Time::getMillisecondCounterHiRes() - t0;
    int silent = 0;
    for (auto& t : engine.getTracks()) silent += t->loading.load() ? 1 : 0;
    const int during = countPlugins(), queued = (int) pendingPlugins.size();
    t0 = Time::getMillisecondCounterHiRes();
    completePendingLoads();
    const double restMs = Time::getMillisecondCounterHiRes() - t0;
    int stillSilent = engine.getMaster().loading.load() ? 1 : 0;
    for (auto& t : engine.getTracks()) stillSilent += t->loading.load() ? 1 : 0;
    String s;
    s << "plugin prima " << before << ", subito dopo l'apertura " << during << " (in coda " << queued << ", tracce in attesa mute " << silent << ")\n"
      << "finestra pronta dopo " << String (readyMs, 1) << " ms, plugin completati dopo altri " << String (restMs, 1) << " ms\n"
      << "dopo: plugin " << countPlugins() << ", tracce ancora mute " << stillSilent
      << ", sessione identica: " << (engine.createState()->toString() == stateBefore ? "si'" : "NO") << "\n";
    tmp.deleteFile();
    return s;
}

void MainComponent::cancelPendingLoads()
{
    pendingLoader.stopTimer();
    pendingPlugins.clear();
    pendingTotal = 0;
}

void MainComponent::loadNextPending()
{
    if (pendingPlugins.empty()) { pendingLoader.stopTimer(); return; }
    auto p = std::move (pendingPlugins.front());
    pendingPlugins.pop_front();
    if (auto* t = trackByUid (p.trackUid))
    {
        showStatus ("Caricamento plugin " + String (pendingTotal - (int) pendingPlugins.size()) + "/" + String (pendingTotal)
                    + ": " + p.desc.name + " (" + t->name + ")");
        String err;
        if (engine.addPlugin (*t, p.desc, err, &p.state, p.bypassed) == nullptr)
            pendingErrors.add (t->name + ": " + p.desc.name + " (" + err + ")");
        const bool more = std::any_of (pendingPlugins.begin(), pendingPlugins.end(), [uid = p.trackUid] (auto& q) { return q.trackUid == uid; });
        if (! more) t->loading = false;   // catena completa: la traccia suona
        if (auto* row = rowFor (t)) row->rebuildFx();
    }
    if (! pendingPlugins.empty())
    {
        if (auto* peer = getPeer()) peer->performAnyPendingRepaintsNow();   // la finestra resta viva tra un plugin e l'altro
        return;
    }

    pendingLoader.stopTimer();
    for (auto& t : engine.getTracks()) t->loading = false;
    engine.getMaster().loading = false;
    rebuildRows();
    pluginWatcher.changed = false;   // caricare non e' una modifica
    showStatus ("Sessione pronta: " + String (pendingTotal) + " plugin in " + String ((int) (Time::getMillisecondCounter() - pendingStartMs)) + " ms");
    pendingTotal = 0;
    if (! pendingErrors.isEmpty())
        AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "Alcuni plugin non sono stati caricati",
                                          pendingErrors.joinIntoString ("\n"));
}

void MainComponent::completePendingLoads()
{
    // prima di salvare (o di toccare una catena) i plugin devono esserci tutti: mai salvare una sessione a meta'
    while (! pendingPlugins.empty()) loadNextPending();
}

bool MainComponent::saveToFile (const File& f)
{
    completePendingLoads();
    auto xml = engine.createState();
    return xml->writeTo (f);
}

void MainComponent::newProject()
{
    confirmDiscard ([safe = Component::SafePointer<MainComponent> (this)]
    {
        if (safe == nullptr) return;
        safe->clearUndo();
        safe->cancelPendingLoads();
        safe->pluginWindows.clear();
        safe->selectedTrack = nullptr;
        safe->rows.clear();   // le righe fanno riferimento alle tracce che clearAll distrugge
        safe->engine.clearAll();
        safe->trackCounter = 0;
        safe->currentFile = File();
        safe->addTrack();     // ricostruisce anche le righe
        safe->clearUndo();    // Ctrl+Z dopo Nuovo non deve togliere l'unica traccia
        safe->setClean();
    });
}

void MainComponent::openProject()
{
    confirmDiscard ([safe = Component::SafePointer<MainComponent> (this)]
    {
        if (safe == nullptr) return;
        auto* self = safe.getComponent();
        self->chooser = std::make_unique<FileChooser> ("Apri progetto", self->currentFile.existsAsFile() ? self->currentFile : File::getSpecialLocation (File::userDocumentsDirectory), "*.bmlive");
        self->chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [safe] (const FileChooser& fc)
        {
            auto f = fc.getResult();
            if (safe == nullptr || f == File()) return;
            if (safe->loadFromFile (f, true))
            {
                safe->currentFile = f;
                safe->setClean();
            }
        });
    });
}

void MainComponent::saveProject (bool saveAs, std::function<void()> afterSave)
{
    if (! saveAs && currentFile != File())
    {
        if (! saveToFile (currentFile))
        {
            AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "Salva", "Impossibile salvare il file.");
            return;
        }
        setClean();
        if (afterSave) afterSave();
        return;
    }

    chooser = std::make_unique<FileChooser> ("Salva progetto",
                                             currentFile != File() ? currentFile : File::getSpecialLocation (File::userDocumentsDirectory).getChildFile ("Progetto.bmlive"),
                                             "*.bmlive");
    chooser->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::canSelectFiles | FileBrowserComponent::warnAboutOverwriting,
                          [this, afterSave] (const FileChooser& fc)
    {
        auto f = fc.getResult();
        if (f == File()) return;
        f = f.withFileExtension ("bmlive");
        if (saveToFile (f))
        {
            currentFile = f;
            setClean();
            if (afterSave) afterSave();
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
    const auto chooserFlags = (save ? FileBrowserComponent::saveMode | FileBrowserComponent::warnAboutOverwriting
                                    : FileBrowserComponent::openMode) | FileBrowserComponent::canSelectFiles;
    chooser->launchAsync (chooserFlags, [onChosen] (const FileChooser& fc)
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
    m.addSectionHeader ("Equalizer APO");
    m.addItem (7, "Importa set Equalizer APO (.txt)...");
    m.addSectionHeader ("BACKQUALIZER");
    m.addItem (3, "Apri progetto (.bmlive)...");
    m.addItem (4, "Salva progetto con nome (.bmlive)...");
    m.addSeparator();
    m.addItem (5, "Suggerimento: preset catena FX -> clic destro sul nome della traccia", false);
    m.addItem (6, "Suggerimento: preset di un plugin -> clic destro sullo slot FX", false);

    m.showMenuAsync (PopupMenu::Options().withTargetComponent (&presetButton), [this] (int r)
    {
        if (r == 1)   // sostituisce il progetto: prima si chiede se salvare, come col trascinamento
            confirmDiscard ([safe = Component::SafePointer<MainComponent> (this)]
            {
                if (safe != nullptr)
                    safe->launchChooser ("Importa sessione Audition", "*.sesx", false, {}, [safe] (const File& f) { if (safe != nullptr) safe->importAuditionSession (f); });
            });
        if (r == 2) launchChooser ("Esporta per Audition", "*.sesx", true, "BACKQUALIZER.sesx", [this] (const File& f) { exportAuditionSession (f.withFileExtension ("sesx")); });
        if (r == 3) openProject();
        if (r == 4) saveProject (true);
        if (r == 7) showApoPanel();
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
            auto before = chainSnapshot (*tp);
            const auto presetBefore = tp->activePreset;
            const bool incompleteBefore = tp->presetIncomplete;
            closeWindowsFor (*tp);
            std::vector<PluginSlot*> slots;
            for (auto& s : tp->plugins) slots.push_back (s.get());
            for (auto* s : slots) engine.removePlugin (*tp, s);
            rebuildRows();
            pushChainChange (*tp, std::move (before), presetBefore, incompleteBefore, "svuota catena di " + tp->name);
        }
    });
}

//==============================================================================
//  Preset per traccia: un elenco di catene effetti tra cui passare al volo
//==============================================================================
static void askPresetName (const String& title, const String& initial, std::function<void (const String&)> onOk)
{
    auto* w = new AlertWindow (title, "Nome del preset:", MessageBoxIconType::NoIcon);
    w->addTextEditor ("name", initial);
    w->addButton ("OK", 1, KeyPress (KeyPress::returnKey));
    w->addButton ("Annulla", 0, KeyPress (KeyPress::escapeKey));
    w->enterModalState (true, ModalCallbackFunction::create ([w, onOk] (int r)
    {
        const auto name = w->getTextEditorContents ("name").trim();
        if (r == 1 && name.isNotEmpty()) onOk (name);
    }), true);
}

std::unique_ptr<XmlElement> MainComponent::buildChain (const std::function<StringArray (Track&)>& load, StringArray& warnings)
{
    Track tmp;   // traccia d'appoggio fuori dall'engine: il thread audio non la vede
    warnings.addArray (load (tmp));
    if (tmp.plugins.empty()) return nullptr;
    auto xml = PresetIO::chainToXml (tmp);
    for (auto& s : tmp.plugins)
        s->release();
    return xml;
}

File MainComponent::getPresetFolder() const
{
    auto f = getAppDataFolder().getChildFile ("Preset");
    f.createDirectory();
    return f;
}

Array<File> MainComponent::getLibraryPresets() const
{
    auto list = getPresetFolder().findChildFiles (File::findFiles, false, "*.bmfx");
    std::sort (list.begin(), list.end(), [] (const File& x, const File& y)
    {
        return x.getFileNameWithoutExtension().compareNatural (y.getFileNameWithoutExtension()) < 0;
    });
    return list;
}

File MainComponent::presetFile (const String& name) const
{
    return getPresetFolder().getChildFile (File::createLegalFileName (name.trim()) + ".bmfx");
}

String MainComponent::storePreset (const String& wantedName, const XmlElement& chain)
{
    // nome libero: "Nome", poi "Nome (2)", "Nome (3)"...
    const auto base = File::createLegalFileName (wantedName.trim()).isNotEmpty() ? File::createLegalFileName (wantedName.trim()) : String ("Preset");
    auto f = presetFile (base);
    for (int i = 2; f.exists(); ++i)
        f = presetFile (base + " (" + String (i) + ")");
    if (! chain.writeTo (f)) return {};   // non scritto: nome vuoto, chi chiama avvisa
    return f.getFileNameWithoutExtension();
}

void MainComponent::migrateLegacyPresets()
{
    // progetti salvati con la prima versione: i preset stavano dentro il progetto, ora vanno nella libreria
    StringArray failed;
    auto migrate = [this, &failed] (Track& t)
    {
        for (auto& p : t.legacyPresets)
        {
            if (p.chain == nullptr) continue;
            const auto existing = presetFile (p.name);
            String name = existing.getFileNameWithoutExtension();
            if (! existing.existsAsFile())
            {
                if (! p.chain->writeTo (existing)) name = {};
            }
            else if (auto old = XmlDocument::parse (existing); old == nullptr || ! old->isEquivalentTo (p.chain.get(), false))
                name = storePreset (p.name, *p.chain);
            if (name.isEmpty()) failed.add (p.name);
            if (t.activePreset == p.name) t.activePreset = name;   // non scritto: la traccia resta senza preset attivo
        }
        t.legacyPresets.clear();
    };
    for (auto& t : engine.getTracks()) migrate (*t);
    migrate (engine.getMaster());
    if (! failed.isEmpty())
        showWarnings ("Preset non salvati nella libreria", failed);
}

void MainComponent::snapshotActivePreset (Track& t)
{
    completePendingLoads();
    if (t.activePreset.isEmpty() || t.presetIncomplete) return;   // non rovinare un preset caricato a meta'
    const auto f = presetFile (t.activePreset);
    if (f.existsAsFile())
        PresetIO::chainToXml (t)->writeTo (f);
}

void MainComponent::switchTrackPreset (Track& track, const File& f)
{
    completePendingLoads();   // la catena da conservare deve essere completa
    const auto name = f.getFileNameWithoutExtension();
    if (name == track.activePreset) return;
    auto xml = XmlDocument::parse (f);
    if (xml == nullptr || ! xml->hasTagName ("BMLIVE_FXCHAIN")) { showWarnings ("Preset", { f.getFileName() + ": file non valido" }); return; }

    if (track.activePreset.isNotEmpty() && presetFile (track.activePreset).existsAsFile())
        snapshotActivePreset (track);   // le modifiche fatte agli effetti restano nel preset che lasci
    else if (! track.plugins.empty())
        if (storePreset (track.name + " (precedente)", *PresetIO::chainToXml (track)).isEmpty())   // catena non salvata: la conservo
        {
            showWarnings ("Preset", { "Impossibile conservare la catena attuale di " + track.name + ": cambio annullato" });
            return;
        }

    auto chainBefore = chainSnapshot (track);
    const auto presetBefore = track.activePreset;
    const bool incompleteBefore = track.presetIncomplete;
    // la nuova catena si prepara a parte e poi si scambia in un colpo solo: nessun buco nell'audio
    Track tmp;
    auto warnings = PresetIO::loadChainXml (engine, tmp, *xml, [this] (const PluginDescription& d) { return resolveDescription (d); });
    closeWindowsFor (track);
    engine.replacePlugins (track, std::move (tmp.plugins));
    track.activePreset = name;
    track.presetIncomplete = ! warnings.isEmpty();
    pushChainChange (track, std::move (chainBefore), presetBefore, incompleteBefore, "preset " + name + " su " + track.name);
    rebuildRows();
    saveSessionOnExit();   // salvato subito, non solo alla chiusura
    showWarnings ("Preset \"" + name + "\" (avvisi)", warnings);
}

void MainComponent::handlePresetAction (Track& track, int action, const String& presetName)
{
    auto* tp = &track;
    if (action >= 1 && action < presetImport)
    {
        // per nome: la cartella puo' essere cambiata da quando il menu e' stato riempito
        for (auto& f : getLibraryPresets())
            if (f.getFileNameWithoutExtension() == presetName) { switchTrackPreset (track, f); return; }
        showWarnings ("Preset", { "Preset \"" + presetName + "\" non trovato" });
        rebuildRows();   // aggiorna i menu con la cartella attuale
        return;
    }
    if (locked) { showStatus ("Interfaccia bloccata: Ctrl+L per sbloccare"); return; }   // bloccato: solo scelta dei preset

    const auto activeFile = track.activePreset.isNotEmpty() ? presetFile (track.activePreset) : File();
    const bool hasActive = activeFile.existsAsFile();
    switch (action)
    {
        case presetImport: importTrackPresets (track); break;

        case presetSaveNew:
            askPresetName ("Nuovo preset da " + track.name, track.name, [this, tp] (const String& name)
            {
                if (! trackExists (tp)) return;
                snapshotActivePreset (*tp);
                const auto stored = storePreset (name, *PresetIO::chainToXml (*tp));
                if (stored.isEmpty()) { showWarnings ("Nuovo preset", { "Impossibile scrivere il file del preset" }); return; }   // non si attiva un preset non scritto
                tp->activePreset = stored;
                tp->presetIncomplete = false;
                markDirty();
                rebuildRows();
                saveSessionOnExit();
            });
            break;

        case presetUpdate:
            if (hasActive)
            {
                track.presetIncomplete = false;   // scelta esplicita: sovrascrivi comunque
                snapshotActivePreset (track);
                markDirty();
            }
            break;

        case presetRename:
            if (hasActive)
                askPresetName ("Rinomina preset", track.activePreset, [this, activeFile] (const String& name)
                {
                    if (File::createLegalFileName (name.trim()).isEmpty()) { showWarnings ("Rinomina preset", { "Nome non valido" }); return; }   // solo caratteri vietati
                    const auto target = presetFile (name);
                    if (target == activeFile || ! activeFile.existsAsFile()) return;
                    if (target.exists()) { showWarnings ("Rinomina preset", { "Esiste gia' un preset con questo nome" }); return; }
                    if (! activeFile.moveFileTo (target)) { showWarnings ("Rinomina preset", { "Impossibile rinominare il file" }); return; }
                    const auto oldName = activeFile.getFileNameWithoutExtension(), newName = target.getFileNameWithoutExtension();
                    for (auto& t : engine.getTracks()) if (t->activePreset == oldName) t->activePreset = newName;
                    if (engine.getMaster().activePreset == oldName) engine.getMaster().activePreset = newName;
                    markDirty();
                    rebuildRows();
                    saveSessionOnExit();
                });
            break;

        case presetRemove:   // il file va nel Cestino; gli effetti caricati sulla traccia restano
            if (hasActive && activeFile.moveToTrash())
            {
                const auto oldName = activeFile.getFileNameWithoutExtension();
                for (auto& t : engine.getTracks()) if (t->activePreset == oldName) t->activePreset = {};
                if (engine.getMaster().activePreset == oldName) engine.getMaster().activePreset = {};
                markDirty();
                rebuildRows();
                saveSessionOnExit();
            }
            break;

        case presetOpenFolder:
            getPresetFolder().startAsProcess();
            break;

        default: break;
    }
}

void MainComponent::importTrackPresets (Track& track)
{
    auto* tp = &track;
    chooser = std::make_unique<FileChooser> ("Importa preset nella traccia " + track.name,
                                             File::getSpecialLocation (File::userDocumentsDirectory), "*.bmfx;*.sesx;*.txt;*.cfg");
    chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles | FileBrowserComponent::canSelectMultipleItems,
                          [this, tp] (const FileChooser& fc)
    {
        const auto files = fc.getResults();
        if (files.isEmpty() || ! trackExists (tp)) return;

        StringArray warnings;
        StringArray added;
        const auto known = knownPlugins.getTypes();
        auto add = [&] (const String& name, std::unique_ptr<XmlElement> xml, const StringArray& w)
        {
            for (auto& s : w) warnings.add (name + ": " + s);
            if (xml != nullptr)
            {
                const auto stored = storePreset (name, *xml);
                if (stored.isNotEmpty()) added.add (stored);
                else warnings.add (name + ": impossibile scrivere il file del preset");
            }
            else if (w.isEmpty()) warnings.add (name + ": nessun effetto");
        };

        for (auto& f : files)
        {
            const auto stem = f.getFileNameWithoutExtension();
            if (f.hasFileExtension ("bmfx"))
            {
                auto xml = XmlDocument::parse (f);
                if (xml == nullptr || ! xml->hasTagName ("BMLIVE_FXCHAIN")) { warnings.add (f.getFileName() + ": file non valido"); continue; }
                add (stem, std::move (xml), {});
            }
            else if (f.hasFileExtension ("sesx"))
            {
                // ogni traccia della sessione che ha effetti diventa un preset
                String error;
                const auto tracks = PresetIO::readAuditionSession (f, error);
                int withFx = 0;
                for (auto& at : tracks) if (! at.slots.empty()) ++withFx;
                if (withFx == 0) { warnings.add (f.getFileName() + ": " + (error.isNotEmpty() ? error : String ("la sessione non contiene effetti"))); continue; }
                for (auto& at : tracks)
                {
                    if (at.slots.empty()) continue;
                    StringArray w;
                    auto xml = buildChain ([&] (Track& t) { return PresetIO::loadAuditionRack (engine, t, at, known); }, w);
                    add (withFx == 1 ? stem : stem + " - " + (at.isMaster ? String ("Mix") : at.name), std::move (xml), w);
                }
            }
            else   // Equalizer APO (.txt / .cfg)
            {
                StringArray w;
                auto xml = buildChain ([&] (Track& t) -> StringArray
                {
                    String err;
                    auto* slot = engine.addPlugin (t, builtinFxDescription (AuditionFx::Kind::apoEQ), err);
                    auto* apo = slot != nullptr ? dynamic_cast<AuditionFx::ApoEQ*> (slot->instance.get()) : nullptr;
                    if (apo == nullptr) return StringArray (err.isNotEmpty() ? err : String ("Equalizer APO non disponibile"));
                    return apo->importFile (f);
                }, w);
                add (stem, std::move (xml), w);
            }
        }

        if (! added.isEmpty()) switchTrackPreset (*tp, presetFile (added[0]));   // passa subito al primo importato
        else rebuildRows();
        if (! warnings.isEmpty())
            showWarnings ("Preset importati: " + String (added.size()) + " (avvisi)", warnings);
    });
}

void MainComponent::importAuditionSession (const File& f)
{
    String error;
    auto tracks = PresetIO::readAuditionSession (f, error);
    if (tracks.empty()) { showWarnings ("Importa da Audition", { error.isNotEmpty() ? error : "Nessuna traccia trovata" }); return; }

    clearUndo();
    cancelPendingLoads();
    selectedTrack = nullptr;
    pluginWindows.clear();
    rows.clear();
    engine.clearAll();
    trackCounter = 0;
    currentFile = File();   // una sessione importata non e' il progetto di prima: Ctrl+S chiede dove salvarla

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

    resolveRouting (false);
    rebuildRows();
    markDirty();
    if (! warnings.isEmpty()) showWarnings ("Sessione Audition importata (con avvisi)", warnings);
    else AlertWindow::showMessageBoxAsync (MessageBoxIconType::InfoIcon, "Importa da Audition",
                                           "Importate " + String ((int) tracks.size()) + " tracce da " + f.getFileName()
                                           + ".\nScegli ora gli ingressi e le uscite di ogni traccia.");
}

void MainComponent::importChainInto (Track& track, const File& f)
{
    completePendingLoads();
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
            auto before = chainSnapshot (*tp);
            const auto presetBefore = tp->activePreset;
            const bool incompleteBefore = tp->presetIncomplete;
            auto warnings = PresetIO::loadAuditionRack (engine, *tp, withFx[(size_t) index], knownPlugins.getTypes());
            pushChainChange (*tp, std::move (before), presetBefore, incompleteBefore, "importazione catena in " + tp->name);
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
    auto before = chainSnapshot (track);
    const auto presetBefore = track.activePreset;
    const bool incompleteBefore = track.presetIncomplete;
    auto warnings = PresetIO::loadChainXml (engine, track, *xml, [this] (const PluginDescription& d) { return resolveDescription (d); });
    pushChainChange (track, std::move (before), presetBefore, incompleteBefore, "importazione catena in " + track.name);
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
    completePendingLoads();   // la catena deve essere completa prima di togliere un effetto
    int index = 0;
    auto held = std::make_shared<HeldSlot>();
    held->s = engine.detachPlugin (track, slot, index);   // prima si verifica che l'effetto ci sia ancora
    if (held->s == nullptr) return;
    closeWindowFor (*held->s);
    const String fxName = held->s->description.name;
    rebuildRows();
    UndoStep s;
    s.label = "rimozione di " + fxName;
    s.undo = [this, h = held.get(), index, owner = track.uid]
    {
        auto* t = trackByUid (owner);
        if (t == nullptr || h->s == nullptr) return false;
        engine.insertPlugin (*t, std::move (h->s), index);
        return true;
    };
    s.redo = [this, h = held.get(), uid = slot->uid]
    {
        Track* t = nullptr;
        auto* p = slotByUid (uid, &t);
        if (p == nullptr) return false;
        closeWindowFor (*p);
        int i = 0;
        rows.clear();
        h->s = engine.detachPlugin (*t, p, i);
        return h->s != nullptr;
    };
    s.keep = held;
    pushUndo (std::move (s), "Effetto \"" + fxName + "\" rimosso da " + track.name);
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
    completePendingLoads();
    auto before = chainSnapshot (track);   // per Annulla
    const auto presetBefore = track.activePreset;
    const bool incompleteBefore = track.presetIncomplete;
    AuditionFx::ApoEQ* apo = nullptr;
    if (replaceExisting)
        for (auto& s : track.plugins)
            if (auto* a = dynamic_cast<AuditionFx::ApoEQ*> (s->instance.get())) { apo = a; break; }

    if (apo == nullptr)
    {
        String err;
        auto* slot = engine.addPlugin (track, builtinFxDescription (AuditionFx::Kind::apoEQ), err);
        if (slot == nullptr) { showWarnings ("Equalizer APO", { err }); return; }
        apo = dynamic_cast<AuditionFx::ApoEQ*> (slot->instance.get());
        if (apo == nullptr)   // non dovrebbe succedere: si toglie l'effetto appena aggiunto
        {
            int i = 0;
            HeldSlot h;
            h.s = engine.detachPlugin (track, slot, i);
            showWarnings ("Equalizer APO", { "Equalizer APO non disponibile" });
            return;
        }
    }
    auto warnings = apo->importFile (f);
    track.fxExpanded = true;
    pushChainChange (track, std::move (before), presetBefore, incompleteBefore, "Equalizer APO " + f.getFileName() + " su " + track.name);
    rebuildRows();
    showWarnings ("Equalizer APO: " + f.getFileName() + " (avvisi)", warnings);
}

void MainComponent::showApoPanel()
{
    if (apoWindow != nullptr) { apoWindow->toFront (true); return; }
    apoWindow = std::make_unique<SimpleWindow> ("Importa da Equalizer APO", new ApoImportPanel (*this, appProperties.getUserSettings()),
        [this] { MessageManager::callAsync ([safe = Component::SafePointer<MainComponent> (this)] { if (safe != nullptr) safe->apoWindow.reset(); }); });
}

bool MainComponent::isInterestedInFileDrag (const StringArray& files)
{
    if (locked) return false;
    for (auto& f : files)
        if (f.endsWithIgnoreCase (".txt") || f.endsWithIgnoreCase (".cfg") || f.endsWithIgnoreCase (".sesx") || f.endsWithIgnoreCase (".bmlive")) return true;
    return false;
}

void MainComponent::filesDropped (const StringArray& files, int x, int y)
{
    // trova la traccia sotto il punto di rilascio
    Track* target = nullptr;
    const auto pos = Point<int> (x, y);
    if (auto* row = rowAtScreen (localPointToGlobal (pos)))   // come il trascinamento degli effetti: solo righe visibili
        target = &row->track;

    // prima la sessione (sostituisce il progetto), poi i preset Equalizer APO
    File session;
    StringArray apoFiles;
    for (auto& path : files)
    {
        File f (path);
        if (f.hasFileExtension ("sesx") || f.hasFileExtension ("bmlive")) { if (session == File()) session = f; }
        else if (f.hasFileExtension ("txt") || f.hasFileExtension ("cfg")) apoFiles.add (path);
    }

    if (session != File())
    {
        confirmDiscard ([safe = Component::SafePointer<MainComponent> (this), session, apoFiles]
        {
            if (safe == nullptr) return;
            if (session.hasFileExtension ("sesx")) safe->importAuditionSession (session);
            else if (safe->loadFromFile (session, true)) { safe->currentFile = session; safe->setClean(); }
            else return;
            safe->importApoFiles (nullptr, apoFiles);   // le tracce di prima non esistono piu': va nella prima
        });
        return;
    }
    importApoFiles (target, apoFiles);
}

void MainComponent::importApoFiles (Track* target, const StringArray& paths)
{
    for (auto& path : paths)
    {
        if (target == nullptr || ! trackExists (target))
        {
            if (engine.getTracks().empty()) addTrack();
            target = engine.getTracks().front().get();
        }
        importApoFile (*target, File (path), false);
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

void MainComponent::setNarrowStrips (bool shouldBeNarrow)
{
    TrackRow::narrowStrips = shouldBeNarrow;
    if (auto* s = appProperties.getUserSettings()) s->setValue ("narrowStrips", shouldBeNarrow);
    for (auto* r : rows) r->resized();
    if (masterRow) masterRow->resized();
    resized();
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
    m.addItem (2, "Colonne strette (piu' tracce nella finestra)", true, TrackRow::narrowStrips);
    m.addItem (1, "Scorciatoie: Ctrl +  /  Ctrl -  /  Ctrl 0", false);
    m.showMenuAsync (PopupMenu::Options().withTargetComponent (&zoomButton),
                     [sc = Component::SafePointer<ScaledContent> (sc), safe = Component::SafePointer<MainComponent> (this)] (int r)
    {
        if (r == 2 && safe != nullptr) { safe->setNarrowStrips (! TrackRow::narrowStrips); return; }
        if (sc != nullptr && r >= 50) sc->setZoom ((float) r / 100.0f);
    });
}

//==============================================================================
//  Analizzatore e catena effetti
//==============================================================================
void SpectrumView::paint (Graphics& g)
{
    auto b = getLocalBounds().toFloat().reduced (1.0f);
    // pannello di vetro con bordo viola -> arancio
    g.setColour (Colour (0xb00c0a14));
    g.fillRoundedRectangle (b, 14.0f);
    g.setGradientFill (ColourGradient (Palette::violet.withAlpha (0.12f), b.getCentreX(), b.getY(), Palette::violet.withAlpha (0.0f), b.getCentreX(), b.getBottom(), false));
    g.fillRoundedRectangle (b, 14.0f);
    g.setGradientFill (ColourGradient (Palette::violet.withAlpha (0.7f), b.getRight(), b.getY(), Palette::fireOrange.withAlpha (0.55f), b.getX(), b.getBottom(), false));
    g.drawRoundedRectangle (b.reduced (0.5f), 14.0f, 1.2f);

    // intestazione: sorgente (menu) e modalita'
    const Font f (FontOptions (13.5f));
    const String title = "Analizzatore  -  " + sourceName;
    sourceRect = { 16.0f, 16.0f, GlyphArrangement::getStringWidth (f, title) + 60.0f, 30.0f };
    {
        const bool hot = sourceRect.contains (hover);
        g.setColour (Colour (0xd0181522).brighter (hot ? 0.15f : 0.0f));
        g.fillRoundedRectangle (sourceRect, 9.0f);
        g.setColour (hot ? Palette::fireOrange : Colours::white.withAlpha (0.12f));
        g.drawRoundedRectangle (sourceRect.reduced (0.5f), 9.0f, 1.0f);
        Ui::drawIcon (g, "bars", sourceRect.withWidth (34.0f).reduced (9.0f, 7.0f), Palette::text);
        g.setColour (Palette::text);
        g.setFont (f);
        g.drawText (title, sourceRect.withTrimmedLeft (34.0f).withTrimmedRight (22.0f), Justification::centredLeft, true);
        Ui::drawIcon (g, "chev-down", sourceRect.removeFromRight (24.0f).reduced (5.0f, 8.0f), Palette::fireOrange);
        sourceRect = { 16.0f, 16.0f, GlyphArrangement::getStringWidth (f, title) + 60.0f, 30.0f };
    }
    const char* icons[] = { "wave", "bars", "curve" };
    for (int k = 0; k < 3; ++k)
    {
        auto r = modeRect (k);
        const bool on = mode == k, hot = r.contains (hover);
        if (on)
        {
            g.setGradientFill (ColourGradient (Palette::violet.brighter (0.3f), r.getX(), r.getY(), Palette::violet.darker (0.3f), r.getX(), r.getBottom(), false));
            g.fillRoundedRectangle (r, 9.0f);
            g.setColour (Palette::violet.brighter (0.6f).withAlpha (0.8f));
            g.drawRoundedRectangle (r.reduced (0.5f), 9.0f, 1.0f);
        }
        else
        {
            g.setColour (Colour (0xd0181522).brighter (hot ? 0.15f : 0.0f));
            g.fillRoundedRectangle (r, 9.0f);
            g.setColour (hot ? Palette::fireOrange : Colours::white.withAlpha (0.12f));
            g.drawRoundedRectangle (r.reduced (0.5f), 9.0f, 1.0f);
        }
        Ui::drawIcon (g, icons[k], r.reduced (12.0f, 6.0f), Palette::text);
    }

    auto plot = b.reduced (16.0f).withTrimmedTop (44.0f).withTrimmedBottom (20.0f);
    if (plot.getHeight() < 40.0f || plot.getWidth() < 80.0f) return;
    const float floorDb = -96.0f, topDb = 6.0f;
    auto xAt = [&] (float i) { return plot.getX() + plot.getWidth() * i / (float) (numPoints - 1); };
    auto yAt = [&] (float db) { return plot.getBottom() - plot.getHeight() * jlimit (0.0f, 1.0f, (db - floorDb) / (topDb - floorDb)); };
    auto xForHz = [&] (float hz) { return plot.getX() + plot.getWidth() * std::log (hz / 20.0f) / std::log (1000.0f); };

    // griglia e frequenze
    g.setFont (FontOptions (12.0f));
    for (float hz : { 20.0f, 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f, 20000.0f })
    {
        const float x = xForHz (hz);
        g.setColour (Colours::white.withAlpha (0.05f));
        g.drawVerticalLine (roundToInt (x), plot.getY(), plot.getBottom());
        g.setColour (Palette::textDim);
        const String lab = hz >= 1000.0f ? String ((int) (hz / 1000.0f)) + "k" : String ((int) hz);
        g.drawText (lab, Rectangle<float> (x - 22.0f, plot.getBottom() + 3.0f, 44.0f, 16.0f), Justification::centred, false);
    }
    for (float db : { -72.0f, -48.0f, -24.0f, 0.0f })
    {
        g.setColour (Colours::white.withAlpha (0.035f));
        g.drawHorizontalLine (roundToInt (yAt (db)), plot.getX(), plot.getRight());
    }

    Graphics::ScopedSaveState ss (g);
    g.reduceClipRegion (plot.expanded (2.0f).toNearestInt());
    auto curvePath = [&] (const std::vector<float>& v, int smoothN)
    {
        // punti (eventualmente mediati) uniti da curve di Bezier (Catmull-Rom): linea morbida, senza spigoli
        std::vector<Point<float>> pts ((size_t) numPoints);
        for (int i = 0; i < numPoints; ++i)
        {
            float s = 0.0f; int c = 0;
            for (int k = -smoothN; k <= smoothN; ++k) { const int j = jlimit (0, numPoints - 1, i + k); s += v[(size_t) j]; ++c; }
            pts[(size_t) i] = { xAt ((float) i), yAt (s / (float) c) };
        }
        Path p;
        p.startNewSubPath (pts[0]);
        for (int i = 0; i < numPoints - 1; ++i)
        {
            const auto p0 = pts[(size_t) jmax (0, i - 1)], p1 = pts[(size_t) i], p2 = pts[(size_t) i + 1], p3 = pts[(size_t) jmin (numPoints - 1, i + 2)];
            p.cubicTo (p1 + (p2 - p0) / 6.0f, p2 - (p3 - p1) / 6.0f, p2);
        }
        return p;
    };
    auto fillUnder = [&] (const Path& line, Colour top, Colour bottom)
    {
        Path f (line);
        f.lineTo (plot.getRight(), plot.getBottom() + 2.0f);
        f.lineTo (plot.getX(), plot.getBottom() + 2.0f);
        f.closeSubPath();
        g.setGradientFill (ColourGradient (top, 0.0f, plot.getY(), bottom, 0.0f, plot.getBottom(), false));
        g.fillPath (f);
    };
    auto glowStroke = [&] (const Path& p, Colour a, Colour c2, float w)
    {
        ColourGradient cg (a, plot.getX(), 0.0f, c2, plot.getRight(), 0.0f, false);
        cg.multiplyOpacity (0.22f);
        g.setGradientFill (cg);
        g.strokePath (p, PathStrokeType (w * 5.0f, PathStrokeType::curved, PathStrokeType::rounded));
        g.setGradientFill (ColourGradient (a, plot.getX(), 0.0f, c2, plot.getRight(), 0.0f, false));
        g.strokePath (p, PathStrokeType (w, PathStrokeType::curved, PathStrokeType::rounded));
    };

    if (mode == 0)
    {
        // forma d'onda: centrata, con alone
        Path p;
        const float cy = plot.getCentreY(), amp = plot.getHeight() * 0.45f;
        float peak = 1.0e-3f;
        for (auto v : wave) peak = jmax (peak, std::abs (v));
        const float gain = jmin (1.0f / peak, 40.0f) * 0.9f;   // si adatta al volume (anche voci deboli si vedono)
        for (int i = 0; i < 1024; ++i)
        {
            const Point<float> pt (plot.getX() + plot.getWidth() * (float) i / 1023.0f, cy - amp * jlimit (-1.0f, 1.0f, wave[(size_t) i] * gain));
            if (i == 0) p.startNewSubPath (pt); else p.lineTo (pt);
        }
        g.setColour (Colours::white.withAlpha (0.06f));
        g.drawHorizontalLine (roundToInt (cy), plot.getX(), plot.getRight());
        glowStroke (p, Palette::fireOrange, Palette::violet, 2.0f);
        return;
    }
    const auto fast = curvePath (spec, mode == 2 ? 3 : 1);
    const auto avg  = curvePath (slow, 4);
    if (mode == 1)
    {
        fillUnder (fast, Palette::violet.withAlpha (0.55f), Palette::violet.withAlpha (0.04f));
        glowStroke (fast, Palette::violet.brighter (0.5f), Colour (0xffd060ff), 1.3f);
        fillUnder (avg, Palette::fireOrange.withAlpha (0.18f), Palette::fireOrange.withAlpha (0.0f));
        glowStroke (avg, Palette::fireOrange, Palette::fireYellow, 2.4f);
    }
    else
    {
        fillUnder (fast, Palette::violet.withAlpha (0.28f), Palette::violet.withAlpha (0.02f));
        glowStroke (fast, Palette::violet.brighter (0.4f), Colour (0xffd060ff), 2.0f);
        fillUnder (avg, Palette::fireOrange.withAlpha (0.25f), Palette::fireOrange.withAlpha (0.0f));
        glowStroke (avg, Palette::fireOrange, Palette::fireYellow, 2.6f);
    }
}

int FxCard::kindFor (const String& n)
{
    const auto s = n.toLowerCase();
    auto has = [&s] (std::initializer_list<const char*> ks) { for (auto* k : ks) if (s.contains (k)) return true; return false; };
    if (has ({ "de-ess", "deess", "sibil" }))                                         return 3;
    if (has ({ "eq", "equaliz", "apo", "voicedesign" }))                               return 1;
    if (has ({ "compress", "dinamic", "dynamic", "limit", "pro-mb", "multiband", "multibanda", "maximiz", "banda", "low control" })) return 2;
    if (has ({ "reverb", "riverber", "room", "space" }))                              return 4;
    if (has ({ "delay", "echo", "eco" }))                                             return 5;
    if (has ({ "tune", "intonaz", "pitch" }))                                         return 6;
    if (has ({ "vocoder" }))                                                          return 7;
    if (has ({ "noise", "rumore", "ns1", "restauro", "revive" }))                     return 8;
    if (has ({ "deep", "profonda", "retro", "colore" }))                              return 9;
    return 0;
}

void FxCard::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (1.0f);
    const bool hot = isMouseOver (true);
    g.setGradientFill (ColourGradient (Colour (0xe01d1a29).brighter (hot ? 0.08f : 0.0f), 0.0f, r.getY(), Colour (0xe0110f19), 0.0f, r.getBottom(), false));
    g.fillRoundedRectangle (r, 12.0f);
    g.setColour (hot ? Palette::fireOrange.withAlpha (0.8f) : Colours::white.withAlpha (0.10f));
    g.drawRoundedRectangle (r.reduced (0.5f), 12.0f, hot ? 1.4f : 1.0f);

    // pallino di stato e nome
    const auto dot = Point<float> (r.getX() + 18.0f, r.getY() + 22.0f);
    const auto on = Colour (0xff3dd68c);
    if (! bypassed) { g.setColour (on.withAlpha (0.3f)); g.fillEllipse (Rectangle<float> (16.0f, 16.0f).withCentre (dot)); }
    g.setColour (bypassed ? Palette::outline.brighter (0.6f) : on);
    if (bypassed) g.drawEllipse (Rectangle<float> (10.0f, 10.0f).withCentre (dot), 1.6f);
    else g.fillEllipse (Rectangle<float> (10.0f, 10.0f).withCentre (dot));
    g.setColour (bypassed ? Palette::textDim : Palette::text);
    g.setFont (FontOptions (14.0f));
    g.drawText (name, Rectangle<float> (r.getX() + 32.0f, r.getY() + 10.0f, r.getWidth() - 72.0f, 24.0f), Justification::centredLeft, true);
    // accensione
    {
        auto pr = powerRect();
        const bool ph = pr.contains (getMouseXYRelative().toFloat()) && hot;
        g.setColour (Colours::white.withAlpha (ph ? 0.12f : 0.0f));
        g.fillEllipse (pr);
        g.setColour (Colours::white.withAlpha (0.25f));
        g.drawEllipse (pr.reduced (1.0f), 1.0f);
        Ui::drawIcon (g, "power", pr.reduced (6.0f), bypassed ? Palette::textDim : Palette::text);
    }

    // disegno dell'effetto
    auto v = r.withTrimmedTop (40.0f).reduced (14.0f, 8.0f);
    const float a = bypassed ? 0.35f : 1.0f;
    const auto o1 = Palette::fireOrange.withMultipliedAlpha (a), v1 = Palette::violet.brighter (0.3f).withMultipliedAlpha (a);
    auto glow = [&] (const Path& p, Colour c1, Colour c2)
    {
        ColourGradient cg (c1, v.getX(), 0.0f, c2, v.getRight(), 0.0f, false);
        cg.multiplyOpacity (0.25f);
        g.setGradientFill (cg);
        g.strokePath (p, PathStrokeType (6.0f, PathStrokeType::curved, PathStrokeType::rounded));
        g.setGradientFill (ColourGradient (c1, v.getX(), 0.0f, c2, v.getRight(), 0.0f, false));
        g.strokePath (p, PathStrokeType (1.8f, PathStrokeType::curved, PathStrokeType::rounded));
    };
    auto fillBelow = [&] (Path p, Colour c)
    {
        p.lineTo (v.getRight(), v.getBottom()); p.lineTo (v.getX(), v.getBottom()); p.closeSubPath();
        g.setGradientFill (ColourGradient (c.withMultipliedAlpha (0.35f), 0.0f, v.getY(), c.withAlpha (0.0f), 0.0f, v.getBottom(), false));
        g.fillPath (p);
    };
    Path p;
    const float cx = v.getCentreX(), cy = v.getCentreY(), w = v.getWidth(), h = v.getHeight();
    switch (kind)
    {
        case 1:   // EQ: campane
            p.startNewSubPath (v.getX(), cy + h * 0.25f);
            for (int i = 1; i <= 60; ++i)
            {
                const float t = (float) i / 60.0f;
                const float y = 0.25f - 0.55f * std::exp (-std::pow ((t - 0.42f) / 0.11f, 2.0f)) - 0.2f * std::exp (-std::pow ((t - 0.18f) / 0.07f, 2.0f)) + 0.15f * std::exp (-std::pow ((t - 0.78f) / 0.12f, 2.0f));
                p.lineTo (v.getX() + w * t, cy + h * y);
            }
            fillBelow (p, o1); glow (p, o1, Palette::fireYellow.withMultipliedAlpha (a)); break;
        case 2:   // dinamica: curva con ginocchio
            p.startNewSubPath (v.getX(), v.getBottom());
            p.lineTo (v.getX() + w * 0.45f, v.getY() + h * 0.35f);
            p.quadraticTo (v.getX() + w * 0.55f, v.getY() + h * 0.18f, v.getRight(), v.getY() + h * 0.12f);
            fillBelow (p, o1); glow (p, o1, Palette::fireYellow.withMultipliedAlpha (a)); break;
        case 3: case 7:   // de-esser / vocoder: raffica di onda
            for (int i = 0; i < 46; ++i)
            {
                const float t = (float) i / 45.0f, env = std::exp (-std::pow ((t - 0.5f) / 0.16f, 2.0f));
                const float hh = h * 0.45f * (0.08f + env) * (0.6f + 0.4f * std::sin ((float) i * 2.3f));
                p.startNewSubPath (v.getX() + w * t, cy - hh); p.lineTo (v.getX() + w * t, cy + hh);
            }
            g.setGradientFill (ColourGradient (v1, v.getX(), 0.0f, o1, v.getRight(), 0.0f, false));
            g.strokePath (p, PathStrokeType (1.6f)); break;
        case 4:   // riverbero: cubo
        {
            const float s = jmin (w, h) * 0.42f;
            const Point<float> c (cx, cy);
            Point<float> top (c.x, c.y - s), l (c.x - s * 0.9f, c.y - s * 0.45f), rr (c.x + s * 0.9f, c.y - s * 0.45f), mid (c.x, c.y), bl (c.x - s * 0.9f, c.y + s * 0.5f), br (c.x + s * 0.9f, c.y + s * 0.5f), bot (c.x, c.y + s);
            p.startNewSubPath (top); p.lineTo (rr); p.lineTo (mid); p.lineTo (l); p.closeSubPath();
            p.startNewSubPath (l); p.lineTo (bl); p.lineTo (bot); p.lineTo (br); p.lineTo (rr);
            p.startNewSubPath (mid); p.lineTo (bot);
            glow (p, v1, Palette::violet.withMultipliedAlpha (a)); break;
        }
        case 5:   // delay: anelli
            for (int k = 0; k < 3; ++k) { const float rad = jmin (w, h) * (0.16f + 0.15f * (float) k); p.addEllipse (cx - rad, cy - rad, rad * 2.0f, rad * 2.0f); }
            glow (p, v1, Colour (0xffd060ff).withMultipliedAlpha (a)); break;
        case 6:   // intonazione: note a gradini
        {
            const float steps[] = { 0.6f, 0.6f, 0.3f, 0.3f, 0.45f, 0.45f, 0.15f, 0.15f, 0.35f };
            p.startNewSubPath (v.getX(), v.getY() + h * steps[0]);
            for (int i = 1; i < 9; ++i) p.lineTo (v.getX() + w * (float) i / 8.0f, v.getY() + h * steps[i]);
            glow (p, o1, v1); break;
        }
        case 8:   // pulizia: puntini che si diradano
        {
            Random rng (3);
            for (int i = 0; i < 70; ++i)
            {
                const float t = rng.nextFloat();
                g.setColour ((t < 0.5f ? o1 : v1).withMultipliedAlpha (1.0f - t * 0.8f));
                g.fillEllipse (v.getX() + w * t, v.getY() + h * rng.nextFloat(), 2.2f, 2.2f);
            }
            break;
        }
        case 9:   // voce profonda / colore: onda lenta
        default:
            p.startNewSubPath (v.getX(), cy);
            for (int i = 1; i <= 60; ++i)
            {
                const float t = (float) i / 60.0f;
                p.lineTo (v.getX() + w * t, cy + h * 0.32f * std::sin (t * (kind == 9 ? 7.0f : 16.0f)) * std::sin (t * MathConstants<float>::pi));
            }
            glow (p, o1, v1); break;
    }
}

ChainStrip::ChainStrip (MainComponent& o) : owner (o)
{
    addAndMakeVisible (chainButton);
    Ui::style (chainButton, "pill");
    Ui::icon (chainButton, "chain");
    chainButton.getProperties().set ("bq.tint", (juce::int64) Palette::violet.getARGB());
    chainButton.setTooltip ("Preset della catena effetti di questa traccia (salva, carica, importa)");
    chainButton.onClick = [this] { if (track != nullptr && owner.hasTrack (track) && ! owner.isLocked()) owner.showChainPresetMenu (*track, chainButton); };
    addAndMakeVisible (addCard);
    Ui::style (addCard, "dashed");
    Ui::icon (addCard, "plus");
    addCard.setColour (TextButton::textColourOffId, Palette::textDim);
    addCard.setTooltip ("Aggiungi un effetto a questa traccia");
    addCard.onClick = [this] { if (track != nullptr && owner.hasTrack (track) && ! owner.isLocked()) owner.showAddPluginMenu (*track, addCard); };
}

void ChainStrip::refresh (Track* t)
{
    String sig;
    if (t != nullptr)
    {
        sig << t->uid << ":";
        for (auto& s : t->plugins) sig << String::toHexString ((pointer_sized_int) s.get()) << (s->bypassed.load() || s->crashed.load() ? "-" : "+") << s->description.name << ";";
    }
    if (sig == signature && t == track) return;
    signature = sig;
    track = t;
    cards.clear();
    if (t != nullptr)
        for (auto& s : t->plugins)
        {
            auto* slot = s.get();
            auto* c = cards.add (new FxCard());
            c->name = slot->description.name;
            c->bypassed = slot->bypassed.load() || slot->crashed.load();
            c->kind = FxCard::kindFor (c->name);
            c->setTooltip (c->name + "\nClic: apri  -  Pulsante: accendi/spegni  -  Clic destro: opzioni");
            auto valid = [this, slot] { if (track == nullptr || ! owner.hasTrack (track)) return false; for (auto& q : track->plugins) if (q.get() == slot) return true; return false; };
            c->onOpen  = [this, slot, valid] { if (valid()) owner.openPluginWindow (*slot, track->name); };
            c->onMenu  = [this, slot, valid, c] { if (valid() && ! owner.isLocked()) owner.showSlotMenu (*track, *slot, *c); };   // bloccato: solo apertura
            c->onPower = [this, slot, valid]
            {
                if (! valid() || slot->crashed.load() || owner.isLocked()) return;   // blocco live: la catena non si tocca
                const bool before = slot->bypassed.load();
                slot->bypassed = ! before;
                owner.recordPower (*track, *slot, before);
                owner.refreshTrackFx (*track);
            };
            addAndMakeVisible (c);
        }
    chainButton.setButtonText (t == nullptr ? "Catena effetti" : "Catena  -  " + (t->isMaster ? String ("Master") : t->name));
    resized();
    repaint();
}

void ChainStrip::resized()
{
    auto r = getLocalBounds().reduced (12, 10);
    chainButton.setBounds (r.removeFromLeft (jmin (230, r.getWidth() / 4)).reduced (0, 8));
    r.removeFromLeft (12);
    cardsArea = r;
    const int cw = 190, gap = 10;
    contentW = (cards.size() + 1) * (cw + gap) - gap;
    scrollX = jlimit (0, jmax (0, contentW - cardsArea.getWidth()), scrollX);
    int x = cardsArea.getX() - scrollX;
    for (auto* c : cards) { c->setBounds (x, r.getY(), cw, r.getHeight()); x += cw + gap; }
    addCard.setBounds (x, r.getY(), cw, r.getHeight());
}

void ChainStrip::paint (Graphics& g)
{
    auto b = getLocalBounds().toFloat().reduced (1.0f);
    g.setColour (Colour (0xa00d0b14));
    g.fillRoundedRectangle (b, 14.0f);
    g.setGradientFill (ColourGradient (Palette::fireOrange.withAlpha (0.7f), b.getX(), 0.0f, Palette::violet.withAlpha (0.7f), b.getRight(), 0.0f, false));
    g.drawRoundedRectangle (b.reduced (0.5f), 14.0f, 1.2f);
}

void MainComponent::refreshTrackFx (Track& t)
{
    if (auto* r = rowFor (&t)) r->rebuildFx();
}

void MainComponent::showSourceMenu (Rectangle<int> screenArea)
{
    // sorgente dell'analizzatore: solo le tracce (niente master)
    PopupMenu m;
    int id = 1;
    std::vector<Track*> list;
    for (auto& t : engine.getTracks()) { list.push_back (t.get()); m.addItem (id++, t->name, true, analysisSource == t.get()); }
    m.showMenuAsync (PopupMenu::Options().withTargetScreenArea (screenArea), [this, list] (int r)
    {
        if (r <= 0 || r > (int) list.size()) return;
        if (trackExists (list[(size_t) r - 1])) analysisSource = list[(size_t) r - 1];
    });
}

void MainComponent::updateAnalysis()
{
    Track* first = engine.getTracks().empty() ? nullptr : engine.getTracks().front().get();
    // catena in basso: la traccia selezionata, altrimenti la traccia 1
    Track* sel = (selectedTrack != nullptr && hasTrack (selectedTrack)) ? selectedTrack : first;
    if (chainStrip != nullptr && chainStrip->isVisible()) chainStrip->refresh (sel);
    // analizzatore: la traccia scelta nel suo menu, di base la traccia 1 (mai il master)
    if (analysisSource == nullptr || ! trackExists (analysisSource)) analysisSource = first;
    Track* t = analysisSource;
    AudioEngine::analysisTap.uid.store (t != nullptr ? t->uid : -1, std::memory_order_relaxed);
    if (! spectrum.isVisible()) return;   // 60 aggiornamenti al secondo: animazione fluida come i plug-in
    ++analysisTick;
    spectrum.sourceName = t != nullptr ? t->name : String ("nessuna traccia");
    std::array<float, SpectrumView::fftSize> buf;
    double sr = engine.getSampleRate();
    if (previewMode)
    {
        // anteprima senza audio: una voce sintetica (armoniche con formanti + fruscio), per vedere l'analizzatore vivo
        sr = 48000.0;
        Random rng (analysisTick);
        for (int i = 0; i < SpectrumView::fftSize; ++i)
        {
            demoPhase += 2.0 * MathConstants<double>::pi * 165.0 / sr;
            float v = 0.0f;
            for (int h = 1; h < 40; ++h)
            {
                const float f = 165.0f * (float) h;
                const float form = std::exp (-std::pow ((f - 600.0f) / 350.0f, 2.0f)) + 0.6f * std::exp (-std::pow ((f - 2400.0f) / 700.0f, 2.0f)) + 0.05f;
                v += form * std::sin ((float) (demoPhase * h)) / (float) h;
            }
            buf[(size_t) i] = 0.25f * v + 0.004f * (rng.nextFloat() * 2.0f - 1.0f);
        }
    }
    else
    {
        // traccia muta/esclusa/ferma: l'indice non avanza -> silenzio (non l'ultimo fotogramma congelato);
        // appena cambiata la sorgente si mostra silenzio finche' non arrivano campioni della nuova traccia
        const int uidNow = AudioEngine::analysisTap.uid.load (std::memory_order_relaxed);
        const uint32_t w = AudioEngine::analysisTap.copyLatest (buf.data(), SpectrumView::fftSize);
        if (uidNow != lastTapUid) { lastTapUid = uidNow; lastTapWrite = w; tapFresh = 0; tapStall = 0; }
        else if (w != lastTapWrite) { tapFresh = juce::jmin (tapFresh + (int) (w - lastTapWrite), SpectrumView::fftSize); lastTapWrite = w; tapStall = 0; }
        else if (++tapStall > 8) tapFresh = 0;   // ferma da piu' di ~130 ms (i buffer grandi arrivano a scatti)
        for (int i = 0; i < SpectrumView::fftSize - tapFresh; ++i) buf[(size_t) i] = 0.0f;   // solo i campioni della traccia attuale
    }
    spectrum.pushFrame (buf.data(), sr);
}
