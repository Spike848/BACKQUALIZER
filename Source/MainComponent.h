#pragma once

#include <JuceHeader.h>
#include "AudioEngine.h"
#include "LookAndFeel.h"
#include "PresetIO.h"
#include "ScaledContent.h"

class MainComponent;

//==============================================================================
class LevelMeter : public juce::Component
{
public:
    void setLevels (float l, float r)
    {
        levelL = juce::jmax (l, levelL * 0.82f);
        levelR = juce::jmax (r, levelR * 0.82f);
        if (l >= 1.0f || r >= 1.0f) clipHold = 60;
        else if (clipHold > 0) --clipHold;
        // ridisegna solo se cambia qualcosa di visibile (risparmia CPU)
        const int key = juce::roundToInt (juce::Decibels::gainToDecibels (levelL, -61.0f) * 2.0f) * 1000
                      + juce::roundToInt (juce::Decibels::gainToDecibels (levelR, -61.0f) * 2.0f) * 3 + (clipHold > 0 ? 1 : 0);
        if (key != lastKey) { lastKey = key; repaint(); }
    }

    LevelMeter() { setOpaque (true); }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (Palette::panel);
        auto area = getLocalBounds().toFloat();
        g.setColour (juce::Colour (0xff050304));
        g.fillRoundedRectangle (area, 2.0f);

        auto clip = area.removeFromTop (4.0f);
        g.setColour (clipHold > 0 ? Palette::danger : juce::Colour (0xff2a0c0c));
        g.fillRect (clip.reduced (1.0f, 0.0f));
        area.removeFromTop (1.0f);

        auto w = (area.getWidth() - 3.0f) / 2.0f;
        drawBar (g, { area.getX() + 1.0f, area.getY(), w, area.getHeight() }, levelL);
        drawBar (g, { area.getX() + 2.0f + w, area.getY(), w, area.getHeight() }, levelR);
    }

private:
    // meter a segmenti LED, come le barre del logo: giallo in basso, arancio, rosso in alto
    static void drawBar (juce::Graphics& g, juce::Rectangle<float> r, float level)
    {
        const float db = juce::Decibels::gainToDecibels (level, -60.0f);
        const float prop = juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 66.0f);
        const float segH = 3.0f, gap = 1.0f;
        const int numSegs = juce::jmax (1, (int) ((r.getHeight() + gap) / (segH + gap)));
        const int lit = juce::roundToInt (prop * (float) numSegs);

        for (int i = 0; i < numSegs; ++i)
        {
            const float t = (float) i / (float) juce::jmax (1, numSegs - 1);
            auto c = t < 0.5f ? Palette::fireYellow.interpolatedWith (Palette::fireOrange, t * 2.0f)
                              : Palette::fireOrange.interpolatedWith (Palette::fireRed, (t - 0.5f) * 2.0f);
            auto seg = juce::Rectangle<float> (r.getX(), r.getBottom() - (float) (i + 1) * (segH + gap) + gap, r.getWidth(), segH);
            g.setColour (i < lit ? c : c.withAlpha (0.10f));
            g.fillRect (seg);
        }
    }

    float levelL = 0.0f, levelR = 0.0f;
    int clipHold = 0, lastKey = -1;
};

//==============================================================================
/** Meter orizzontale in dB con scala e valore di picco (sotto il fader). */
class DbMeter : public juce::Component, public juce::SettableTooltipClient
{
public:
    void setLevels (float l, float r)
    {
        levelL = juce::jmax (l, levelL * 0.85f);
        levelR = juce::jmax (r, levelR * 0.85f);
        const float pk = juce::jmax (l, r);
        if (pk >= hold) { hold = pk; holdFrames = 45; }
        else if (--holdFrames <= 0) hold *= 0.92f;
        const int key = juce::roundToInt (juce::Decibels::gainToDecibels (levelL, -61.0f) * 2.0f) * 100000
                      + juce::roundToInt (juce::Decibels::gainToDecibels (levelR, -61.0f) * 2.0f) * 300
                      + juce::roundToInt (juce::Decibels::gainToDecibels (hold, -61.0f) * 10.0f);
        if (key != lastKey) { lastKey = key; repaint(); }
    }

    DbMeter() { setOpaque (true); }

    void mouseDown (const juce::MouseEvent&) override { hold = 0.0f; repaint(); }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (Palette::panel);
        auto r = getLocalBounds().toFloat();
        auto text = r.removeFromRight (46.0f);
        const float holdDb = juce::Decibels::gainToDecibels (hold, -60.0f);
        g.setColour (holdDb >= 0.0f ? Palette::danger : Palette::fireYellow);
        g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
        g.drawText (holdDb <= -60.0f ? juce::String ("-inf") : juce::String (holdDb, 1), text, juce::Justification::centredRight);

        r.removeFromRight (4.0f);
        auto bars = r.removeFromTop (10.0f);
        g.setColour (juce::Colour (0xff050304));
        g.fillRect (bars);
        drawBar (g, bars.removeFromTop (5.0f).reduced (0.0f, 0.5f), levelL);
        drawBar (g, bars.reduced (0.0f, 0.5f), levelR);

        // scala dB: tacche per tutti i valori, numeri solo dove c'è spazio (in ordine di importanza)
        const juce::Font font (juce::FontOptions (11.0f));
        g.setFont (font);
        for (int db : { -48, -36, -24, -18, -12, -6, -3, 0, 6 })
        {
            const float x = xFor ((float) db, r);
            g.setColour (db == 0 ? Palette::fireRed : Palette::textDim.withAlpha (0.6f));
            g.drawVerticalLine ((int) x, r.getY(), r.getY() + 3.0f);
        }
        std::vector<juce::Range<float>> used;
        for (int db : { 0, -12, -24, -48, 6, -6, -36, -18, -3 })
        {
            const auto label = db > 0 ? "+" + juce::String (db) : juce::String (db);
            const float w = juce::GlyphArrangement::getStringWidth (font, label) + 2.0f;
            const float x = juce::jlimit (r.getX(), r.getRight() - w, xFor ((float) db, r) - w * 0.5f);
            const juce::Range<float> span (x - 3.0f, x + w + 3.0f);
            bool overlaps = false;
            for (auto& u : used) if (u.intersects (span)) { overlaps = true; break; }
            if (overlaps) continue;
            used.push_back (span);
            g.setColour (db == 0 ? Palette::fireOrange : Palette::textDim);
            g.drawText (label, juce::Rectangle<float> (x, r.getY() + 3.0f, w, 12.0f), juce::Justification::centred, false);
        }
    }

private:
    static float xFor (float db, juce::Rectangle<float> r)
    {
        return r.getX() + juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 66.0f) * r.getWidth();
    }

    static void drawBar (juce::Graphics& g, juce::Rectangle<float> r, float level)
    {
        const float db = juce::Decibels::gainToDecibels (level, -60.0f);
        const float litX = xFor (db, r);
        const float segW = 3.0f, gap = 1.0f;
        for (float x = r.getX(); x < r.getRight(); x += segW + gap)
        {
            const float t = (x - r.getX()) / juce::jmax (1.0f, r.getWidth());
            auto c = t < 0.75f ? Palette::fireYellow.interpolatedWith (Palette::fireOrange, t / 0.75f)
                               : Palette::fireOrange.interpolatedWith (Palette::fireRed, (t - 0.75f) / 0.25f);
            g.setColour (x < litX ? c : c.withAlpha (0.08f));
            g.fillRect (juce::Rectangle<float> (x, r.getY(), segW, r.getHeight()));
        }
    }

    float levelL = 0.0f, levelR = 0.0f, hold = 0.0f;
    int holdFrames = 0, lastKey = -1;
};

//==============================================================================
class FxSlotButton : public juce::TextButton
{
public:
    std::function<void()> onLeftClick, onRightClick;

    void clicked (const juce::ModifierKeys& mods) override
    {
        if (mods.isPopupMenu()) { if (onRightClick) onRightClick(); }
        else if (onLeftClick)   onLeftClick();
    }
};

//==============================================================================
/** Una riga dell'elenco effetti (uno sotto l'altro): accensione, nome, rimozione. */
class FxSlotRow : public juce::Component
{
public:
    FxSlotRow()
    {
        for (auto* b : { (juce::Button*) &power, (juce::Button*) &name, (juce::Button*) &remove }) addAndMakeVisible (b);
        remove.setButtonText ("x");
        power.setClickingTogglesState (false);
    }
    void resized() override
    {
        auto r = getLocalBounds();
        power.setBounds (r.removeFromLeft (40));
        r.removeFromLeft (3);
        remove.setBounds (r.removeFromRight (24));
        r.removeFromRight (3);
        name.setBounds (r);
    }
    juce::TextButton power, remove;
    FxSlotButton name;
};

//==============================================================================
class TrackRow : public juce::Component
{
public:
    TrackRow (MainComponent& ownerIn, Track& trackIn);

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;

    void refreshRouting();
    void rebuildFx();
    int getPreferredHeight() const
    {
        const int base = 100;
        if (! track.fxExpanded) return base;
        return juce::jmax (base, 10 + 30 + 4 + (int) (track.plugins.size()) * 29 + 30 + 12);
    }
    void updateMeter()
    {
        const float l = track.peakL.exchange (0.0f);
        const float r = track.peakR.exchange (0.0f);
        meter.setLevels (l, r);
        dbMeter.setLevels (l, r);
    }

    Track& track;

private:
    void showTrackMenu();

    MainComponent& owner;
    juce::Label nameLabel;
    juce::ComboBox inBox, outBox;
    std::vector<Route> inOptions, outOptions;
    juce::TextButton muteButton { "M" }, soloButton { "S" }, monoButton { "MONO" }, removeButton;
    juce::Slider fader, panKnob;
    LevelMeter meter;
    DbMeter dbMeter;
    juce::OwnedArray<FxSlotRow> fxRows;
    juce::TextButton fxToggle, addFxButton { "+ FX" };
    juce::Label fxLabel;
};

//==============================================================================
class PluginWindow : public juce::DocumentWindow
{
public:
    PluginWindow (PluginSlot& s, const juce::String& title, std::function<void (PluginWindow*)> onCloseIn)
        : DocumentWindow (title, Palette::panel, DocumentWindow::closeButton | DocumentWindow::minimiseButton),
          slot (s), onClose (std::move (onCloseIn))
    {
        setUsingNativeTitleBar (true);

        juce::AudioProcessorEditor* ed = nullptr;
        if (s.instance->hasEditor())
            ed = s.instance->createEditorAndMakeActive();
        if (ed == nullptr)
            ed = new juce::GenericAudioProcessorEditor (*s.instance);

        if (dynamic_cast<AuditionFx::EffectBase*> (s.instance.get()) != nullptr)
        {
            // effetti integrati: finestra ridimensionabile, tutto scala in proporzione
            const int w = ed->getWidth(), h = ed->getHeight();
            setContentOwned (new ScaledContent (ed, w, h, ScaledContent::Mode::fit), true);
            setResizable (true, true);
            getConstrainer()->setFixedAspectRatio ((double) w / (double) h);
            setResizeLimits (w / 2, h / 2, w * 3, h * 3);
        }
        else
        {
            setContentOwned (ed, true);
            setResizable (ed->isResizable(), false);
        }
        setTopLeftPosition (juce::Random::getSystemRandom().nextInt (200) + 120,
                            juce::Random::getSystemRandom().nextInt (150) + 120);
        setVisible (true);
    }

    ~PluginWindow() override { clearContentComponent(); }

    void closeButtonPressed() override { onClose (this); }

    PluginSlot& slot;

private:
    std::function<void (PluginWindow*)> onClose;
};

//==============================================================================
class PluginManagerPanel : public juce::Component, private juce::Timer
{
public:
    PluginManagerPanel (juce::AudioPluginFormatManager& fmIn, juce::KnownPluginList& list,
                        const juce::File& deadMansPedal, juce::PropertiesFile* propsIn)
        : fm (fmIn), props (propsIn), listComponent (fmIn, list, deadMansPedal, propsIn, true)
    {
        using namespace juce;
        title.setText ("Cartelle da cui leggere i plugin", dontSendNotification);
        title.setFont (FontOptions (16.0f, Font::bold));
        title.setColour (Label::textColourId, Palette::fireYellow);
        addAndMakeVisible (title);

        for (auto* f : fm.getFormats())
        {
            if (f->getName() != "VST3" && f->getName() != "VST") continue;
            auto* e = entries.add (new Entry());
            e->format = f;
            e->label.setText (f->getName() == "VST3" ? "VST3" : "VST2 (.dll)", dontSendNotification);
            e->label.setFont (FontOptions (14.0f, Font::bold));
            e->label.setColour (Label::textColourId, Palette::text);
            e->paths = std::make_unique<FileSearchPathListComponent>();
            e->paths->setPath (props != nullptr ? PluginListComponent::getLastSearchPath (*props, *f) : f->getDefaultLocationsToSearch());
            e->paths->setTooltip ("Aggiungi (+), togli (-) o riordina le cartelle. Le sottocartelle vengono lette automaticamente.");
            e->lastSaved = e->paths->getPath().toString();
            e->scan.setButtonText ("Scansiona " + e->label.getText());
            e->scan.setColour (TextButton::textColourOffId, Palette::accent);
            e->scan.onClick = [this, e] { save(); scan (*e); };
            e->reset.setButtonText ("Predefinite");
            e->reset.setTooltip ("Ripristina le cartelle standard di Windows per questo formato");
            e->reset.onClick = [e] { e->paths->setPath (e->format->getDefaultLocationsToSearch()); };
            addAndMakeVisible (e->label);
            addAndMakeVisible (*e->paths);
            addAndMakeVisible (e->scan);
            addAndMakeVisible (e->reset);
        }
        scanAll.setColour (TextButton::buttonColourId, Palette::fireRed.darker (0.3f));
        scanAll.onClick = [this] { save(); queue.clear(); for (auto* e : entries) queue.add (e); };   // uno alla volta
        addAndMakeVisible (scanAll);

        info.setText ("Le cartelle vengono salvate da sole. Se un plugin manda in crash la scansione, "
                      "al riavvio viene messo nella lista nera automaticamente.", dontSendNotification);
        info.setColour (Label::textColourId, Palette::textDim);
        info.setFont (FontOptions (13.0f));
        addAndMakeVisible (info);
        addAndMakeVisible (listComponent);
        startTimerHz (4);
        setSize (900, 680);
    }

    ~PluginManagerPanel() override { save(); }

    void resized() override
    {
        auto r = getLocalBounds().reduced (10);
        auto head = r.removeFromTop (26);
        scanAll.setBounds (head.removeFromRight (170));
        title.setBounds (head);
        r.removeFromTop (4);
        auto folders = r.removeFromTop (190);
        const int w = entries.isEmpty() ? folders.getWidth() : (folders.getWidth() - 10 * (entries.size() - 1)) / entries.size();
        for (auto* e : entries)
        {
            auto c = folders.removeFromLeft (w);
            folders.removeFromLeft (10);
            auto top = c.removeFromTop (26);
            e->reset.setBounds (top.removeFromRight (100));
            top.removeFromRight (6);
            e->scan.setBounds (top.removeFromRight (140));
            e->label.setBounds (top);
            c.removeFromTop (4);
            e->paths->setBounds (c);
        }
        r.removeFromTop (6);
        info.setBounds (r.removeFromTop (22));
        r.removeFromTop (4);
        listComponent.setBounds (r);
    }

private:
    struct Entry
    {
        juce::AudioPluginFormat* format = nullptr;
        juce::Label label;
        std::unique_ptr<juce::FileSearchPathListComponent> paths;
        juce::TextButton scan, reset;
        juce::String lastSaved;
    };

    void timerCallback() override
    {
        save();
        if (! queue.isEmpty() && ! listComponent.isScanning())
            scan (*queue.removeAndReturn (0));
    }

    void save()
    {
        if (props == nullptr) return;
        for (auto* e : entries)
        {
            const auto now = e->paths->getPath().toString();
            if (now != e->lastSaved)
            {
                juce::PluginListComponent::setLastSearchPath (*props, *e->format, e->paths->getPath());
                props->saveIfNeeded();
                e->lastSaved = now;
            }
        }
    }

    void scan (Entry& e)
    {
        // scansiona direttamente le cartelle scelte (senza ulteriori finestre di conferma)
        auto files = e.format->searchPathsForPlugins (e.paths->getPath(), true, false);
        if (files.isEmpty())
        {
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Plugin",
                "Nessun plugin " + e.label.getText() + " trovato nelle cartelle indicate.");
            return;
        }
        listComponent.scanFor (*e.format, files);
    }

    juce::AudioPluginFormatManager& fm;
    juce::PropertiesFile* props;
    juce::PluginListComponent listComponent;
    juce::OwnedArray<Entry> entries;
    juce::Array<Entry*> queue;
    juce::TextButton scanAll { "Scansiona tutto" };
    juce::Label title, info;
};

//==============================================================================
class SimpleWindow : public juce::DocumentWindow
{
public:
    SimpleWindow (const juce::String& title, juce::Component* content, std::function<void()> onCloseIn)
        : DocumentWindow (title, Palette::panel, DocumentWindow::closeButton), onClose (std::move (onCloseIn))
    {
        setUsingNativeTitleBar (true);
        const int w = content->getWidth() > 0 ? content->getWidth() : 600, h = content->getHeight() > 0 ? content->getHeight() : 400;
        setContentOwned (new ScaledContent (content, w, h, ScaledContent::Mode::fill), true);
        setResizable (true, false);
        setResizeLimits (w / 3, h / 3, 10000, 10000);
        centreWithSize (w, h);
        setVisible (true);
    }

    void closeButtonPressed() override { if (onClose) onClose(); }

private:
    std::function<void()> onClose;
};

//==============================================================================
class MainComponent : public juce::Component,
                      public juce::FileDragAndDropTarget,
                      private juce::ChangeListener,
                      private juce::Timer
{
public:
    MainComponent();
    ~MainComponent() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    // usati dalle TrackRow
    AudioEngine& getEngine()  { return engine; }
    juce::AudioDeviceManager::AudioDeviceSetup getDeviceSetup() const { return deviceManager.getAudioDeviceSetup(); }
    enum class RouteKind { input, trackOutput, masterOutput };
    std::vector<Route> fillRouteBox (juce::ComboBox&, RouteKind);
    juce::Array<juce::AudioIODeviceType*> auxDeviceTypes();
    juce::Array<juce::AudioIODeviceType*> findTypesFor (const juce::String& name, bool input);
    juce::Array<juce::AudioIODeviceType*> scannedTypes;
    void setRoute (Track&, bool input, const Route&);
    void showChainPresetMenu (Track&, juce::Component& target);
    void showPresetMenu();
    void showAddPluginMenu (Track&, juce::Component& target);
    void showSlotMenu (Track&, PluginSlot&, juce::Component& target);
    void removeSlot (Track&, PluginSlot*);
    void importApoInto (Track&);
    void importApoFile (Track&, const juce::File&, bool replaceExisting);
    void showApoPanel();
    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int x, int y) override;
    void openPluginWindow (PluginSlot&, const juce::String& trackName);
    void removeTrack (Track&);
    void moveTrack (Track&, int delta);
    void addTrack();
    void showPluginManager();
    void showAudioSettings();

    void saveSessionOnExit();
    float getSavedZoom();
    void saveZoom (float);
    void showZoomMenu();
    bool trackExists (const Track*) const;
    void parentHierarchyChanged() override { updateTitle(); }

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void timerCallback() override;

    void rebuildRows();
    void closeWindowsFor (Track&);
    void closeWindowFor (PluginSlot&);
    void refreshRouting();
    void resolveRouting (bool forceReopen);
    void updateTitle();
    void importAuditionSession (const juce::File&);
    void importChainInto (Track&, const juce::File&);
    void exportChain (Track&, const juce::File&);
    void exportAuditionSession (const juce::File&);
    void launchChooser (const juce::String& title, const juce::String& patterns, bool save,
                        const juce::String& defaultName, std::function<void (const juce::File&)> onChosen);
    void showWarnings (const juce::String& title, const juce::StringArray&);

    void newProject();
    void openProject();
    void saveProject (bool saveAs);
    bool loadFromFile (const juce::File&, bool showErrors);
    bool saveToFile (const juce::File&);
    juce::PluginDescription resolveDescription (const juce::PluginDescription&) const;

    juce::File getAppDataFolder() const;
    juce::File getSessionFile() const { return getAppDataFolder().getChildFile ("UltimaSessione.bmlive"); }

    //==============================================================================
    StudioLookAndFeel lnf;
    juce::ApplicationProperties appProperties;
    juce::AudioDeviceManager deviceManager;
    juce::AudioPluginFormatManager formatManager;
    juce::KnownPluginList knownPlugins;
    AudioEngine engine { formatManager };

    juce::TextButton newButton { "Nuovo" }, openButton { "Apri" }, saveButton { "Salva" }, saveAsButton { "Salva con nome" },
                     addTrackButton { "+ Traccia" }, audioButton { "Audio..." }, pluginsButton { "Plugin..." },
                     presetButton { "Preset..." }, testButton { "Test L/R" }, apoButton { "EQ APO..." }, zoomButton { "100%" };
    juce::Label statusLabel, cpuLabel, titleLabel;
    juce::Image logo, watermark;

    juce::Viewport viewport;
    juce::Component trackList;
    juce::OwnedArray<TrackRow> rows;
    std::unique_ptr<TrackRow> masterRow;

    juce::OwnedArray<PluginWindow> pluginWindows;
    std::unique_ptr<SimpleWindow> pluginManagerWindow, audioSettingsWindow, apoWindow;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::TooltipWindow tooltips { this, 600 };

    juce::File currentFile;
    int trackCounter = 0;

    std::vector<std::unique_ptr<AuxDevice>> auxDevices;
    double lastSampleRate = 0.0;
    int lastBlockSize = 0;
    juce::String lastTypeName;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainComponent)
};
