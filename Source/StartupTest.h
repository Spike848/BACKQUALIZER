#pragma once
#include <JuceHeader.h>
#include "AudioEngine.h"

/** Misura quanto costa aprire un progetto: lettura del file e caricamento di ogni plugin.
    Uso: BACKQUALIZER.exe --test-startup "progetto.bmlive" "risultato.txt"
    Non apre la scheda audio: i plugin vengono creati e preparati come all'avvio. */
double bqProcessMemoryMB();   // WinUtil.cpp

namespace StartupTest
{
    using namespace juce;

    inline String run (const File& project)
    {
        String out;
        auto now = [] { return Time::getMillisecondCounterHiRes(); };

        AudioPluginFormatManager fm;
        addDefaultFormatsToManager (fm);
        AudioEngine engine { fm };
        engine.prepareForTest (48000.0, 256, 2, 2);

        double t = now();
        auto xml = XmlDocument::parse (project);
        if (xml == nullptr) return "File non leggibile: " + project.getFullPathName();
        out << "Lettura del file: " << String (now() - t, 1) << " ms\n\n";

        // un plugin alla volta, per vedere quali pesano (stesso percorso del caricamento vero)
        double totalPlugins = 0.0;
        auto* scratch = engine.addTrack ("misura", Colours::white);
        for (auto* tr : xml->getChildIterator())
        {
            out << tr->getStringAttribute ("name", tr->getTagName()) << ":\n";
            for (auto* s : tr->getChildWithTagNameIterator ("SLOT"))
            {
                auto* d = s->getChildByName ("PLUGIN");
                PluginDescription desc;
                if (d == nullptr || ! desc.loadFromXml (*d)) continue;
                MemoryBlock state;
                state.fromBase64Encoding (s->getStringAttribute ("state"));
                String err;
                t = now();
                auto* slot = engine.addPlugin (*scratch, desc, err, &state);
                const double ms = now() - t;
                totalPlugins += ms;
                out << "  " << desc.name << " (" << desc.pluginFormatName << "): " << String (ms, 1) << " ms"
                    << (slot == nullptr ? "  ERRORE " + err : String()) << "\n";
            }
        }
        out << "\nTotale plugin uno per uno: " << String (totalPlugins, 1) << " ms\n";

        // caricamento completo, come all'apertura del programma (plugin gia' in cache del sistema)
        t = now();
        auto errors = engine.loadState (*xml, [] (const PluginDescription& dd) { return dd; }, [] (int) { return Colours::white; });
        out << "Caricamento completo del progetto (seconda volta): " << String (now() - t, 1) << " ms\n";
        if (! errors.isEmpty()) out << "Errori: " << errors.joinIntoString ("; ") << "\n";

        // avvio progressivo (come all'apertura del programma): tracce subito, plugin dopo
        std::vector<AudioEngine::PendingPlugin> pending;
        t = now();
        engine.loadState (*xml, [] (const PluginDescription& dd) { return dd; }, [] (int) { return Colours::white; }, &pending);
        out << "\nAvvio progressivo: finestra utilizzabile dopo " << String (now() - t, 1) << " ms, poi " << (int) pending.size() << " plugin in coda\n";
        double longest = 0.0;
        t = now();
        for (auto& p : pending)
        {
            Track* tr = nullptr;
            if (engine.getMaster().uid == p.trackUid) tr = &engine.getMaster();
            for (auto& x : engine.getTracks()) if (x->uid == p.trackUid) tr = x.get();
            if (tr == nullptr) continue;
            String err;
            const double t1 = now();
            engine.addPlugin (*tr, p.desc, err, &p.state, p.bypassed);
            longest = jmax (longest, now() - t1);
        }
        out << "Plugin completati dopo altri " << String (now() - t, 1) << " ms (passo piu' lungo, durante il quale la finestra non risponde: "
            << String (longest, 1) << " ms)\n";

        // CPU di ogni plugin con audio vero (10 s di voce finta: rumore + toni), tutte le tracce sull'ingresso 1-2.
        // Nessuna scheda audio: si chiama il motore direttamente come farebbe il driver.
        engine.sleepWhenSilent = false;
        engine.getMaster().loading = false;
        for (auto& tr : engine.getTracks())
        {
            tr->loading = false;          // caricamento progressivo finito
            tr->mute = false;             // per la misura suonano tutte (anche quelle mute nella sessione)
            tr->solo = false;
            tr->inRoute = { "", 0, true };
            engine.applyRouting (*tr, nullptr, nullptr, true, false);
        }
        out << "\nMemoria del processo con la sessione caricata: " << String (bqProcessMemoryMB(), 0) << " MB\n";
        std::map<PluginSlot*, double> load;
        AudioBuffer<float> in (2, 256), o (2, 256);
        Random rnd (1);
        const int blocks = 48000 * 10 / 256;
        double total = 0.0, worst = 0.0;
        for (int bl = 0; bl < blocks; ++bl)
        {
            for (int i = 0; i < 256; ++i)
            {
                const double k = bl * 256.0 + i;
                const float x = (rnd.nextFloat() - 0.5f) * 0.02f + 0.2f * (float) (std::sin (k * 0.02) * (0.5 + 0.5 * std::sin (k * 0.0003)));
                in.setSample (0, i, x); in.setSample (1, i, x);
            }
            const double t1 = now();
            engine.audioDeviceIOCallbackWithContext (in.getArrayOfReadPointers(), 2, o.getArrayOfWritePointers(), 2, 256, {});
            const double ms = now() - t1;
            if (bl > 20) { total += ms; worst = jmax (worst, ms); }
            for (auto* tr : [&] { std::vector<Track*> v; for (auto& x : engine.getTracks()) v.push_back (x.get()); v.push_back (&engine.getMaster()); return v; }())
                for (auto& s : tr->plugins) load[s.get()] += s->cpuLoad.load();
        }
        out << "Audio (blocchi da 256 a 48 kHz = 5,33 ms): media " << String (total / (blocks - 21), 2) << " ms, peggiore "
            << String (worst, 2) << " ms, CPU " << String (total / (blocks - 21) / 5.333 * 100.0, 1) << "% di un core\n";
        out << "CPU per plugin (media, % del tempo di ogni blocco):\n";
        std::vector<std::pair<double, String>> rows;
        for (auto* tr : [&] { std::vector<Track*> v; for (auto& x : engine.getTracks()) v.push_back (x.get()); v.push_back (&engine.getMaster()); return v; }())
            for (auto& s : tr->plugins)
                rows.push_back ({ load[s.get()] / blocks * 100.0, "  " + tr->name + " / " + s->description.name
                                  + " (latenza " + String (s->instance != nullptr ? s->instance->getLatencySamples() / 48.0 : 0.0, 1) + " ms)" });
        std::sort (rows.begin(), rows.end(), [] (auto& a, auto& b) { return a.first > b.first; });
        for (auto& r : rows) out << r.second << ": " << String (r.first, 2) << "%\n";
        return out;
    }
}
