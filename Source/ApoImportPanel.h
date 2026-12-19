#pragma once
// Sezione "Importa da Equalizer APO": sfoglia le cartelle con i .txt/.cfg/.peace, anteprima curva, importa nelle tracce.

class ApoImportPanel : public juce::Component,
                       public juce::FileDragAndDropTarget,
                       private juce::ListBoxModel
{
public:
    ApoImportPanel (MainComponent& o, juce::PropertiesFile* p) : owner (o), props (p)
    {
        using namespace juce;
        title.setText ("Importa set da Equalizer APO (.txt, .cfg, .peace)", dontSendNotification);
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
        trackBox.beforePopup = [this] { refreshTracks(); };   // nomi e tracce sempre aggiornati all'apertura del menu
        addAndMakeVisible (trackBox);
        replaceToggle.setToggleState (true, dontSendNotification);
        replaceToggle.setTooltip ("Se la traccia ha gia' un Equalizer APO, sostituisce il suo set invece di aggiungerne un altro");
        addAndMakeVisible (replaceToggle);

        setOpaque (true);   // paint() riempie tutto lo sfondo
        hint.setText ("Suggerimento: puoi anche trascinare i file .txt/.cfg/.peace qui (o i .txt/.cfg direttamente su una traccia).", dontSendNotification);
        hint.setColour (Label::textColourId, Palette::textDim);
        addAndMakeVisible (hint);

        // cartella predefinita: quella usata l'ultima volta, altrimenti quella di Equalizer APO
        File def (props != nullptr ? props->getValue ("apoFolder") : String());
        if (! def.isDirectory()) def = File ("C:\\Program Files\\EqualizerAPO\\config");
        if (! def.isDirectory()) def = File::getSpecialLocation (File::userDocumentsDirectory);   // scansionata senza sottocartelle (vedi scan)
        folder = def;
        refreshTracks();
        scan();
        setSize (980, 640);
    }

    /** Ricostruisce l'elenco delle tracce; la selezione resta sulla stessa traccia (per uid stabile) se esiste ancora.
        Si ricordano gli uid e non i puntatori: una traccia nuova allocata all'indirizzo di una eliminata non va confusa. */
    void refreshTracks()
    {
        const int old = trackBox.getSelectedId() - 1;
        const int keep = juce::isPositiveAndBelow (old, (int) trackUids.size()) ? trackUids[(size_t) old] : -1;
        trackBox.clear (juce::dontSendNotification);
        trackUids.clear();
        int sel = 1;
        for (auto& t : owner.getEngine().getTracks())
        {
            trackUids.push_back (t->uid);
            trackBox.addItem (t->name, (int) trackUids.size());
            if (t->uid == keep) sel = (int) trackUids.size();
        }
        trackUids.push_back (owner.getEngine().getMaster().uid);
        trackBox.addItem ("Master", (int) trackUids.size());
        if (trackUids.back() == keep) sel = (int) trackUids.size();
        trackBox.setSelectedId (sel, juce::dontSendNotification);
    }

    void paint (juce::Graphics& g) override
    {
        using namespace juce;
        g.fillAll (Palette::background);
        auto gr = graph.toFloat();
        g.setColour (Colour (0xff070405)); g.fillRect (gr);
        g.setColour (Palette::outline);    g.drawRect (gr);
        if (program == nullptr) return;

        // curve in cache: ricalcolate solo se cambiano il set selezionato o l'area del grafico
        curves.update (program, 0.0, graph);
        const double lo = curves.lo, hi = curves.hi;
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
        curves.strokeCurves (g);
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
    bool isInterestedInFileDrag (const juce::StringArray& dropped) override
    {
        for (auto& f : dropped) if (isApoFile (juce::File (f)) || juce::File (f).isDirectory()) return true;
        return false;
    }
    void filesDropped (const juce::StringArray& dropped, int, int) override
    {
        // tutti gli elementi: la prima cartella diventa quella attiva, i set delle altre e i file si aggiungono
        bool folderSet = false;
        juce::File last;
        for (auto& f : dropped)
        {
            juce::File file (f);
            if (file.isDirectory())
            {
                if (! folderSet) { setFolder (file, false); folderSet = true; continue; }
                for (auto& e : juce::RangedDirectoryIterator (file, false, apoWildcard, juce::File::findFiles))
                    extraFiles.addIfNotAlreadyThere (e.getFile());
            }
            else if (isApoFile (file)) { extraFiles.addIfNotAlreadyThere (file); last = file; }
        }
        scan();
        if (last != juce::File()) select (last);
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
        if (current.getSize() > maxPreviewBytes)   // un set di Equalizer APO e' di pochi KB: niente anteprima di file enormi
        {
            preview.setText ({}, false);
            program.reset();
            info.setText ("File troppo grande per l'anteprima (" + juce::File::descriptionOfSizeInBytes (current.getSize()) + ")", juce::dontSendNotification);
            repaint();
            return;
        }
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

    void setFolder (const juce::File& f, bool rescan = true)
    {
        folder = f;
        if (props != nullptr) props->setValue ("apoFolder", f.getFullPathName());
        if (rescan) scan();
    }

    /** Aggiunge i set (.txt/.cfg/.peace) di dir e delle sottocartelle fino a depth livelli (con un tetto al numero di file). */
    void scanDir (const juce::File& dir, int depth)
    {
        for (auto& e : juce::RangedDirectoryIterator (dir, false, "*", juce::File::findFilesAndDirectories))
        {
            if (files.size() >= maxScanFiles) return;
            const auto f = e.getFile();
            if (e.isDirectory()) { if (depth > 0 && ! e.isHidden()) scanDir (f, depth - 1); }
            else if (isApoFile (f)) files.add (f);
        }
    }

    void scan()
    {
        files.clear();
        // Documenti (ripiego quando manca Equalizer APO): solo la cartella stessa, niente sottocartelle
        const bool isDocuments = folder == juce::File::getSpecialLocation (juce::File::userDocumentsDirectory);
        if (folder.isDirectory())
            scanDir (folder, isDocuments ? 0 : maxScanDepth);
        for (auto& f : extraFiles) files.addIfNotAlreadyThere (f);
        FileSorter sorter;
        files.sort (sorter);
        folderLabel.setText ("Cartella: " + folder.getFullPathName() + "   (" + juce::String (files.size()) + " file)", juce::dontSendNotification);
        list.updateContent();
        // la ListBox ricorda l'indice, non il file: si riseleziona il file corrente (per percorso) o si azzera tutto
        const int keep = current != juce::File() ? files.indexOf (current) : -1;
        if (keep >= 0) list.selectRow (keep);
        else
        {
            list.deselectAllRows();
            current = juce::File();
            program.reset();
            preview.setText ({}, false);
            info.setText ({}, juce::dontSendNotification);
            repaint();
        }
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
        chooser = std::make_unique<juce::FileChooser> ("Aggiungi file di Equalizer APO", folder, apoWildcard);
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
        if (! current.existsAsFile() || ! juce::isPositiveAndBelow (ti, (int) trackUids.size())) return;
        if (current.getSize() > maxPreviewBytes)   // non e' un set di Equalizer APO (pochi KB): non si importa
        {
            info.setText ("File troppo grande (" + juce::File::descriptionOfSizeInBytes (current.getSize()) + "): non e' un set di Equalizer APO, non importato", juce::dontSendNotification);
            return;
        }
        // la traccia puo' essere stata eliminata: si ritrova per uid tra quelle che esistono adesso
        auto* t = findTrackByUid (trackUids[(size_t) ti]);
        if (t == nullptr) { refreshTracks(); info.setText ("La traccia scelta non esiste piu': scegline un'altra", juce::dontSendNotification); return; }
        owner.importApoFile (*t, current, replaceToggle.getToggleState());
        info.setText ("Importato \"" + current.getFileName() + "\" in " + (t->isMaster ? juce::String ("Master") : t->name), juce::dontSendNotification);
    }

    /** Traccia (o master) con questo uid, nullptr se non esiste piu'. */
    Track* findTrackByUid (int uid) const
    {
        auto& engine = owner.getEngine();
        if (engine.getMaster().uid == uid) return &engine.getMaster();
        for (auto& t : engine.getTracks())
            if (t->uid == uid) return t.get();
        return nullptr;
    }

    /** ComboBox che avvisa prima di aprire il menu (per aggiornare l'elenco delle tracce). */
    struct TrackBox : juce::ComboBox
    {
        std::function<void()> beforePopup;
        void showPopup() override { if (beforePopup) beforePopup(); juce::ComboBox::showPopup(); }
    };

    static constexpr juce::int64 maxPreviewBytes = 1024 * 1024;
    static constexpr const char* apoWildcard = "*.txt;*.cfg;*.peace";   // come l'editor dell'Equalizer APO
    static bool isApoFile (const juce::File& f) { return f.hasFileExtension ("txt;cfg;peace"); }
    static constexpr int maxScanDepth = 3, maxScanFiles = 5000;

    struct FileSorter { static int compareElements (const juce::File& a, const juce::File& b) { return a.getFullPathName().compareNatural (b.getFullPathName()); } };

    MainComponent& owner;
    juce::PropertiesFile* props;
    juce::Label title, folderLabel, info, trackLabel, hint;
    juce::TextButton folderBtn { "Scegli cartella..." }, addBtn { "Aggiungi file..." }, refreshBtn { "Aggiorna" }, importBtn { "Importa nella traccia" };
    juce::ListBox list;
    juce::TextEditor preview;
    TrackBox trackBox;
    juce::ToggleButton replaceToggle { "Sostituisci l'Equalizer APO gia' presente" };
    juce::File folder, current;
    juce::Array<juce::File> files, extraFiles;
    std::vector<int> trackUids;   // uid delle voci di trackBox (id voce = indice + 1)
    std::shared_ptr<AuditionFx::ApoProgram> program;
    AuditionFx::ApoCurveCache curves;
    juce::Rectangle<int> graph;
    std::unique_ptr<juce::FileChooser> chooser;
};
