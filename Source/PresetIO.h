#pragma once

#include <JuceHeader.h>
#include "AudioEngine.h"

/*  Import/export di preset.
    - Preset del singolo plugin: .fxp (VST2), .vstpreset (VST3), .bmpreset (qualsiasi)
    - Preset di catena effetti (rack): .bmfx
    - Compatibilita' Adobe Audition: lettura/scrittura delle sessioni .sesx
      (tracce, volume, pan, mute, solo e rack effetti VST/VST3 con i loro preset).

    Formato Audition dei dati plugin (presetChunkData, base64):
      VST3: [uint64 LE dimensione IComponent][uint64 LE dimensione IEditController][IComponent][IEditController]
      VST2: chunk grezzo del plugin (effGetChunk)
    componentID: "2:<uniqueID decimale> <nome>" per VST2, "3:<l1> <l2> <l3> <l4>" (class ID esadecimale) per VST3.
*/
namespace PresetIO
{
    using namespace juce;

    //==============================================================================
    // Conversione stato plugin <-> formato Audition
    //==============================================================================
    inline bool isVST3 (const AudioPluginInstance& p) { return p.getPluginDescription().pluginFormatName == "VST3"; }
    inline bool isVST2 (const AudioPluginInstance& p) { return p.getPluginDescription().pluginFormatName == "VST"; }

    inline MemoryBlock toAuditionChunk (AudioPluginInstance& p)
    {
        MemoryBlock out;
        if (isVST3 (p))
        {
            MemoryBlock juceState;
            p.getStateInformation (juceState);
            auto xml = AudioProcessor::getXmlFromBinary (juceState.getData(), (int) juceState.getSize());
            if (xml == nullptr) return out;

            MemoryBlock comp, ctrl;
            if (auto* c = xml->getChildByName ("IComponent"))      comp.fromBase64Encoding (c->getAllSubText());
            if (auto* c = xml->getChildByName ("IEditController")) ctrl.fromBase64Encoding (c->getAllSubText());

            MemoryOutputStream os (out, false);
            os.writeInt64 ((int64) comp.getSize());
            os.writeInt64 ((int64) ctrl.getSize());
            os.write (comp.getData(), comp.getSize());
            os.write (ctrl.getData(), ctrl.getSize());
        }
        else if (auto* vst = p.getVSTClient())
        {
            vst->getChunkData (out, false);
        }
        return out;
    }

    inline bool fromAuditionChunk (AudioPluginInstance& p, const MemoryBlock& data)
    {
        if (data.getSize() == 0) return false;

        if (isVST3 (p))
        {
            if (data.getSize() < 16) return false;
            MemoryInputStream is (data, false);
            const auto compSize = (size_t) is.readInt64();
            const auto ctrlSize = (size_t) is.readInt64();
            if (16 + compSize + ctrlSize > data.getSize()) return false;

            XmlElement state ("VST3PluginState");
            MemoryBlock comp (static_cast<const char*> (data.getData()) + 16, compSize);
            state.createNewChildElement ("IComponent")->addTextElement (comp.toBase64Encoding());
            if (ctrlSize > 0)
            {
                MemoryBlock ctrl (static_cast<const char*> (data.getData()) + 16 + compSize, ctrlSize);
                state.createNewChildElement ("IEditController")->addTextElement (ctrl.toBase64Encoding());
            }
            MemoryBlock juceState;
            AudioProcessor::copyXmlToBinary (state, juceState);
            p.setStateInformation (juceState.getData(), (int) juceState.getSize());
            return true;
        }

        if (auto* vst = p.getVSTClient())
        {
            Span<const std::byte> span { static_cast<const std::byte*> (data.getData()), data.getSize() };
            return vst->setChunkData (span, false) || vst->setChunkData (span, true);
        }
        return false;
    }

    /** componentID stile Audition per un plugin caricato. */
    inline String auditionComponentID (AudioPluginInstance& p)
    {
        if (auto* fx = dynamic_cast<AuditionFx::EffectBase*> (&p))
            return fx->info.guid;
        auto d = p.getPluginDescription();
        if (isVST2 (p))
            return "2:" + String ((uint32) d.uniqueId) + " " + d.name;

        if (auto* v3 = p.getVST3Client())
        {
            auto preset = v3->getPreset();   // header .vstpreset: 'VST3' + versione + class ID (32 caratteri hex)
            if (preset.getSize() >= 40)
            {
                String cid (static_cast<const char*> (preset.getData()) + 8, 32);
                cid = cid.toLowerCase();
                return "3:" + cid.substring (0, 8) + " " + cid.substring (8, 16) + " " + cid.substring (16, 24) + " " + cid.substring (24, 32);
            }
        }
        return {};
    }

    static inline int juceHash (const uint32* v, int n)
    {
        uint32 value = 0;
        for (int i = 0; i < n; ++i) value = value * 31 + v[i];
        return (int) value;
    }

    /** Trova il plugin installato corrispondente a un componentID di Audition. */
    inline std::optional<PluginDescription> findPluginForAudition (const String& componentID, const String& name,
                                                                   const Array<PluginDescription>& known)
    {
        if (auto* info = AuditionFx::findByGuid (componentID))
            return AuditionFx::describe (*info);

        auto norm = [] (String s) { return s.toLowerCase().removeCharacters (" -_.").replace ("waves", ""); };

        if (componentID.startsWith ("2:"))
        {
            const auto uid = (int) (uint32) componentID.fromFirstOccurrenceOf ("2:", false, false).upToFirstOccurrenceOf (" ", false, false).getLargeIntValue();
            for (auto& d : known) if (d.pluginFormatName == "VST" && d.uniqueId == uid) return d;
            for (auto& d : known) if (d.pluginFormatName == "VST" && norm (d.name) == norm (name)) return d;
        }
        else if (componentID.startsWith ("3:"))
        {
            auto words = StringArray::fromTokens (componentID.substring (2), " ", "");
            if (words.size() == 4)
            {
                uint32 longs[4];
                for (int i = 0; i < 4; ++i) longs[i] = (uint32) words[i].getHexValue64();
                const int h = juceHash (longs, 4);
                for (auto& d : known) if (d.pluginFormatName == "VST3" && d.uniqueId == h) return d;
            }
            for (auto& d : known) if (d.pluginFormatName == "VST3" && norm (d.name) == norm (name)) return d;
        }

        // ultima possibilità: stesso nome, qualsiasi formato
        for (auto& d : known) if (norm (d.name) == norm (name)) return d;
        return std::nullopt;
    }

    //==============================================================================
    // Lettura sessione Audition
    //==============================================================================
    struct AuditionSlot  { String componentID, name; bool powered = true; MemoryBlock chunk; std::shared_ptr<XmlElement> xml; };
    struct AuditionTrack { String name; bool isMaster = false; float gainDb = 0, pan = 0; bool mute = false, solo = false; std::vector<AuditionSlot> slots; };

    inline std::vector<AuditionTrack> readAuditionSession (const File& f, String& error)
    {
        std::vector<AuditionTrack> result;
        auto xml = XmlDocument::parse (f);
        if (xml == nullptr || ! xml->hasTagName ("sesx")) { error = "Non e' una sessione Audition (.sesx) valida"; return result; }

        auto* tracks = xml->getChildByName ("session") != nullptr ? xml->getChildByName ("session")->getChildByName ("tracks") : nullptr;
        if (tracks == nullptr) { error = "Nessuna traccia nella sessione"; return result; }

        for (auto* t : tracks->getChildIterator())
        {
            const bool isMaster = t->hasTagName ("masterTrack");
            if (! (isMaster || t->hasTagName ("audioTrack") || t->hasTagName ("busTrack")))
                continue;

            AuditionTrack at;
            at.isMaster = isMaster;
            if (auto* tp = t->getChildByName ("trackParameters"))
                if (auto* n = tp->getChildByName ("name")) at.name = n->getAllSubText().trim();

            if (auto* ap = t->getChildByName ("trackAudioParameters"))
            {
                at.solo = ap->getBoolAttribute ("solo", false);
                for (auto* c : ap->getChildWithTagNameIterator ("component"))
                {
                    const auto id = c->getStringAttribute ("id");
                    for (auto* p : c->getChildWithTagNameIterator ("parameter"))
                    {
                        const auto pn = p->getStringAttribute ("name");
                        const auto v = p->getDoubleAttribute ("parameterValue");
                        if (id == "trackFader" && pn == "volume") at.gainDb = (float) Decibels::gainToDecibels (v, -60.0);
                        if (id == "trackMute"  && pn == "mute")   at.mute = v > 0.5;
                        if (id == "trackPan"   && pn == "Panning") at.pan = (float) jlimit (-1.0, 1.0, v / 100.0);
                    }
                }
            }

            if (auto* rack = t->getChildByName ("effectsRack"))
            {
                for (auto* s : rack->getChildWithTagNameIterator ("slot"))
                {
                    auto* c = s->getChildByName ("component");
                    if (c == nullptr) continue;
                    AuditionSlot as;
                    as.componentID = c->getStringAttribute ("componentID");
                    as.name = c->getStringAttribute ("name");
                    as.powered = s->getBoolAttribute ("powered", true);
                    as.xml = std::make_shared<XmlElement> (*c);
                    if (auto* d = c->getChildByName ("presetChunkData"))
                    {
                        MemoryOutputStream mo (as.chunk, false);
                        Base64::convertFromBase64 (mo, d->getAllSubText().trim());   // base64 standard
                    }
                    at.slots.push_back (std::move (as));
                }
            }
            result.push_back (std::move (at));
        }
        return result;
    }

    /** Carica in una traccia la catena effetti di una traccia Audition. Restituisce gli avvisi. */
    inline StringArray loadAuditionRack (AudioEngine& engine, Track& track, const AuditionTrack& at, const Array<PluginDescription>& known)
    {
        StringArray warnings;
        for (auto& s : at.slots)
        {
            const bool internal = AuditionFx::findByGuid (s.componentID) != nullptr;
            if (! internal && ! (s.componentID.startsWith ("2:") || s.componentID.startsWith ("3:")))
            {
                warnings.add (s.name + ": effetto interno di Audition non ancora clonato (usa un plugin VST equivalente)");
                continue;
            }
            auto desc = findPluginForAudition (s.componentID, s.name, known);
            if (! desc) { warnings.add (s.name + ": plugin non trovato (scansiona i plugin)"); continue; }

            String err;
            auto* slot = engine.addPlugin (track, *desc, err, nullptr, ! s.powered);
            if (slot == nullptr) { warnings.add (s.name + ": " + err); continue; }
            if (auto* fx = dynamic_cast<AuditionFx::EffectBase*> (slot->instance.get()))
            {
                if (s.xml != nullptr && ! fx->readAudition (*s.xml))
                    warnings.add (s.name + ": impostazioni non lette");
            }
            else if (s.chunk.getSize() > 0 && ! fromAuditionChunk (*slot->instance, s.chunk))
                warnings.add (s.name + ": preset non applicato");
        }
        return warnings;
    }

    //==============================================================================
    // Scrittura sessione Audition
    //==============================================================================
    inline void addParam (XmlElement& comp, int index, const String& name, double value)
    {
        auto* p = comp.createNewChildElement ("parameter");
        p->setAttribute ("index", index);
        if (name.isNotEmpty()) p->setAttribute ("name", name);
        p->setAttribute ("parameterValue", value);
    }

    inline XmlElement* newComponent (XmlElement& parent, const String& componentID, const String& id, const String& name)
    {
        auto* c = parent.createNewChildElement ("component");
        c->setAttribute ("componentGuid", Uuid().toDashedString());
        if (componentID.isNotEmpty()) c->setAttribute ("componentID", componentID);
        if (id.isNotEmpty())          c->setAttribute ("id", id);
        if (name.isNotEmpty())        c->setAttribute ("name", name);
        c->setAttribute ("powered", "true");
        return c;
    }

    inline void writeAuditionTrack (XmlElement& parent, const Track& t, int id, int index, StringArray& warnings)
    {
        auto* e = parent.createNewChildElement (t.isMaster ? "masterTrack" : "audioTrack");
        e->setAttribute ("automationLaneOpenState", "false");
        e->setAttribute ("id", id);
        e->setAttribute ("index", index);
        e->setAttribute ("select", "false");
        e->setAttribute ("visible", "true");

        auto* tp = e->createNewChildElement ("trackParameters");
        tp->setAttribute ("trackHeight", 160);
        tp->setAttribute ("trackHue", t.isMaster ? -1 : 20);
        tp->setAttribute ("trackMinimized", "false");
        tp->createNewChildElement ("name")->addTextElement (t.isMaster ? String ("Mix") : t.name);

        auto* ap = e->createNewChildElement ("trackAudioParameters");
        ap->setAttribute ("audioChannelType", "stereo");
        ap->setAttribute ("automationMode", 1);
        ap->setAttribute ("monitoring", "false");
        ap->setAttribute ("recordArmed", "false");
        ap->setAttribute ("solo", t.solo.load() ? "true" : "false");
        ap->setAttribute ("soloSafe", t.isMaster ? "true" : "false");
        auto* to = ap->createNewChildElement ("trackOutput");
        to->setAttribute ("outputID", t.isMaster ? 1 : 10000);
        to->setAttribute ("type", t.isMaster ? "hardwareOutput" : "trackOutput");
        ap->createNewChildElement ("trackInput")->setAttribute ("inputID", -1);

        auto* fader = newComponent (*ap, "Audition.Fader", "trackFader", "volume");
        addParam (*fader, 0, "volume", t.gainDb.load() <= -60.0f ? 0.0 : Decibels::decibelsToGain ((double) t.gainDb.load()));
        addParam (*fader, 1, "static gain", 1.0);
        auto* mute = newComponent (*ap, "Audition.Mute", "trackMute", "Mute");
        addParam (*mute, 0, {}, 0);
        addParam (*mute, 1, "mute", t.mute.load() ? 1 : 0);
        auto* pan = newComponent (*ap, "Audition.StereoPanner", "trackPan", "StereoPanner");
        addParam (*pan, 0, "Panning", t.pan.load() * 100.0);

        auto* rack = e->createNewChildElement ("effectsRack");
        rack->setAttribute ("preFader", "true");
        auto* mix = newComponent (*rack, "Audition.ComponentGroup", "rackMix", {});
        addParam (*mix, 0, {}, 0); addParam (*mix, 1, {}, 0);
        auto* rin = newComponent (*rack, {}, "rackInput", {});
        addParam (*rin, 0, {}, 1); addParam (*rin, 1, {}, 0);
        auto* rout = newComponent (*rack, {}, "rackOutput", {});
        addParam (*rout, 0, {}, 1); addParam (*rout, 1, {}, 0);

        int slotIndex = 0;
        for (auto& s : t.plugins)
        {
            if (s->instance == nullptr) continue;
            if (s->crashed.load()) { warnings.add (s->description.name + ": si e' bloccato, non esportato"); continue; }
            if (auto* fx = dynamic_cast<AuditionFx::EffectBase*> (s->instance.get()); fx != nullptr && ! fx->info.audition)
            {
                warnings.add (s->description.name + ": non esiste in Audition, non esportato");
                continue;
            }
            auto cid = auditionComponentID (*s->instance);
            if (cid.isEmpty()) { warnings.add (s->description.name + ": formato non esportabile in Audition"); continue; }

            auto* slot = rack->createNewChildElement ("slot");
            slot->setAttribute ("powered", s->bypassed.load() ? "false" : "true");
            slot->setAttribute ("slotIndex", slotIndex++);
            auto* c = slot->createNewChildElement ("component");
            c->setAttribute ("componentGuid", Uuid().toDashedString());
            c->setAttribute ("componentID", cid);
            c->setAttribute ("name", s->description.name);
            c->setAttribute ("presetName", "(Personalizzato)");
            if (auto* fx = dynamic_cast<AuditionFx::EffectBase*> (s->instance.get()))
            {
                c->createNewChildElement ("busConfig")->addTextElement (R"({"in":[{"layout":[100,101],"name":"","type":0}],"out":[{"layout":[100,101],"name":"","type":0}]})");
                fx->writeAudition (*c);
                continue;
            }
            auto chunk = toAuditionChunk (*s->instance);
            if (chunk.getSize() > 0)
                c->createNewChildElement ("presetChunkData")->addTextElement (Base64::toBase64 (chunk.getData(), chunk.getSize()));
        }
    }

    inline bool writeAuditionSession (const File& f, const AudioEngine& engine, const std::vector<const Track*>& tracksToWrite,
                                      bool includeMaster, StringArray& warnings)
    {
        XmlElement root ("sesx");
        root.setAttribute ("version", "1.9");
        auto* session = root.createNewChildElement ("session");
        session->setAttribute ("appBuild", "26.0.0.56");
        session->setAttribute ("appVersion", "26.0");
        session->setAttribute ("audioChannelType", "stereo");
        session->setAttribute ("bitDepth", 24);
        session->setAttribute ("duration", (int) engine.getSampleRate() * 30);
        session->setAttribute ("sampleRate", (int) engine.getSampleRate());

        auto* tracks = session->createNewChildElement ("tracks");
        int index = 1;
        for (auto* t : tracksToWrite)
            writeAuditionTrack (*tracks, *t, 10000 + index, index, warnings), ++index;
        if (includeMaster)
            writeAuditionTrack (*tracks, engine.getMaster(), 10000, index, warnings);

        auto* state = session->createNewChildElement ("sessionState");
        state->setAttribute ("ctiPosition", 0);
        state->setAttribute ("smpteStart", 0);
        root.createNewChildElement ("files");

        XmlElement::TextFormat fmt;
        fmt.dtd = "<!DOCTYPE sesx>";
        return root.writeTo (f, fmt);
    }

    //==============================================================================
    // Preset catena effetti (.bmfx) e preset singolo plugin
    //==============================================================================
    inline std::unique_ptr<XmlElement> chainToXml (const Track& t)
    {
        auto root = std::make_unique<XmlElement> ("BMLIVE_FXCHAIN");
        root->setAttribute ("version", 1);
        for (auto& s : t.plugins)
        {
            if (s->instance == nullptr) continue;
            auto* e = root->createNewChildElement ("SLOT");
            e->setAttribute ("bypass", s->bypassed.load());
            e->addChildElement (s->description.createXml().release());
            MemoryBlock mb;
            s->getState (mb);   // plugin andato in crash: ultimo stato buono
            e->setAttribute ("state", mb.toBase64Encoding());
        }
        return root;
    }

    inline StringArray loadChainXml (AudioEngine& engine, Track& track, const XmlElement& root,
                                     const std::function<PluginDescription (const PluginDescription&)>& resolve)
    {
        StringArray warnings;
        for (auto* s : root.getChildWithTagNameIterator ("SLOT"))
        {
            auto* d = s->getChildByName ("PLUGIN");
            PluginDescription desc;
            if (d == nullptr || ! desc.loadFromXml (*d)) continue;
            desc = resolve (desc);
            MemoryBlock state;
            state.fromBase64Encoding (s->getStringAttribute ("state"));
            String err;
            if (engine.addPlugin (track, desc, err, &state, s->getBoolAttribute ("bypass")) == nullptr)
                warnings.add (desc.name + ": " + err);
        }
        return warnings;
    }

    inline String presetExtensionFor (AudioPluginInstance& p)
    {
        if (isVST3 (p)) return ".vstpreset";
        if (isVST2 (p)) return ".fxp";
        return ".bmpreset";
    }

    inline bool savePluginPreset (AudioPluginInstance& p, const File& f)
    {
        MemoryBlock data;
        const auto ext = f.getFileExtension().toLowerCase();
        if (ext == ".vstpreset")
        {
            auto* v3 = p.getVST3Client();
            if (v3 == nullptr) return false;
            data = v3->getPreset();
        }
        else if (ext == ".fxp" || ext == ".fxb")
        {
            auto* v2 = p.getVSTClient();
            if (v2 == nullptr || ! v2->saveToFXBFile (data, ext == ".fxb")) return false;
        }
        else
        {
            p.getStateInformation (data);
        }
        return data.getSize() > 0 && f.replaceWithData (data.getData(), data.getSize());
    }

    inline bool loadPluginPreset (AudioPluginInstance& p, const File& f)
    {
        MemoryBlock data;
        if (! f.loadFileAsData (data) || data.getSize() == 0) return false;
        const auto ext = f.getFileExtension().toLowerCase();
        if (ext == ".vstpreset")
        {
            auto* v3 = p.getVST3Client();
            return v3 != nullptr && v3->setPreset (data);
        }
        if (ext == ".fxp" || ext == ".fxb")
        {
            auto* v2 = p.getVSTClient();
            return v2 != nullptr && v2->loadFromFXBFile ({ static_cast<const std::byte*> (data.getData()), data.getSize() });
        }
        p.setStateInformation (data.getData(), (int) data.getSize());
        return true;
    }
}
