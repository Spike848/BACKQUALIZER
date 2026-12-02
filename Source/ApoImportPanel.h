#pragma once
// Sezione "Importa da Equalizer APO": sfoglia le cartelle con i .txt, anteprima curva, importa nelle tracce.

class ApoImportPanel : public juce::Component,
                       public juce::FileDragAndDropTarget,
                       private juce::ListBoxModel
{
public:
    ApoImportPanel (MainComponent& o, juce::PropertiesFile* p) : owner (o), props (p)
    {
        using namespace juce;
        title.setText ("Importa set da Equalizer APO (.txt)", dontSendNotification);
        title.setFont (FontOptions (18.0f, Font::bold));
        title.setColour (Label::textColourId, Palette::fireYellow);
        addAndMakeVisible (title);

        folderLabel.setColour (Label::textColourId, Palette::textDim);
        addAndMakeVisible (folderLabel);
        for (auto* b : { &folderBtn, &addBtn, &refreshBtn, &importBtn }) addAndMakeVisible (b);
        folderBtn.onClick  = [this] { chooseFolder(); };
        addBtn.onClick     = [this] { addFiles(); };
        refreshBtn.onClick = [this] { scan(); };
        importBtn.onClick  = [this] { doImport(); };
        importBtn.setColour (TextButton::buttonColourId, Palette::fireRed.darker (0.3f));

        list.setModel (this);
        list.setRowHeight (24);
        list.setColour (ListBox::backgroundColourId, Colour (0xff070405));
        addAndMakeVisible (list);

        preview.setMultiLine (true);
        preview.setReadOnly (true);
        preview.setFont (FontOptions (Font::getDefaultMonospacedFontName(), 12.5f, Font::plain));
        preview.setColour (TextEditor::backgroundColourId, Colour (0xff070405));
        addAndMakeVisible (preview);
        info.setColour (Label::textColourId, Palette::textDim);
        addAndMakeVisible (info);

        trackLabel.setText ("Traccia:", dontSendNotification);
        addAndMakeVisible (trackLabel);
        addAndMakeVisible (trackBox);
        replaceToggle.setToggleState (true, dontSendNotification);
        replaceToggle.setTooltip ("Se la traccia ha gia' un Equalizer APO, sostituisce il suo set invece di aggiungerne un altro");
        addAndMakeVisible (replaceToggle);

        hint.setText ("Suggerimento: puoi anche trascinare i file .txt qui o direttamente su una traccia.", dontSendNotification);
        hint.setColour (Label::textColourId, Palette::textDim);
        addAndMakeVisible (hint);

        // cartella predefinita: quella usata l'ultima volta, altrimenti quella di Equalizer APO
        File def (props != nullptr ? props->getValue ("apoFolder") : String());
        if (! def.isDirectory()) def = File ("C:\\Program Files\\EqualizerAPO\\config");
        if (! def.isDirectory()) def = File::getSpecialLocation (File::userDocumentsDirectory);
        folder = def;
        refreshTracks();
        scan();
        setSize (980, 640);
    }

    void refreshTracks()
    {
        trackBox.clear (juce::dontSendNotification);
        tracks.clear();
        for (auto& t : owner.getEngine().getTracks()) { tracks.push_back (t.get()); trackBox.addItem (t->name, (int) tracks.size()); }
        tracks.push_back (&owner.getEngine().getMaster());
        trackBox.addItem ("Master", (int) tracks.size());
        trackBox.setSelectedId (1, juce::dontSendNotification);
    }

    void paint (juce::Graphics& g) override
    {
        using namespace juce;
        g.fillAll (Palette::background);
        auto gr = graph.toFloat();
        g.setColour (Colour (0xff070405)); g.fillRect (gr);
        g.setColour (Palette::outline);    g.drawRect (gr);
        if (program == nullptr) return;

        double lo = -12, hi = 12;
        std::vector<double> resp[2];
        for (int c = 0; c < 2; ++c)
            for (float x = gr.getX(); x <= gr.getRight(); x += 2.0f)
            {
                const double f = std::pow (10.0, jmap ((double) x, (double) gr.getX(), (double) gr.getRight(), std::log10 (20.0), std::log10 (20000.0)));
                std::complex<double> h (1.0, 0.0);
                for (auto& q : program->ch[c].filters) h *= q.response (MathConstants<double>::twoPi * f / 48000.0);
                const double d = 20.0 * std::log10 (jmax (1.0e-9, std::abs (h))) + program->graphicDb (c, f) + program->ch[c].gainDb;
                resp[c].push_back (d);
                lo = jmin (lo, d - 3); hi = jmax (hi, d + 3);
            }
        lo = jmax (lo, -60.0); hi = jmin (hi, 30.0);
        g.setFont (FontOptions (10.0f));
        for (double f : { 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0 })
        {
            const float x = (float) jmap (std::log10 (f), std::log10 (20.0), std::log10 (20000.0), (double) gr.getX(), (double) gr.getRight());
            g.setColour (Palette::outline.withAlpha (0.7f)); g.drawVerticalLine ((int) x, gr.getY(), gr.getBottom());
            g.setColour (Palette::textDim);
            g.drawText (f >= 1000 ? String (f / 1000) + "k" : String ((int) f), Rectangle<float> (x - 15, gr.getBottom() - 13, 30, 12), Justification::centred);
        }
        for (int d = (int) std::ceil (lo / 6) * 6; d <= hi; d += 6)
        {
            const float y = (float) jmap ((double) d, lo, hi, (double) gr.getBottom(), (double) gr.getY());
            g.setColour (d == 0 ? Palette::textDim.withAlpha (0.6f) : Palette::outline.withAlpha (0.5f));
            g.drawHorizontalLine ((int) y, gr.getX(), gr.getRight());
            g.setColour (Palette::textDim);
            g.drawText (String (d), Rectangle<float> (gr.getRight() - 28, y - 6, 26, 12), Justification::centredRight);
        }
        const Colour cols[2] = { Palette::fireOrange, Palette::fireYellow.withAlpha (0.8f) };
        for (int c = 1; c >= 0; --c)
        {
            Path path;
            for (size_t k = 0; k < resp[c].size(); ++k)
            {
                const float x = gr.getX() + (float) k * 2.0f;
                const float y = (float) jmap (resp[c][k], lo, hi, (double) gr.getBottom(), (double) gr.getY());
                if (k == 0) path.startNewSubPath (x, y); else path.lineTo (x, y);
            }
            g.setColour (cols[c]);
            g.strokePath (path, PathStrokeType (c == 0 ? 2.0f : 1.2f));
        }
        g.setColour (Palette::textDim);
        g.drawText ("L arancio  -  R giallo", gr.reduced (6).removeFromTop (14), Justification::topLeft);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (12);
        title.setBounds (r.removeFromTop (28));
        auto top = r.removeFromTop (30);
        folderBtn.setBounds (top.removeFromLeft (140)); top.removeFromLeft (6);
        addBtn.setBounds (top.removeFromLeft (120));    top.removeFromLeft (6);
        refreshBtn.setBounds (top.removeFromLeft (90)); top.removeFromLeft (10);
        folderLabel.setBounds (top);
        r.removeFromTop (8);

        auto bottom = r.removeFromBottom (34);
        trackLabel.setBounds (bottom.removeFromLeft (60));
        trackBox.setBounds (bottom.removeFromLeft (220).reduced (0, 3)); bottom.removeFromLeft (10);
        replaceToggle.setBounds (bottom.removeFromLeft (300)); 
        importBtn.setBounds (bottom.removeFromRight (200));
        hint.setBounds (r.removeFromBottom (22));
        r.removeFromBottom (4);

        list.setBounds (r.removeFromLeft (320));
        r.removeFromLeft (10);
        graph = r.removeFromTop (r.getHeight() / 2);
        r.removeFromTop (6);
        info.setBounds (r.removeFromTop (22));
        preview.setBounds (r);
    }

    // trascina e rilascia
    bool isInterestedInFileDrag (const juce::StringArray& files) override
    {
        for (auto& f : files) if (f.endsWithIgnoreCase (".txt") || juce::File (f).isDirectory()) return true;
        return false;
    }
    void filesDropped (const juce::StringArray& files, int, int) override
    {
        for (auto& f : files)
        {
            juce::File file (f);
            if (file.isDirectory()) { setFolder (file); return; }
            if (file.hasFileExtension ("txt")) extraFiles.addIfNotAlreadyThere (file);
        }
        scan();
        if (! extraFiles.isEmpty()) select (extraFiles.getLast());
    }

private:
    int getNumRows() override { return files.size(); }
    void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected) override
    {
        using namespace juce;
        if (! isPositiveAndBelow (row, files.size())) return;
        if (selected) { g.setColour (Palette::fireRed.withAlpha (0.45f)); g.fillRect (0, 0, w, h); }
        g.setColour (selected ? Colours::white : Palette::text);
        g.setFont (FontOptions (13.0f));
        auto f = files[row];
        auto name = f.isAChildOf (folder) ? f.getRelativePathFrom (folder) : f.getFileName();
        g.drawText (name, 8, 0, w - 12, h, Justification::centredLeft, true);
    }
    void selectedRowsChanged (int row) override
    {
        if (! juce::isPositiveAndBelow (row, files.size())) return;
        current = files[row];
        auto text = current.loadFileAsString();
        preview.setText (text, false);
        program = AuditionFx::parseApo (text, 48000.0, current.getParentDirectory());
        juce::String s = juce::String (program->numFilters) + " filtri";
        bool hasGraphic = ! program->ch[0].graphic.empty() || ! program->ch[1].graphic.empty();
        if (hasGraphic) s << " + GraphicEQ";
        s << ",  preamp " << juce::String (program->ch[0].gainDb, 1) << " dB";
        if (! program->warnings.isEmpty()) s << "   |   " << program->warnings.joinIntoString ("; ");
        info.setText (s, juce::dontSendNotification);
        repaint();
    }
    void listBoxItemDoubleClicked (int, const juce::MouseEvent&) override { doImport(); }

    void setFolder (const juce::File& f)
    {
        folder = f;
        if (props != nullptr) props->setValue ("apoFolder", f.getFullPathName());
        scan();
    }

    void scan()
    {
        files.clear();
        if (folder.isDirectory())
            for (auto& e : juce::RangedDirectoryIterator (folder, true, "*.txt", juce::File::findFiles))
                files.add (e.getFile());
        for (auto& f : extraFiles) files.addIfNotAlreadyThere (f);
        FileSorter sorter;
        files.sort (sorter);
        folderLabel.setText ("Cartella: " + folder.getFullPathName() + "   (" + juce::String (files.size()) + " file)", juce::dontSendNotification);
        list.updateContent();
        list.repaint();
    }

    void select (const juce::File& f)
    {
        const int i = files.indexOf (f);
        if (i >= 0) list.selectRow (i);
    }

    void chooseFolder()
    {
        chooser = std::make_unique<juce::FileChooser> ("Cartella dei set di Equalizer APO", folder);
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                              [this] (const juce::FileChooser& fc) { if (fc.getResult().isDirectory()) setFolder (fc.getResult()); });
    }

    void addFiles()
    {
        chooser = std::make_unique<juce::FileChooser> ("Aggiungi file di Equalizer APO", folder, "*.txt");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::canSelectMultipleItems,
                              [this] (const juce::FileChooser& fc)
        {
            for (auto& f : fc.getResults()) extraFiles.addIfNotAlreadyThere (f);
            scan();
            if (! fc.getResults().isEmpty()) select (fc.getResults().getLast());
        });
    }

    void doImport()
    {
        const int ti = trackBox.getSelectedId() - 1;
        if (! current.existsAsFile() || ! juce::isPositiveAndBelow (ti, (int) tracks.size())) return;
        auto* t = tracks[(size_t) ti];
        if (! owner.trackExists (t) && ! t->isMaster) { refreshTracks(); return; }
        owner.importApoFile (*t, current, replaceToggle.getToggleState());
        info.setText ("Importato \"" + current.getFileName() + "\" in " + (t->isMaster ? juce::String ("Master") : t->name), juce::dontSendNotification);
    }

    struct FileSorter { static int compareElements (const juce::File& a, const juce::File& b) { return a.getFullPathName().compareNatural (b.getFullPathName()); } };

    MainComponent& owner;
    juce::PropertiesFile* props;
    juce::Label title, folderLabel, info, trackLabel, hint;
    juce::TextButton folderBtn { "Scegli cartella..." }, addBtn { "Aggiungi file..." }, refreshBtn { "Aggiorna" }, importBtn { "Importa nella traccia" };
    juce::ListBox list;
    juce::TextEditor preview;
    juce::ComboBox trackBox;
    juce::ToggleButton replaceToggle { "Sostituisci l'Equalizer APO gia' presente" };
    juce::File folder, current;
    juce::Array<juce::File> files, extraFiles;
    std::vector<Track*> tracks;
    std::shared_ptr<AuditionFx::ApoProgram> program;
    juce::Rectangle<int> graph;
    std::unique_ptr<juce::FileChooser> chooser;
};
