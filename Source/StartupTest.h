#pragma once
#include <JuceHeader.h>
#include "AudioEngine.h"

/** Misura quanto costa aprire un progetto: lettura del file e caricamento di ogni plugin.
    Uso: BACKQUALIZER.exe --test-startup "progetto.bmlive" "risultato.txt"
    Non apre la scheda audio: i plugin vengono creati e preparati come all'avvio. */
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
        return out;
    }
}
