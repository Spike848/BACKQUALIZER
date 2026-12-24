#pragma once
// "Voce a scatti": sequenza di effetti brevi (ripetizioni, nastro che si ferma, rovescio, robot...) pensata per la voce.
// Incluso da AuditionEffects.h (dopo TonalBalance.h, stessa base EffectBase).
//
//  - una SCENA = blocchi su 4 piste + suono di ogni blocco. Le piste si sovrappongono e lavorano in serie, dall'alto in basso;
//    i tasti dal vivo stanno su una quinta pista, dopo le altre.
//  - latenza zero: ogni effetto lavora sulla voce gia' passata (memoria per pista). Quando non suona nulla l'uscita e' identica
//    all'ingresso, bit per bit.
//  - ogni entrata e uscita e' una dissolvenza; le testine di lettura cambiano posto sempre con una giunta sfumata.
//  - il caso viene da un seme: stessa scena + stesso seme = stesso risultato, con qualsiasi buffer.

namespace GlitchDsp
{
    using namespace juce;

    enum KindId { none = 0, repeat, tape, reverse, shuffle, hold, pitch, robot, ring, scratch, gate, crush, dist, filter, echo, chance, numKinds };
    constexpr int numOwn = 6, numVals = 12, maxBlocks = 64, numLanes = 4, numScenes = 8;
    enum Common { cType = 6, cFreq, cQ, cPan, cVol, cMix };

    //============================================================================== tempi
    struct TimeInfo { float beats, ms; const char* name; };
    inline const std::array<TimeInfo, 26>& times()
    {
        static const std::array<TimeInfo, 26> t { {
            { 4.0f, 0, "1/1" }, { 2.0f, 0, "1/2" }, { 1.5f, 0, "1/4." }, { 1.0f, 0, "1/4" }, { 0.75f, 0, "1/8." }, { 2.0f / 3.0f, 0, "1/4T" }, { 0.5f, 0, "1/8" },
            { 0.375f, 0, "1/16." }, { 1.0f / 3.0f, 0, "1/8T" }, { 0.25f, 0, "1/16" }, { 0.1875f, 0, "1/32." }, { 1.0f / 6.0f, 0, "1/16T" }, { 0.125f, 0, "1/32" },
            { 1.0f / 12.0f, 0, "1/32T" }, { 0.0625f, 0, "1/64" }, { 1.0f / 24.0f, 0, "1/64T" },
            { 0, 500, "500 ms" }, { 0, 350, "350 ms" }, { 0, 250, "250 ms" }, { 0, 180, "180 ms" }, { 0, 120, "120 ms" }, { 0, 80, "80 ms" }, { 0, 50, "50 ms" }, { 0, 30, "30 ms" }, { 0, 20, "20 ms" }, { 0, 12, "12 ms" } } };
        return t;
    }
    enum TimeIdx { t1 = 0, t2, t4d, t4, t8d, t4t, t8, t16d, t8t, t16, t32d, t16t, t32, t32t, t64, t64t };

    //============================================================================== comandi di ogni effetto
    enum class Unit { plain, time, words };
    struct Ctl
    {
        String name, tip;
        float lo = 0, hi = 1, def = 0, centre = 0;
        String unit;
        int decimals = 0;
        Unit type = Unit::plain;
        StringArray words;
        String text (float v) const
        {
            if (type == Unit::time)  return times()[(size_t) jlimit (0, 25, roundToInt (v))].name;
            if (type == Unit::words) return words[jlimit (0, words.size() - 1, roundToInt (v))];
            if (unit == "Hz" && v >= 1000.0f) return String (v / 1000.0f, 1) + " kHz";
            return (decimals == 0 ? String (roundToInt (v)) : String (v, decimals)) + (unit.isEmpty() ? String() : " " + unit);
        }
    };
    struct KindInfo { String name, tip; std::vector<Ctl> own; };

    inline Ctl num (const String& n, const String& tip, float lo, float hi, float def, const String& unit, float centre = 0, int dec = 0) { Ctl c; c.name = n; c.tip = tip; c.lo = lo; c.hi = hi; c.def = def; c.unit = unit; c.centre = centre; c.decimals = dec; return c; }
    inline Ctl tim (const String& n, const String& tip, int def) { Ctl c; c.name = n; c.tip = tip; c.lo = 0; c.hi = 25; c.def = (float) def; c.type = Unit::time; return c; }
    inline Ctl wrd (const String& n, const String& tip, const StringArray& w, int def) { Ctl c; c.name = n; c.tip = tip; c.lo = 0; c.hi = (float) (w.size() - 1); c.def = (float) def; c.type = Unit::words; c.words = w; return c; }

    inline const std::array<KindInfo, numKinds>& kinds()
    {
        static const std::array<KindInfo, numKinds> k = []
        {
            const String pc ("%");
            const String down (u8"Gi\u00f9 e su"), up (u8"Su e gi\u00f9"), depth (u8"Profondit\u00e0"), speed (u8"Velocit\u00e0");
            std::array<KindInfo, numKinds> a;
            a[none].name = "Asciutto";
            a[repeat] = { "Ripeti", "Prende un pezzetto di voce e lo ripete: balbuzie, rulli, palla che rimbalza.", {
                tim ("Inizio", "Lunghezza delle prime ripetizioni. In fondo alla corsa ci sono i tempi liberi, in millisecondi.", t16),
                tim ("Fine", "Lunghezza a cui arrivano le ripetizioni: diversa da Inizio = rullo che accelera o rallenta.", t16),
                num ("Passaggio", "In quanta parte del blocco si passa da Inizio a Fine.", 5, 100, 100, pc),
                num ("Calo", "Quanto si abbassa il volume a ogni ripetizione.", 0, 80, 0, pc),
                num ("Intonazione", u8"Semitoni in pi\u00f9 o in meno a ogni ripetizione: la voce sale o scende a gradini.", -12, 12, 0, "st") } };
            a[tape] = { "Nastro", "Il nastro che rallenta fino a fermarsi, con l'intonazione che cade davvero, o che riparte.", {
                wrd ("Modo", "Cosa fa il nastro nel blocco. Gli ultimi due si ripetono fino alla fine del blocco.", StringArray { String ("Ferma"), String ("Parte"), down, up }, 0),
                tim ("Frenata", "Quanto ci mette a fermarsi.", t4),
                tim ("Ripresa", u8"Quanto ci mette a tornare a velocit\u00e0 normale.", t8),
                num ("Curva", u8"Negativo = frena subito, positivo = tiene la velocit\u00e0 e poi crolla.", -100, 100, 0, pc) } };
            a[reverse] = { "Rovescio", "La voce appena detta, al contrario.", {
                tim ("Tempo", "Lunghezza di ogni pezzo rovesciato.", t8),
                wrd ("Modo", "Indietro: sempre al contrario. Va e viene: avanti, poi indietro, poi avanti...", { "Indietro", "Va e viene" }, 0),
                num (speed, u8"Velocit\u00e0 della lettura: sotto 100% pi\u00f9 lenta e grave, sopra pi\u00f9 veloce e acuta.", 50, 200, 100, pc, 100),
                num ("Crescendo", "Ogni pezzo parte piano e cresce.", 0, 100, 0, pc) } };
            a[shuffle] = { "Rimescola", "Pesca a caso pezzi di voce detti poco prima e li rimonta in un altro ordine.", {
                tim ("Minimo", u8"Il pezzo pi\u00f9 corto.", t16),
                tim ("Massimo", u8"Il pezzo pi\u00f9 lungo.", t8),
                tim ("Memoria", "Fin dove si torna indietro a pescare.", t2),
                num ("Mescola", u8"Probabilit\u00e0 di pescare un pezzo vecchio invece di lasciare la voce com'\u00e8.", 0, 100, 100, pc),
                num ("Ripete", u8"Probabilit\u00e0 di ridire lo stesso pezzo.", 0, 100, 20, pc),
                num ("Rovescia", u8"Probabilit\u00e0 di leggere il pezzo al contrario.", 0, 100, 15, pc) } };
            a[hold] = { "Allunga", "Tiene ferma una vocale o fa scorrere la voce al rallentatore, senza cambiarne la nota.", {
                num (speed, u8"0% = vocale congelata, 50% = al rallentatore a met\u00e0.", 0, 100, 0, pc),
                num ("Intonazione", "Alza o abbassa la voce tenuta.", -12, 12, 0, "st"),
                num ("Grana", "Lunghezza dei pezzetti di voce: corti = ruvido, lunghi = liscio.", 20, 200, 60, "ms", 60),
                num ("Movimento", "Quanto si sposta a caso nella voce: toglie l'effetto di suono fermo.", 0, 100, 10, pc),
                num ("Morbidezza", "Quanto si fondono i pezzetti: basso = scattoso.", 5, 100, 100, pc),
                num ("Segue voce", "Il volume di chi parla cambia la lunghezza della grana.", -100, 100, 0, pc) } };
            a[pitch] = { "Tono", "Sposta l'intonazione: gigante, folletto, scivolate.", {
                num ("Semitoni", "Di quanto cambia la nota.", -24, 24, -5, "st"),
                num ("Scivola", "Semitoni aggiunti poco alla volta fino alla fine del blocco.", -24, 24, 0, "st"),
                num ("Grana", u8"Corta = pi\u00f9 pronta, lunga = pi\u00f9 liscia sulle voci gravi.", 20, 100, 45, "ms") } };
            a[robot] = { "Robot", "Voce su una nota sola, come una macchina che parla.", {
                num ("Nota", "Frequenza fissa della voce.", 50, 400, 110, "Hz", 130),
                num ("Voce", u8"Rende la voce pi\u00f9 grande (negativo) o pi\u00f9 piccola (positivo) senza cambiare la nota.", -12, 12, 0, "st"),
                num ("Durezza", "Basso = morbido e parlante, alto = elettrico.", 0, 100, 40, pc) } };
            a[ring] = { "Metallo", "Moltiplica la voce per un tono: campana, alieno, citofono rotto.", {
                num ("Frequenza", "Nota del tono che moltiplica la voce.", 20, 4000, 220, "Hz", 300),
                num (depth, "Quanto la voce viene moltiplicata.", 0, 100, 100, pc),
                num ("Portante", "Fa sentire anche il tono, che segue il volume della voce.", 0, 100, 0, pc),
                num ("Stereo", "Sfasa il tono tra sinistra e destra: suono che gira.", 0, 180, 0, u8"\u00b0"),
                num ("Segue voce", u8"Voce forte = tono pi\u00f9 alto (o pi\u00f9 basso, se negativo).", -100, 100, 0, pc),
                num ("Risposta", "In quanto tempo il tono segue la voce.", 5, 500, 60, "ms", 60) } };
            a[scratch] = { "Graffio", "La voce va avanti e indietro come un disco sotto la mano.", {
                tim ("Tempo", "Durata di ogni movimento avanti e indietro.", t8),
                num ("Ampiezza", "Poco = tremolio dell'intonazione, tanto = graffio vero.", 5, 250, 120, pc),
                num ("Forma", "Mano dolce (0%) o colpo secco avanti e ritorno lento.", 0, 100, 0, pc),
                num ("Taglio", "Zittisce il ritorno della mano.", 0, 100, 0, pc) } };
            a[gate] = { "Taglia", "Apre e chiude la voce a ritmo. I livelli dei passi si disegnano qui accanto.", {
                tim ("Passo", "Durata di ogni passo.", t16),
                num ("Passi", "Quanti passi prima di ricominciare.", 1, 16, 4, {}),
                num ("Apertura", "Quanta parte del passo resta aperta.", 10, 100, 60, pc),
                num ("Morbidezza", "Bordi secchi o sfumati.", 0, 100, 15, pc),
                num (depth, "100% = silenzio tra un passo e l'altro.", 0, 100, 100, pc) } };
            a[crush] = { "Sgrana", "Pochi bit e pochi campioni: videogioco, giocattolo, segreteria. Si adatta da solo al volume della voce.", {
                num ("Bit", u8"Meno bit = pi\u00f9 granuloso.", 1, 16, 5, "bit", 6, 1),
                num ("Frequenza", "Campioni al secondo: bassa = metallico e cupo.", 400, 24000, 7000, "Hz", 5000),
                num ("Segue voce", "Il volume della voce cambia la frequenza.", -100, 100, 0, pc),
                num ("Levigatura", "Toglie gli spigoli in alto.", 0, 100, 20, pc),
                num ("Instabile", "Campioni irregolari, come un apparecchio rotto.", 0, 100, 0, pc),
                wrd ("Tipo", "Pulito: i suoni deboli spariscono. Sporco: anche i suoni deboli gracchiano.", { "Pulito", "Sporco" }, 0) } };
            a[dist] = { "Distorci", "Distorsione che resta allo stesso volume della voce.", {
                wrd ("Tipo", "Morbida, Dura, Piega (l'onda si ripiega), Ottava (raddrizza l'onda e aggiunge l'ottava sopra).", { "Morbida", "Dura", "Piega", "Ottava" }, 0),
                num ("Spinta", "Quanto si spinge.", 0, 48, 18, "dB"),
                num ("Tono", "Negativo = scuro, positivo = tagliente.", -100, 100, 0, pc),
                num ("Pulita", "Quanta voce senza distorsione.", 0, 100, 0, pc),
                num ("Effetto", "Quanta voce distorta.", 0, 100, 100, pc) } };
            a[filter] = { "Filtro", "Filtro che si muove da una frequenza all'altra lungo il blocco.", {
                wrd ("Tipo", "Scuro = toglie gli alti, Telefono = solo i medi, Sottile = toglie i bassi.", { "Scuro", "Telefono", "Sottile" }, 0),
                num ("Da", "Frequenza all'inizio del blocco.", 80, 16000, 8000, "Hz", 1000),
                num ("A", "Frequenza alla fine del blocco.", 80, 16000, 300, "Hz", 1000),
                num ("Risonanza", u8"Pi\u00f9 alta = il filtro \"canta\".", 0, 100, 35, pc) } };
            a[echo] = { "Eco", "Lancia nell'eco le parole del blocco: la coda continua anche dopo.", {
                tim ("Tempo", "Distanza tra una ripetizione e l'altra.", t8d),
                num ("Scivolata", "Quanto ci mette un nuovo Tempo: lungo = l'intonazione si piega.", 0, 1000, 0, "ms", 200),
                num ("Stereo", u8"Ritardo in pi\u00f9 a destra: eco larga.", 0, 50, 10, pc),
                num ("Mandata", "Quanta voce entra nell'eco.", 0, 100, 100, pc),
                num ("Ripetizioni", "Quanto dura la coda.", 0, 92, 50, pc),
                num ("Ritorno", "Volume dell'eco.", 0, 150, 70, pc) } };
            a[chance].name = "Casuale";
            a[chance].tip = u8"Sceglie da solo un effetto diverso a ogni giro. Clic destro su un tasto: quanto spesso pu\u00f2 uscire.";
            return a;
        }();
        return k;
    }
    inline const std::array<Ctl, 6>& commons()
    {
        static const std::array<Ctl, 6> c { {
            wrd ("Filtro", "Filtro sul suono del blocco: togli gli alti, i bassi, tutto tranne i medi, o solo i medi.", { "Spento", "Scuro", "Sottile", "Banda", "Buco" }, 0),
            num ("Freq. filtro", "Frequenza del filtro del blocco.", 60, 16000, 1500, "Hz", 1000),
            num ("Risalto", "Quanto risalta la frequenza del filtro.", 0, 100, 10, "%"),
            num ("Pan", "Sposta il blocco a sinistra o a destra.", -100, 100, 0, {}),
            num ("Volume", "Volume del blocco.", -24, 6, 0, "dB", 0, 1),
            num ("Mix blocco", "Quanto effetto rispetto alla voce originale. Anche con la rotella sul blocco.", 0, 100, 100, "%") } };
        return c;
    }
    inline const Ctl& ctl (int kind, int i)
    {
        static const Ctl empty;
        if (i >= numOwn) return commons()[(size_t) (i - numOwn)];
        const auto& o = kinds()[(size_t) kind].own;
        return i < (int) o.size() ? o[(size_t) i] : empty;
    }

    //============================================================================== scene
    struct Block
    {
        uint8 start = 0, len = 1, lane = 0, kind = repeat;
        uint16 id = 0;
        float v[numVals] {};
        uint8 gate[16] { 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100 };
        void defaults (int k)
        {
            kind = (uint8) k;
            for (int i = 0; i < numVals; ++i) v[i] = ctl (k, i).def;
            for (auto& g : gate) g = 100;
        }
        void clean()
        {
            kind = (uint8) jlimit (1, numKinds - 1, (int) kind);
            lane = (uint8) jmin ((int) lane, numLanes - 1);
            for (int i = 0; i < numVals; ++i)
            {
                const auto& c = ctl (kind, i);
                v[i] = std::isfinite (v[i]) ? jlimit (c.lo, c.hi, v[i]) : c.def;
            }
            for (auto& g : gate) g = (uint8) jmin (100, (int) g);
        }
        int end() const { return start + len; }
    };
    struct Scene
    {
        uint8 beats = 4, divs = 4;
        int16 origin = -1;                 // schema pronto da cui viene (-1 = fatto a mano, 100 = generato)
        uint8 count = 0;
        uint8 weight[numKinds] {};         // quanto spesso esce ogni effetto nei blocchi "Casuale": 0 mai .. 3 spesso
        Block b[maxBlocks];
        Block brush[numKinds];             // suono dei tasti dal vivo e dei blocchi nuovi
        Scene() { for (int k = 0; k < numKinds; ++k) { weight[k] = 2; brush[k].defaults (k); } }
        int steps() const { return beats * divs; }
        const Block* find (int id) const { for (int i = 0; i < count; ++i) if (b[i].id == id) return b + i; return nullptr; }
        Block* find (int id) { return const_cast<Block*> (static_cast<const Scene*> (this)->find (id)); }
        void remove (int id) { for (int i = 0; i < count; ++i) if (b[i].id == id) { for (int j = i; j + 1 < count; ++j) b[j] = b[j + 1]; --count; return; } }
        void clean()
        {
            beats = (uint8) jlimit (1, 8, (int) beats); divs = (uint8) jlimit (1, 8, (int) divs);
            count = (uint8) jmin ((int) count, maxBlocks);
            for (auto& w : weight) w = (uint8) jmin (3, (int) w);
            for (int k = 1; k < numKinds; ++k) { brush[k].kind = (uint8) k; brush[k].clean(); }
            for (int i = 0; i < count; ++i)
            {
                b[i].clean();
                if (b[i].start >= steps() || b[i].len < 1) { remove (b[i].id); --i; continue; }
                b[i].len = (uint8) jmin ((int) b[i].len, steps() - b[i].start);
            }
        }
    };
    struct Bank
    {
        Scene s[numScenes];
        uint16 nextId = 1;
        uint8 solo = 0;                    // solo questo effetto (prova d'ascolto, non salvato)
        Block* add (int scene, const Block& nb)
        {
            auto& sc = s[scene];
            if (sc.count >= maxBlocks) return nullptr;
            auto& t = sc.b[sc.count++];
            t = nb; t.id = nextId;
            nextId = nextId >= 60000 ? (uint16) 1 : (uint16) (nextId + 1);
            return &t;
        }
        /** Mette il blocco id sopra agli altri della sua pista: quelli sotto si accorciano o spariscono. */
        void carve (int scene, int id)
        {
            auto& sc = s[scene];
            const auto* m = sc.find (id);
            if (m == nullptr) return;
            const Block me = *m;
            for (int i = 0; i < sc.count; ++i)
            {
                auto& q = sc.b[i];
                if (q.id == id || q.lane != me.lane || q.end() <= me.start || q.start >= me.end()) continue;
                if (q.start < me.start) q.len = (uint8) (me.start - q.start);
                else if (q.end() > me.end()) { const int e = q.end(); q.start = (uint8) me.end(); q.len = (uint8) (e - q.start); }
                else { sc.remove (q.id); --i; }
            }
        }
    };

    //============================================================================== caso ripetibile
    inline uint32 mixHash (uint32 a, uint32 b = 0, uint32 c = 0, uint32 d = 0)
    {
        uint32 h = 0x9e3779b9u;
        for (uint32 v : { a, b, c, d }) { h ^= v + 0x9e3779b9u + (h << 6) + (h >> 2); h ^= h >> 16; h *= 0x85ebca6bu; h ^= h >> 13; h *= 0xc2b2ae35u; h ^= h >> 16; }
        return h;
    }
    inline float hash01 (uint32 a, uint32 b = 0, uint32 c = 0, uint32 d = 0) { return (float) (mixHash (a, b, c, d) >> 8) / 16777216.0f; }

    //============================================================================== schemi pronti
    struct V { int i; float v; };
    struct FB { int lane, start, len, kind; std::vector<V> v; std::vector<int> gate; };
    struct Factory { String name, tip; int beats, divs; std::vector<FB> b; };
    inline const std::vector<Factory>& factories()
    {
        static const std::vector<Factory> f {
            { "Balbuzie", "Sillabe che inciampano, con un rullo alla fine.", 4, 4, {
                { 0, 3, 1, repeat, { { 0, t32 }, { 1, t32 } }, {} }, { 0, 6, 2, repeat, {}, {} }, { 0, 12, 4, repeat, { { 0, t16 }, { 1, t64 }, { 3, 4 } }, {} } } },
            { "Fine nastro", "Il nastro si ferma, riparte e si ferma di nuovo.", 4, 4, {
                { 0, 4, 2, tape, { { 1, t8 } }, {} }, { 0, 7, 1, tape, { { 0, 1 }, { 2, t16 } }, {} }, { 1, 11, 1, echo, { { 4, 45 } }, {} }, { 0, 12, 4, tape, { { 1, t4d }, { 3, 25 } }, {} } } },
            { "Singhiozzo", "La voce si apre e si chiude a singhiozzo.", 4, 4, {
                { 0, 0, 8, gate, { { 0, t16 }, { 1, 8 }, { 2, 55 } }, { 100, 0, 100, 100, 0, 100, 60, 0 } }, { 0, 10, 2, repeat, { { 0, t32 }, { 1, t32 } }, {} },
                { 0, 12, 4, gate, { { 0, t32 }, { 1, 4 }, { 2, 60 } }, { 100, 70, 40, 20 } } } },
            { "Macchina parlante", "Robot che cambia nota.", 4, 4, {
                { 0, 0, 6, robot, { { 0, 110 } }, {} }, { 0, 6, 2, robot, { { 0, 147 } }, {} }, { 0, 8, 4, robot, { { 0, 98 } }, {} }, { 0, 12, 4, robot, { { 0, 131 }, { 2, 70 } }, {} },
                { 1, 14, 2, crush, { { 0, 4 }, { 1, 5000 } }, {} } } },
            { "Vetro rotto", "Pezzi di voce sparsi e sgranati.", 4, 4, {
                { 0, 2, 4, shuffle, { { 0, t32 }, { 1, t16 }, { 4, 30 } }, {} }, { 0, 8, 2, crush, { { 0, 3 }, { 1, 3500 } }, {} }, { 0, 11, 5, shuffle, { { 0, t32 }, { 1, t8 }, { 5, 40 } }, {} },
                { 1, 13, 3, ring, { { 0, 620 }, { cMix, 60 } }, {} } } },
            { "Eco nel pozzo", "Certe parole cadono in un'eco profonda.", 4, 4, {
                { 0, 2, 2, echo, { { 0, t8d }, { 4, 60 }, { cType, 1 }, { cFreq, 2600 } }, {} }, { 0, 8, 1, repeat, {}, {} }, { 1, 10, 2, echo, { { 0, t4 }, { 1, 260 }, { 4, 68 }, { cType, 1 }, { cFreq, 1800 } }, {} },
                { 0, 14, 2, reverse, { { 0, t8 }, { 3, 60 } }, {} } } },
            { "Tempo sospeso", "Le vocali restano ferme nell'aria.", 4, 4, {
                { 0, 3, 3, hold, {}, {} }, { 0, 8, 2, hold, { { 0, 35 } }, {} }, { 0, 12, 4, hold, { { 1, -5 }, { 2, 90 }, { 3, 25 } }, {} }, { 1, 14, 2, echo, { { 4, 55 }, { 5, 55 } }, {} } } },
            { "Rulli in salita", u8"Ripetizioni sempre pi\u00f9 fitte che salgono di tono.", 4, 4, {
                { 0, 4, 4, repeat, { { 0, t8 }, { 1, t32 }, { 4, 1 } }, {} }, { 0, 10, 6, repeat, { { 0, t8 }, { 1, t64 }, { 4, 1 } }, {} }, { 1, 12, 4, filter, { { 0, 2 }, { 1, 90 }, { 2, 1500 } }, {} } } },
            { "Disco graffiato", "Una mano sul giradischi.", 4, 4, {
                { 0, 2, 2, scratch, { { 0, t8 }, { 1, 150 } }, {} }, { 0, 6, 2, scratch, { { 0, t16 }, { 1, 170 }, { 3, 60 } }, {} }, { 0, 10, 1, repeat, { { 0, t32 }, { 1, t32 } }, {} },
                { 0, 12, 2, scratch, { { 0, t8t }, { 1, 190 }, { 2, 60 } }, {} }, { 0, 14, 2, tape, { { 1, t8 } }, {} } } },
            { "Al contrario", "Parole che tornano indietro.", 4, 4, {
                { 0, 2, 2, reverse, { { 0, t8 } }, {} }, { 0, 6, 4, reverse, { { 0, t8 }, { 1, 1 } }, {} }, { 0, 12, 4, reverse, { { 0, t4 }, { 3, 70 } }, {} } } },
            { "Telefono guasto", "Linea disturbata che va e viene.", 4, 4, {
                { 0, 5, 2, repeat, { { 0, t32 }, { 1, t32 } }, {} }, { 0, 9, 1, shuffle, {}, {} }, { 0, 14, 2, gate, { { 0, t32 }, { 1, 5 } }, { 100, 30, 0, 80, 0 } },
                { 1, 0, 12, crush, { { 0, 6 }, { 1, 8000 }, { 4, 25 } }, {} }, { 2, 0, 16, filter, { { 0, 1 }, { 1, 1500 }, { 2, 1500 }, { 3, 15 } }, {} } } },
            { "Voce a fette", "Tagli ritmici da ballare.", 4, 4, {
                { 0, 0, 16, gate, { { 0, t16 }, { 1, 16 }, { 2, 70 } }, { 100, 35, 0, 100, 0, 60, 100, 0, 100, 0, 45, 100, 0, 100, 60, 100 } }, { 1, 14, 2, repeat, { { 0, t32 }, { 1, t32 } }, {} } } },
            { "Gigante e folletto", "Voci grandi e piccole che si rispondono.", 4, 4, {
                { 0, 0, 4, pitch, { { 0, -7 } }, {} }, { 0, 5, 2, pitch, { { 0, 9 } }, {} }, { 0, 8, 3, pitch, { { 0, -10 } }, {} }, { 0, 12, 2, pitch, { { 0, 7 } }, {} }, { 0, 14, 2, pitch, { { 0, 0 }, { 1, -14 } }, {} } } },
            { "Frullatore", "Tutto insieme, senza respiro.", 4, 4, {
                { 0, 0, 2, repeat, { { 0, t32 }, { 1, t32 } }, {} }, { 0, 2, 2, reverse, { { 0, t8 } }, {} }, { 0, 4, 3, shuffle, { { 0, t32 }, { 1, t16 } }, {} }, { 0, 7, 1, tape, { { 1, t16 } }, {} }, { 0, 8, 2, scratch, { { 0, t16 } }, {} },
                { 0, 10, 2, hold, { { 1, 5 } }, {} }, { 0, 12, 4, repeat, { { 0, t16 }, { 1, t64 }, { 4, -1 } }, {} }, { 1, 2, 2, crush, {}, {} }, { 1, 8, 4, ring, { { 0, 340 }, { cMix, 55 } }, {} }, { 1, 14, 2, echo, {}, {} } } },
            { "Radio lontana", "Una trasmissione che non si sintonizza.", 4, 4, {
                { 0, 0, 16, dist, { { 0, 0 }, { 1, 20 }, { 2, -15 } }, {} }, { 1, 0, 8, filter, { { 0, 1 }, { 1, 500 }, { 2, 2600 }, { 3, 40 } }, {} }, { 1, 8, 8, filter, { { 0, 1 }, { 1, 2600 }, { 2, 700 }, { 3, 40 } }, {} },
                { 2, 6, 2, ring, { { 0, 900 }, { 4, 50 }, { cMix, 45 } }, {} }, { 2, 13, 3, ring, { { 0, 180 }, { 4, -60 }, { cMix, 55 } }, {} } } },
            { "Appena mosso", "Pochi tocchi leggeri: si capisce ogni parola.", 4, 4, {
                { 0, 7, 1, repeat, { { 0, t32 }, { 1, t32 } }, {} }, { 0, 14, 2, reverse, { { 0, t16 }, { cMix, 80 } }, {} }, { 1, 11, 1, echo, { { 4, 35 }, { 5, 45 } }, {} } } } };
        return f;
    }
    inline void loadFactory (Bank& bank, int scene, int index)
    {
        const auto& f = factories()[(size_t) index];
        auto& s = bank.s[scene];
        s = Scene();
        s.beats = (uint8) f.beats; s.divs = (uint8) f.divs; s.origin = (int16) index;
        for (auto& q : f.b)
        {
            Block n; n.defaults (q.kind);
            n.start = (uint8) q.start; n.len = (uint8) q.len; n.lane = (uint8) q.lane;
            for (auto& x : q.v) n.v[x.i] = x.v;
            for (size_t i = 0; i < q.gate.size(); ++i) n.gate[i] = (uint8) q.gate[i];
            n.clean();
            bank.add (scene, n);
        }
    }

    /** Suono a caso ma sensato per un effetto. */
    inline void randomSound (Block& b, Random& r)
    {
        const int k = b.kind;
        b.defaults (k);
        auto pick = [&r] (std::initializer_list<int> l) { return (float) *(l.begin() + r.nextInt ((int) l.size())); };
        auto range = [&r] (float a, float c) { return a + (c - a) * r.nextFloat(); };
        switch (k)
        {
            case repeat:  b.v[0] = pick ({ t8, t16, t16, t32, t16t, t8t }); b.v[1] = r.nextFloat() < 0.4f ? pick ({ t32, t64, t32t }) : b.v[0]; b.v[3] = r.nextFloat() < 0.4f ? range (0, 15) : 0.0f; b.v[4] = r.nextFloat() < 0.3f ? pick ({ -2, -1, 1, 2 }) : 0.0f; break;
            case tape:    b.v[0] = pick ({ 0, 0, 0, 1, 2 }); b.v[1] = pick ({ t4, t8, t8d }); b.v[2] = pick ({ t8, t16 }); b.v[3] = range (-30, 60); break;
            case reverse: b.v[0] = pick ({ t4, t8, t8, t16 }); b.v[1] = pick ({ 0, 0, 1 }); b.v[3] = r.nextFloat() < 0.4f ? range (30, 90) : 0.0f; break;
            case shuffle: b.v[0] = pick ({ t32, t16 }); b.v[1] = pick ({ t16, t8 }); b.v[4] = range (0, 40); b.v[5] = range (0, 50); break;
            case hold:    b.v[0] = pick ({ 0, 0, 25, 50 }); b.v[1] = pick ({ 0, 0, -5, 7, -12 }); b.v[2] = range (40, 110); b.v[3] = range (0, 30); break;
            case pitch:   b.v[0] = pick ({ -12, -7, -5, 4, 7, 12 }); b.v[1] = r.nextFloat() < 0.3f ? pick ({ -12, 12, -5 }) : 0.0f; break;
            case robot:   b.v[0] = pick ({ 82, 98, 110, 131, 147, 165, 220 }); b.v[2] = range (20, 80); break;
            case ring:    b.v[0] = 80.0f * std::pow (15.0f, r.nextFloat()); b.v[3] = range (0, 120); b.v[4] = range (-60, 60); b.v[cMix] = range (45, 100); break;
            case scratch: b.v[0] = pick ({ t8, t16, t8t }); b.v[1] = range (60, 200); b.v[2] = range (0, 70); b.v[3] = r.nextFloat() < 0.4f ? 70.0f : 0.0f; break;
            case gate:    b.v[0] = pick ({ t16, t32, t16t }); b.v[1] = pick ({ 3, 4, 8 }); b.v[2] = range (40, 80); for (int i = 1; i < 16; ++i) b.gate[i] = (uint8) pick ({ 100, 100, 60, 30, 0 }); break;
            case crush:   b.v[0] = range (2.5f, 7); b.v[1] = 1500.0f * std::pow (7.0f, r.nextFloat()); b.v[4] = r.nextFloat() < 0.3f ? range (20, 70) : 0.0f; break;
            case dist:    b.v[0] = pick ({ 0, 1, 2, 3 }); b.v[1] = range (10, 32); b.v[2] = range (-40, 40); break;
            case filter:  b.v[0] = pick ({ 0, 1, 2 }); b.v[1] = 250.0f * std::pow (20.0f, r.nextFloat()); b.v[2] = 250.0f * std::pow (20.0f, r.nextFloat()); b.v[3] = range (10, 60); break;
            case echo:    b.v[0] = pick ({ t8, t8d, t4, t16d }); b.v[4] = range (35, 65); b.v[cType] = 1; b.v[cFreq] = range (1800, 6000); break;
            default: break;
        }
        b.clean();
    }
    inline int randomKind (const Scene& s, Random& r)
    {
        int sum = 0;
        for (int k = 1; k < chance; ++k) sum += s.weight[k];
        if (sum == 0) return repeat;
        int x = r.nextInt (sum);
        for (int k = 1; k < chance; ++k) if ((x -= s.weight[k]) < 0) return k;
        return repeat;
    }
    /** Schema nuovo dal seme: frase di meta' giro ripetuta con una variazione, chiusura marcata. */
    inline void generate (Bank& bank, int scene, int seed)
    {
        auto& s = bank.s[scene];
        Random r ((int64) seed * 7919 + s.beats * 131 + s.divs);
        s.count = 0; s.origin = 100;
        const int n = s.steps(), half = n >= 8 && n % 2 == 0 ? n / 2 : n;
        struct Q { int st, len; Block b; };
        std::vector<Q> phrase;
        int pos = r.nextInt (jmax (1, half / 4 + 1)), last = 0;
        while (pos < half)
        {
            const int len = jmin (half - pos, 1 + r.nextInt (jmax (1, jmin (4, half / 2))));
            if (r.nextFloat() < 0.30f && ! phrase.empty()) { pos += jmax (1, len / 2); continue; }   // respiro
            Q q; q.st = pos; q.len = len;
            int k = randomKind (s, r);
            for (int t = 0; k == last && t < 6; ++t) k = randomKind (s, r);
            last = k;
            q.b.kind = (uint8) k; randomSound (q.b, r);
            phrase.push_back (q);
            pos += len;
        }
        auto put = [&] (Block b, int lane, int st, int len) { b.lane = (uint8) lane; b.start = (uint8) st; b.len = (uint8) jmin (len, n - st); if (st < n) bank.add (scene, b); };
        for (int rep = 0; rep < n / half; ++rep)
            for (auto q : phrase)
            {
                if (rep > 0 && r.nextFloat() < 0.4f) { q.b.kind = (uint8) randomKind (s, r); randomSound (q.b, r); }
                put (q.b, 0, q.st + rep * half, q.len);
            }
        if (r.nextFloat() < 0.7f) { Block e; e.kind = (uint8) (r.nextBool() ? echo : filter); randomSound (e, r); const int l = jmax (1, n / 8); put (e, 1, n - l, l); }
    }
    /** Cambia poco: circa un blocco su quattro (almeno uno). */
    inline void mutate (Bank& bank, int scene, Random& r)
    {
        auto& s = bank.s[scene];
        s.origin = -1;
        const int n = jmax (1, (s.count + 2) / 4);
        for (int i = 0; i < n && s.count > 0; ++i)
        {
            auto& b = s.b[r.nextInt (s.count)];
            const float x = r.nextFloat();
            if (x < 0.45f) randomSound (b, r);
            else if (x < 0.75f) { b.kind = (uint8) randomKind (s, r); randomSound (b, r); }
            else
            {
                b.start = (uint8) jlimit (0, s.steps() - b.len, b.start + (r.nextBool() ? 1 : -1));
                const int id = b.id;
                bank.carve (scene, id);
            }
        }
    }

    //============================================================================== lettura a velocita' variabile
    /** Filtri di lettura (sinc finestrato): sopra velocita' 1 la banda si stringe, niente frequenze ripiegate. */
    struct Kernels
    {
        static constexpr int phases = 128, levels = 5;
        int half[levels] { 8, 12, 16, 23, 32 };
        std::vector<float> t[levels];
        Kernels()
        {
            const double cut[levels] = { 0.94, 0.68, 0.48, 0.34, 0.24 };
            for (int l = 0; l < levels; ++l)
            {
                const int h = half[l], n = 2 * h;
                t[l].resize ((size_t) (n * (phases + 1)));
                for (int p = 0; p <= phases; ++p)
                {
                    double sum = 0; std::vector<double> w ((size_t) n);
                    for (int i = 0; i < n; ++i)
                    {
                        const double x = (double) (i - h + 1) - (double) p / phases, a = MathConstants<double>::pi * x * cut[l], u = x / h;
                        const double win = std::abs (u) >= 1.0 ? 0.0 : 0.42 + 0.5 * std::cos (MathConstants<double>::pi * u) + 0.08 * std::cos (2.0 * MathConstants<double>::pi * u);
                        w[(size_t) i] = (std::abs (a) < 1.0e-9 ? 1.0 : std::sin (a) / a) * win; sum += w[(size_t) i];
                    }
                    for (int i = 0; i < n; ++i) t[l][(size_t) (p * n + i)] = (float) (w[(size_t) i] / sum);
                }
            }
        }
        static const Kernels& get() { static const Kernels k; return k; }
    };

    struct Ring
    {
        std::vector<float> d[2];
        int64 mask = 0;
        const Kernels* k = nullptr;
        void prepare (double seconds, double sr)
        {
            const auto n = (size_t) nextPowerOfTwo ((int) (seconds * sr));
            for (auto& c : d) c.assign (n, 0.0f);
            mask = (int64) n - 1;
            k = &Kernels::get();
        }
        int64 size() const { return mask + 1; }
        void put (int64 n, float l, float r) { d[0][(size_t) (n & mask)] = l; d[1][(size_t) (n & mask)] = r; }
        float mono (int64 n) const { return d[0][(size_t) (n & mask)] + d[1][(size_t) (n & mask)]; }
        void level (int lv, int64 ip, float fr, float& l, float& r) const
        {
            const int h = k->half[lv], n = 2 * h;
            const float x = fr * (float) Kernels::phases; const int p = jmin (Kernels::phases - 1, (int) x); const float a = x - (float) p;
            const float* w0 = k->t[lv].data() + p * n; const float* w1 = w0 + n;
            l = r = 0.0f;
            const int64 b = ip - h + 1;
            for (int i = 0; i < n; ++i)
            {
                const float w = w0[i] + a * (w1[i] - w0[i]);
                const auto q = (size_t) ((b + i) & mask);
                l += w * d[0][q]; r += w * d[1][q];
            }
        }
        /** Legge alla posizione pos (ultimo campione scritto: now). */
        void read (double pos, double speed, int64 now, float& l, float& r) const
        {
            auto ip = (int64) std::floor (pos);
            const float fr = (float) (pos - (double) ip);
            if (fr == 0.0f && speed == 1.0)
            {
                ip = jlimit (now - mask + 64, now, ip);
                l = d[0][(size_t) (ip & mask)]; r = d[1][(size_t) (ip & mask)];
                return;
            }
            const double a = std::abs (speed);
            const float lv = a <= 1.001 ? 0.0f : jmin (4.0f, 2.0f * std::log2 ((float) a));
            const int i0 = jmin (3, (int) lv); const float f = lv - (float) i0;
            ip = jlimit (now - mask + 64, now - k->half[lv > 0.0f ? i0 + 1 : 0], ip);
            level (i0, ip, fr, l, r);
            if (f > 0.001f) { float l2, r2; level (i0 + 1, ip, fr, l2, r2); l += f * (l2 - l); r += f * (r2 - r); }
        }
    };

    struct Svf   // filtro a variabili di stato, stabile anche mentre si muove
    {
        float a1 = 0, a2 = 0, a3 = 0, kq = 1, s[2][2] {};
        void set (float fc, float q, double sr)
        {
            const float g = (float) std::tan (MathConstants<double>::pi * jlimit (10.0, sr * 0.45, (double) fc) / sr);
            kq = 1.0f / jmax (0.3f, q); a1 = 1.0f / (1.0f + g * (g + kq)); a2 = g * a1; a3 = g * a2;
        }
        void run (float x, int c, float& lo, float& bd, float& hi)
        {
            auto& z = s[c];
            const float v3 = x - z[1], v1 = a1 * z[0] + a2 * v3, v2 = z[1] + a2 * z[0] + a3 * v3;
            z[0] = 2.0f * v1 - z[0]; z[1] = 2.0f * v2 - z[1];
            lo = v2; bd = v1 * kq; hi = x - v1 * kq - v2;
        }
    };

    inline float smooth01 (float x) { x = jlimit (0.0f, 1.0f, x); return x * x * (3.0f - 2.0f * x); }

    //============================================================================== motore
    struct Settings
    {
        bool play = true, loop = true, wait = true;
        int scene = 0, pad = 0, launch = 1, mode = 0, seed = 1;
        double bpm = 120.0, ppq = -1.0;       // ppq < 0: nessuna posizione dall'host
        float swing = 0, amount = 1, vary = 0, mix = 1, smoothMs = 6;
        int restart = 0;                      // cambia valore = ricomincia dall'inizio
    };

    class Engine
    {
    public:
        static constexpr int columns = 256;
        // per l'interfaccia
        std::atomic<float> uiPos { 0 }, uiRate { 0 };
        std::atomic<int> uiScene { 0 }, uiPad { 0 };
        std::atomic<bool> uiWaiting { false };
        std::atomic<int> uiPlaying[numLanes + 1] {};     // id del blocco che suona su ogni pista (tasti: effetto)
        std::atomic<float> waveIn[columns] {}, waveOut[columns] {};

        void prepare (double rate)
        {
            sr = rate;
            for (auto& l : lanes) { l = Lane(); l.ring.prepare (5.0, sr); }
            eco = Echo(); eco.ring.prepare (4.2, sr);
            hop = jmax (1, (int) std::round (sr * 0.005));
            energy.assign (1024, 0.0f);
            n = 0; det = Detector(); det.set (sr);
            pos = 0; nextAt = 0; k = -1; loopBase = 0; ran = false; stopped = false; restartSeen = -1; padNow = padWant = padCount = 0; padArmed = false; sceneNow = -1; sylIdx = -1; lastBeat = -1;
            mixNow = -1; col = -1; colIn = colOut = 0; eAcc = 0; eCount = 0; eIdx = 0;
            for (auto& w : waveIn) w = 0.0f;
            for (auto& w : waveOut) w = 0.0f;
            for (auto& p : uiPlaying) p = 0;
            mixK = 1.0f - (float) std::exp (-1.0 / (0.006 * sr));
            tickK = 1.0f - (float) std::exp (-16.0 / (0.018 * sr));
            gainK = 1.0f - (float) std::exp (-1.0 / (0.004 * sr));
            gateK = 1.0f - (float) std::exp (-1.0 / (0.0007 * sr));
            envA = 1.0f - (float) std::exp (-1.0 / (0.0015 * sr)); envR = (float) std::exp (-1.0 / (0.07 * sr));
            dcK = (float) std::exp (-MathConstants<double>::twoPi * 18.0 / sr);
            echoK = 1.0f - (float) std::exp (-1.0 / (0.02 * sr));
            echoHp = 1.0f - (float) std::exp (-MathConstants<double>::twoPi * 90.0 / sr);
            echoLp = 1.0f - (float) std::exp (-MathConstants<double>::twoPi * 6500.0 / sr);
        }

        void process (float* L, float* R, int num, const Settings& st, const Bank& b, bool changed)
        {
            set = st; bank = &b;
            inc = set.bpm / 60.0 / sr; spb = 1.0 / inc;
            fadeSamples = jmax (32.0f, set.smoothMs * 0.001f * (float) sr);
            if (sceneNow < 0) { sceneNow = jlimit (0, numScenes - 1, set.scene); changed = true; }
            if (restartSeen != set.restart) { if (restartSeen >= 0) restartNow(); restartSeen = set.restart; }
            if (set.ppq >= 0.0 && set.play && std::abs (set.ppq - pos) > 3.0 * inc) { pos = set.ppq; relocate(); changed = true; }
            if (set.play != ran)
            {
                ran = set.play;
                if (ran) { if (set.ppq < 0.0) restartNow(); }
                else for (int l = 0; l < numLanes; ++l) { release (l); lanes[l].armed = 0; }
            }
            if (changed) reconcile();
            if (set.pad != padWant) { padWant = set.pad; if (padWant == 0 || set.launch == 0 || ! set.play || stopped) applyPad(); }
            if (set.scene != sceneNow && (set.launch == 0 || ! set.play || stopped)) switchScene();

            for (int i = 0; i < num; ++i)
            {
                const float rawL = L[i], rawR = R != nullptr ? R[i] : rawL;
                const float xl = std::isfinite (rawL) ? rawL : 0.0f, xr = std::isfinite (rawR) ? rawR : 0.0f;
                detect (0.5f * (xl + xr));
                if (padArmed && det.on) startPad ((int) (0.004 * sr));
                if (ran && ! stopped) clock();
                else if (ran && set.mode == 1 && det.phrase) { restartNow(); clock(); }   // giro singolo: la frase dopo lo fa ripartire
                const bool tick = (n & 15) == 0;
                float l = xl, r = xr;
                bool any = false;
                for (int a = 0; a <= numLanes; ++a)
                {
                    auto& ln = lanes[a];
                    ln.ring.put (n, l, r);
                    if (ln.busy == 0 && ! ln.req.on) continue;
                    if (ln.req.on) serve (a);
                    any = laneRun (a, tick, l, r) || any;
                }
                float el = 0, er = 0;
                if (eco.alive) { eco.run (*this, el, er); any = true; }
                if (mixNow < 0) mixNow = mixTo = set.mix;
                mixTo += (set.mix - mixTo) * mixK; mixNow += (mixTo - mixNow) * mixK; if (std::abs (set.mix - mixNow) + std::abs (set.mix - mixTo) < 1.0e-5f) mixNow = mixTo = set.mix;
                float ol = xl, orr = xr;
                if (any)
                {
                    ol = l + el; orr = r + er;
                    if (mixNow != 1.0f) { ol = xl + mixNow * (ol - xl); orr = xr + mixNow * (orr - xr); }
                    if (! std::isfinite (ol) || ! std::isfinite (orr)) { ol = xl; orr = xr; panic(); }
                    L[i] = ol;
                    if (R != nullptr) R[i] = orr;
                }
                else if (! std::isfinite (rawL) || ! std::isfinite (rawR)) { L[i] = xl; if (R != nullptr) R[i] = xr; }
                wave (jmax (std::abs (xl), std::abs (xr)), jmax (std::abs (ol), std::abs (orr)));
                ++n;
            }
            publish();
        }
        /** Posizione del blocco nella classifica di "Quanto" (0..1): sotto il valore scelto suona. */
        static float rank (const Block& b, int seed) { return hash01 ((uint32) seed, 900u + b.start * 8u + b.lane) * 0.999f; }

    private:
        // ------------------------------------------------------------ testine: ogni salto e' una giunta sfumata
        struct Head { double pos = 0, speed = 1; float g = 1; };
        struct Fx
        {
            bool on = false;
            int kind = 0, scene = 0, id = 0, shift = 0;  // id = 0: suono del tasto (brush)
            float s = 0, ds = 0;                         // dissolvenza lineare 0..1
            float v[numVals] {};
            uint8 gate[16] {};
            int64 t = 0, capture = 0;
            double len = 1;
            uint32 rnd = 0, draws = 0;
            Head cur, old;
            int fade = 1, fadeLen = 1;
            // stato dei singoli effetti
            double seg = 0, segLen = 1, ph = 0, src = 0, period = 1;
            int count = 0, stage = 0, colType = 0;
            bool dir = false;
            float env = 0, fol = 0, h[2] {}, lp[2] {}, hp[2] {}, hx[2] {}, g = 1, c1 = 0, c2 = 0, fcAmt = 0, fcTo = 0;
            double ax[2] {};
            float vol = 1, ga[3] { 1, 1, 1 }, gb[3] { 1, 1, 1 };   // volume sinistro, destro e mix: due passaggi morbidi
            Svf f1, f2, fc;
        };
        struct Req { bool on = false; int id = 0, kind = 0, scene = 0, shift = 0, pre = 0; double len = 0; uint32 rnd = 0; };
        struct Lane
        {
            Ring ring;
            Fx fx[4];
            int busy = 0, cur = -1, owner = 0;           // owner: blocco della griglia che comanda la pista
            int64 endK = 0, endN = 0;                    // fine: passo assoluto (griglia) o campione (sillabe)
            bool byTime = false;
            int armed = 0; int64 armedEnd = 0;           // blocco che aspetta la voce
            int skipId = 0;
            Req req;
        };

        struct Detector
        {
            float fast = 0, slow = 0, peak = 0.02f, aF = 0, rF = 0, kS = 0, dP = 0;
            int off = 0, offMax = 1, phraseGap = 1, sinceSyl = 1 << 28, sylGap = 1;
            int64 silent = 1 << 28;
            bool on = false, onset = false, phrase = false, syl = false;
            void set (double sr)
            {
                aF = 1.0f - (float) std::exp (-1.0 / (0.0006 * sr)); rF = (float) std::exp (-1.0 / (0.025 * sr));
                kS = 1.0f - (float) std::exp (-1.0 / (0.09 * sr)); dP = (float) std::exp (-1.0 / (8.0 * sr));
                offMax = (int) (0.09 * sr); phraseGap = (int) (0.30 * sr); sylGap = (int) (0.12 * sr);
            }
        } det;
        void detect (float m)
        {
            auto& d = det;
            const float a = std::abs (m);
            d.fast = a > d.fast ? d.fast + d.aF * (a - d.fast) : d.fast * d.rF;
            d.slow += d.kS * (d.fast - d.slow);
            d.peak = jmax (0.012f, d.fast, d.peak * d.dP);
            const float thr = jmax (0.0016f, d.peak * 0.04f);
            d.onset = d.phrase = d.syl = false;
            if (d.fast > thr)
            {
                d.off = 0;
                if (! d.on) { d.on = d.onset = true; d.phrase = d.silent > d.phraseGap; }
                d.silent = 0;
            }
            else
            {
                if (d.on && d.fast < thr * 0.7f && ++d.off > d.offMax) d.on = false;
                if (! d.on) ++d.silent;
            }
            if (d.sinceSyl < (1 << 28)) ++d.sinceSyl;
            if (d.on && d.sinceSyl > d.sylGap && (d.onset || (d.fast > thr * 2.0f && d.fast > d.slow * 1.75f))) { d.syl = true; d.sinceSyl = 0; }
            eAcc += m * m;
            if (++eCount >= hop) { energy[(size_t) (eIdx++ & 1023)] = eAcc / (float) hop; eAcc = 0; eCount = 0; }
        }
        /** Energia media attorno al campione q (finestre di 5 ms). */
        float energyAt (int64 q) const { const int64 i = q / hop; return i < 0 || i >= eIdx || eIdx - i > 1000 ? 0.0f : energy[(size_t) (i & 1023)]; }

        // ------------------------------------------------------------ orologio
        const Scene& scene() const { return bank->s[sceneNow]; }
        double stepBeats() const { return 1.0 / scene().divs; }
        double startOf (int64 q) const { return stepBeats() * ((double) q + ((q & 1) != 0 && scene().divs % 2 == 0 ? (double) set.swing / 3.0 : 0.0)); }
        void relocate()   // passo che contiene pos
        {
            k = (int64) std::floor (pos / stepBeats() + 1.0e-9);
            if (startOf (k) > pos + 1.0e-9) --k;
            nextAt = startOf (k + 1);
            lastBeat = (int64) std::floor (pos + 1.0e-9);
        }
        void restartNow()
        {
            pos = 0; k = -1; nextAt = 0; lastBeat = -1; loopBase = 0; stopped = false; sylIdx = -1;
            for (int l = 0; l < numLanes; ++l) { auto& q = lanes[l]; q.armed = 0; q.skipId = 0; q.endK = 0; }
        }
        void clock()
        {
            if (set.mode == 1 && det.phrase)
            {
                const auto lp = loopNo() + 1;   // le variazioni continuano da una frase all'altra
                restartNow(); loopBase = lp;
            }
            if (pos >= nextAt)
            {
                ++k;
                const auto beat = (int64) std::floor (pos + 1.0e-6);
                const bool newBeat = beat != lastBeat, newBar = newBeat && beat % 4 == 0;
                lastBeat = beat;
                const bool go = set.launch <= 1 || (set.launch == 2 && newBeat) || (set.launch == 3 && newBar);
                if (go && set.scene != sceneNow) switchScene();
                if (go && padWant != padNow) applyPad();
                if (! set.loop && k >= scene().steps())
                {
                    stopped = true;
                    for (int l = 0; l < numLanes; ++l) { release (l); lanes[l].armed = 0; }
                    return;
                }
                nextAt = startOf (k + 1);
                onStep();
            }
            if (det.onset || det.syl) onVoice();
            for (int l = 0; l < numLanes; ++l) if (lanes[l].cur >= 0 && lanes[l].byTime && n >= lanes[l].endN) release (l);
            pos += inc;
        }
        int step() const { return k < 0 ? 0 : (int) (k % scene().steps()); }
        int64 loopNo() const { return loopBase + (k < 0 ? 0 : k / scene().steps()); }

        void onStep()
        {
            const int s = step();
            const auto& sc = scene();
            for (int l = 0; l < numLanes; ++l)
            {
                auto& ln = lanes[l];
                if (ln.armed != 0 && k >= ln.armedEnd) ln.armed = 0;
                if (set.mode == 2) continue;
                const Block* b = nullptr;
                for (int i = 0; i < sc.count; ++i) if (sc.b[i].lane == l && sc.b[i].start == s) { b = sc.b + i; break; }
                if (b != nullptr) { ln.skipId = 0; begin (l, *b, k + b->len); }
                else if (ln.cur >= 0 && ! ln.byTime && k >= ln.endK) release (l);
            }
        }
        /** La voce arriva: partono i blocchi che la aspettavano; a sillabe, il prossimo gruppo di blocchi. */
        void onVoice()
        {
            const auto& sc = scene();
            const int pre = (int) (0.004 * sr);   // la presa comincia un attimo prima: l'attacco c'e' tutto
            if (set.mode != 2)
            {
                if (! det.onset) return;
                for (int l = 0; l < numLanes; ++l)
                    if (lanes[l].armed != 0)
                    {
                        const auto* b = sc.find (lanes[l].armed);
                        const auto e = lanes[l].armedEnd;
                        lanes[l].armed = 0;
                        if (b != nullptr) fire (l, *b, e, (startOf (e) - pos) * spb, pre);
                    }
                return;
            }
            if (! det.syl || sc.count == 0) return;
            int next = 1000, first = 1000;
            for (int i = 0; i < sc.count; ++i) { first = jmin (first, (int) sc.b[i].start); if (sc.b[i].start > sylIdx) next = jmin (next, (int) sc.b[i].start); }
            if (next == 1000) { next = first; ++loopBase; }
            sylIdx = next;
            for (int i = 0; i < sc.count; ++i)
                if (sc.b[i].start == next && passes (sc.b[i]))
                {
                    const double len = sc.b[i].len * stepBeats() * spb;
                    fire (sc.b[i].lane, sc.b[i], 0, len, pre);
                    auto& ln = lanes[sc.b[i].lane];
                    ln.byTime = true; ln.endN = n + (int64) len;
                }
        }
        bool passes (const Block& b) const
        {
            if (bank->solo != 0 && b.kind != bank->solo) return false;
            return set.amount >= 0.9999f || rank (b, set.seed) < set.amount;
        }
        void begin (int l, const Block& b, int64 endK)
        {
            auto& ln = lanes[l];
            ln.armed = 0;
            if (! passes (b)) { ln.skipId = b.id; if (ln.cur >= 0 || ln.req.on) release (l); return; }
            if (set.wait && ! det.on)
            {
                if (ln.cur >= 0 || ln.req.on) release (l);
                ln.armed = b.id; ln.armedEnd = endK;
                return;
            }
            fire (l, b, endK, (startOf (endK) - pos) * spb, 0);
        }
        int byWeight (float x01) const
        {
            const auto& sc = scene();
            int sum = 0; for (int q = 1; q < chance; ++q) sum += sc.weight[q];
            int x = (int) (x01 * (float) sum);
            for (int q = 1; q < chance && sum > 0; ++q) if ((x -= sc.weight[q]) < 0) return q;
            return repeat;
        }
        void fire (int l, const Block& b, int64 endK, double len, int pre)
        {
            auto& ln = lanes[l];
            const auto loop = (uint32) (set.vary > 0.0f || b.kind == chance ? loopNo() : 0);
            const uint32 rnd = mixHash ((uint32) set.seed, (uint32) b.start * 8u + b.lane, loop, 77u);
            int kind = b.kind, id = b.id, shift = 0;
            if (set.vary > 0.0f && loopNo() > 0 && hash01 (rnd, 1) < set.vary)
            {
                const float what = hash01 (rnd, 2);
                if (what < 0.25f) { ln.skipId = b.id; if (ln.cur >= 0 || ln.req.on) release (l); return; }
                if (what < 0.65f) { const auto& sc = scene(); const auto& o = sc.b[(int) (hash01 (rnd, 3) * (float) sc.count) % jmax (1, (int) sc.count)]; kind = o.kind; id = o.id; }
                else shift = what < 0.85f ? 3 : -3;
            }
            if (kind == chance) { kind = byWeight (hash01 (rnd, 4)); id = 0; }
            ln.endK = endK; ln.byTime = false; ln.owner = b.id;
            ln.req = { true, id, kind, sceneNow, shift, pre, jmax (64.0, len), rnd };
        }
        void serve (int l)
        {
            auto& ln = lanes[l];
            int slot = -1;
            for (int i = 0; i < 4; ++i) if (! ln.fx[i].on) { slot = i; break; }
            if (slot < 0) return;   // tutti ancora in dissolvenza: si aspetta qualche campione, mai un taglio
            const auto q = ln.req; ln.req.on = false;
            const float fl = jlimit (24.0f, fadeSamples, (float) q.len * 0.35f);
            for (auto& f : ln.fx) if (f.on && f.ds >= 0) f.ds = -jmax (0.05f, f.s) / fl;
            auto& f = ln.fx[slot];
            f = Fx();
            f.on = true; f.kind = q.kind; f.scene = q.scene; f.id = q.id; f.shift = q.shift; f.len = q.len; f.rnd = q.rnd;
            f.capture = n - q.pre; f.ds = 1.0f / fl;
            fetch (f, true);
            start (f);
            ln.cur = slot;
            recount (ln);
        }
        void release (int l)
        {
            auto& ln = lanes[l];
            ln.req.on = false; ln.cur = -1; ln.owner = 0;
            for (auto& f : ln.fx) if (f.on && f.ds >= 0) f.ds = -jmax (0.05f, f.s) / jlimit (24.0f, fadeSamples, (float) f.len * 0.35f);
        }
        static void recount (Lane& ln) { ln.busy = 0; for (auto& f : ln.fx) ln.busy += f.on ? 1 : 0; }
        void panic()
        {
            for (auto& l : lanes)
            {
                for (auto& f : l.fx) f.on = false;
                l.busy = 0; l.cur = -1; l.owner = 0; l.req.on = false;
                l.ring.put (n, 0.0f, 0.0f);
            }
            eco.kill();
        }

        /** Scena o blocchi cambiati mentre suona: ogni pista va dove dovrebbe essere adesso. */
        void reconcile()
        {
            if (! ran || stopped || k < 0) return;
            const auto& sc = scene();
            nextAt = startOf (k + 1);
            const int s = step();
            for (int l = 0; l < numLanes; ++l)
            {
                auto& ln = lanes[l];
                if (set.mode == 2) { if (ln.cur >= 0 && sc.find (ln.owner) == nullptr) release (l); continue; }
                const Block* b = nullptr;
                for (int i = 0; i < sc.count; ++i) if (sc.b[i].lane == l && s >= sc.b[i].start && s < sc.b[i].end()) { b = sc.b + i; break; }
                if (b == nullptr) { ln.armed = 0; if (ln.cur >= 0 || ln.req.on) release (l); continue; }
                const int64 e = k - s + b->end();
                const bool same = ln.owner == b->id && (ln.req.on || (ln.cur >= 0 && (ln.fx[ln.cur].kind == b->kind || ln.fx[ln.cur].id != b->id)));
                if (same) { if (! passes (*b)) release (l); else ln.endK = e; }
                else if (ln.armed == b->id) ln.armedEnd = e;
                else if (ln.skipId != b->id) begin (l, *b, e);
            }
        }
        void switchScene()
        {
            const auto lb = loopNo();
            sceneNow = jlimit (0, numScenes - 1, set.scene); sylIdx = -1;
            for (int l = 0; l < numLanes; ++l) { lanes[l].armed = 0; lanes[l].skipId = 0; }
            if (k >= 0) { relocate(); loopBase = lb - k / scene().steps(); }
            reconcile();
        }
        void applyPad()
        {
            padNow = padWant; padArmed = false;
            if (padNow <= 0) { release (numLanes); return; }
            if (set.wait && ! det.on) { release (numLanes); padArmed = true; return; }   // nel silenzio aspetta la prima sillaba: niente ripetizioni di niente
            startPad (0);
        }
        void startPad (int pre)
        {
            padArmed = false;
            const uint32 rnd = mixHash ((uint32) set.seed, (uint32) ++padCount, 5u);
            lanes[numLanes].req = { true, 0, padNow == chance ? byWeight (hash01 (rnd, 4)) : padNow, sceneNow, 0, pre, 2.0 * spb, rnd };
        }

        // ------------------------------------------------------------ comandi del blocco
        void fetch (Fx& f, bool jump)
        {
            const auto& sc = bank->s[f.scene];
            const Block* b = f.id == 0 ? &sc.brush[f.kind] : sc.find (f.id);
            if (b == nullptr || b->kind != f.kind) { if (! jump) return; b = &sc.brush[f.kind]; }
            for (int i = 0; i < numVals; ++i)
                f.v[i] = jump || isStepped (f.kind, i) || std::abs (b->v[i] - f.v[i]) < 1.0e-4f ? b->v[i] : f.v[i] + (b->v[i] - f.v[i]) * tickK;
            std::memcpy (f.gate, b->gate, sizeof (f.gate));
            if (f.shift != 0 && hasTime (f.kind)) { f.v[0] = shifted (b->v[0], f.shift); if (f.kind == repeat || f.kind == shuffle) f.v[1] = shifted (b->v[1], f.shift); }
        }
        static float shifted (float v, int s) { const int i = roundToInt (v); return (float) (i > t64t ? i : jlimit ((int) t4, (int) t64, i + s)); }
        static bool hasTime (int kd) { return kd == repeat || kd == reverse || kd == shuffle || kd == scratch || kd == gate || kd == echo; }
        static bool isStepped (int kind, int i)
        {
            if (i == cType || i >= cPan) return true;   // pan, volume e mix scorrono gia' campione per campione
            switch (kind)
            {
                case repeat: return i < 2;   case tape: return i < 3;  case reverse: return i < 2; case shuffle: return i < 3;
                case scratch: return i == 0; case gate: return i < 2;  case crush: return i == 5;  case dist: return i == 0;
                case filter: return i == 0;  case echo: return i == 0; default: return false;
            }
        }
        /** Durata in campioni di un tempo dell'elenco. */
        double span (float v) const { const auto& t = times()[(size_t) jlimit (0, 25, roundToInt (v))]; return jmax (32.0, t.ms > 0 ? t.ms * 0.001 * sr : t.beats * spb); }
        static float draw (Fx& f) { return hash01 (f.rnd, 100u + f.draws++); }

        static void jumpTo (Fx& f, double p, double speed, float g, double fade)
        {
            f.old = f.cur; f.cur = { p, speed, g }; f.fade = 0; f.fadeLen = jmax (8, (int) fade);
        }
        void heads (const Lane& ln, Fx& f, float& l, float& r) const
        {
            ln.ring.read (f.cur.pos, f.cur.speed, n, l, r);
            l *= f.cur.g; r *= f.cur.g;
            f.cur.pos += f.cur.speed;
            if (f.fade < f.fadeLen)
            {
                float a, b;
                ln.ring.read (f.old.pos, f.old.speed, n, a, b);
                f.old.pos += f.old.speed;
                const float w = smooth01 ((float) (f.fade + 1) / (float) (f.fadeLen + 1));
                l = l * w + a * f.old.g * (1.0f - w); r = r * w + b * f.old.g * (1.0f - w);
                ++f.fade;
            }
        }
        /** Scostamento da target dove la voce combacia meglio con quella letta in ref (giunte senza battimenti). */
        double align (const Lane& ln, double ref, double target, double range) const
        {
            const int dec = jmax (1, (int) (sr / 12000.0)), pts = jmin (150, (int) (0.011 * sr) / dec), w = (int) range;
            const auto r0 = (int64) ref, t0 = (int64) target;
            auto score = [&] (int d)
            {
                float c = 0, e = 1.0e-9f;
                for (int i = 0; i < pts; ++i) { const float a = ln.ring.mono (r0 - i * dec), b = ln.ring.mono (t0 + d - i * dec); c += a * b; e += b * b; }
                return c * std::abs (c) / e;
            };
            int best = 0; float bs = score (0) * 1.02f;
            for (int d = -w; d <= w; d += dec * 2) if (const float q = score (d); q > bs) { bs = q; best = d; }
            const int c = best;
            for (int d = jmax (-w, c - dec * 2 + 1); d < jmin (w, c + dec * 2); ++d) if (const float q = score (d); q > bs) { bs = q; best = d; }
            return (double) best;
        }

        // ------------------------------------------------------------ inizio di ogni effetto
        static constexpr double lag = 36.0;   // le testine a velocita' variabile stanno almeno 36 campioni indietro
        void start (Fx& f)
        {
            f.env = jmax (0.01f, det.fast);
            f.cur = { (double) n, 1.0, 1.0f };
            switch (f.kind)
            {
                case repeat:  f.seg = -1; f.segLen = span (f.v[0]); f.period = f.segLen; break;
                case tape:    f.cur.pos = (double) n - lag; f.stage = roundToInt (f.v[0]) & 1; break;
                case reverse: f.seg = -1; f.dir = f.v[1] < 0.5f; break;
                case shuffle: f.seg = -1; break;
                case hold:
                    f.src = (double) n - lag;
                    if (f.v[0] < 2.0f)
                    {
                        // vocale da tenere: il punto piu' forte degli ultimi 160 ms
                        float top = -1; int64 at = n;
                        for (int q = 1; q <= 32; ++q) if (const float e = energyAt (n - (int64) q * hop); e > top * 1.05f) { top = e; at = n - (int64) q * hop; }
                        f.src = (double) at - f.v[2] * 0.0005 * sr;
                    }
                    break;
                case ring: f.ph = 0.25; break;
                default: break;
            }
        }

        // ------------------------------------------------------------ una pista
        bool laneRun (int a, bool tick, float& l, float& r)
        {
            auto& ln = lanes[a];
            const float xl = l, xr = r;
            float sum = 0, ol = 0, orr = 0; bool ended = false;
            for (auto& f : ln.fx)
            {
                if (! f.on) continue;
                if (tick) fetch (f, false);
                if (tick || f.t == 0) coefs (f);
                f.s += f.ds;
                if (f.s >= 1.0f) { f.s = 1.0f; f.ds = jmin (0.0f, f.ds); }
                if (f.s <= 0.0f && f.ds < 0) { f.on = false; ended = true; continue; }
                const float w = smooth01 (f.s);
                float yl = xl, yr = xr;
                render (ln, f, xl, xr, yl, yr);
                colour (f, w, xl, xr, yl, yr);
                ol += w * yl; orr += w * yr; sum += w;
                ++f.t;
            }
            if (ended) recount (ln);
            if (sum <= 0) return false;
            const float dry = jmax (0.0f, 1.0f - sum), k1 = sum > 1.0f ? 1.0f / sum : 1.0f;
            l = dry * xl + k1 * ol; r = dry * xr + k1 * orr;
            return true;
        }
        void coefs (Fx& f)
        {
            f.vol = f.v[cVol] == 0.0f ? 1.0f : std::exp2 (f.v[cVol] * 0.16609640474f);
            if (f.v[cType] > 0.5f || f.fcAmt > 0) { const float q = f.v[cQ] * 0.01f; f.fc.set (f.v[cFreq], 0.707f + 6.0f * q * q, sr); }
            switch (f.kind)
            {
                case filter:
                {
                    const float u = jlimit (0.0f, 1.0f, (float) ((double) f.t / f.len)), q = f.v[3] * 0.01f;
                    const float fc = f.v[1] * std::pow (jmax (0.001f, f.v[2] / jmax (1.0f, f.v[1])), u);
                    f.f1.set (fc, 0.62f + 0.5f * q, sr); f.f2.set (fc, 0.9f + 7.0f * q * q, sr); f.g = 1.0f / (1.0f + 0.9f * q); break;
                }
                case crush:
                {
                    const float rate = jlimit (200.0f, (float) sr, f.v[1] * std::exp2 (f.v[2] * 0.03f * (norm (f.env) - 0.5f)));
                    f.period = sr / rate;
                    f.f1.set (jmin (rate * 0.42f, (float) sr * 0.44f), 0.707f, sr);
                    f.c1 = std::exp2 (1.0f - f.v[0]); f.c2 = f.v[3] * 0.01f; break;
                }
                case dist: f.c1 = std::pow (10.0f, f.v[1] * 0.05f) * 0.5f; f.c2 = 1.0f - (float) std::exp (-MathConstants<double>::twoPi * 1100.0 / sr); break;
                case ring: { const double ms = f.v[5]; f.c1 = 1.0f - (float) std::exp (-1.0 / (ms * 0.0003 * sr)); f.c2 = 1.0f - (float) std::exp (-1.0 / (ms * 0.001 * sr));
                             f.period = f.v[0] * std::exp2 (f.v[4] * 0.02f * norm (f.fol)) / sr; break; }
                default: break;
            }
        }
        static float norm (float env) { return jlimit (0.0f, 1.0f, (Decibels::gainToDecibels (env, -100.0f) + 46.0f) / 40.0f); }

        void render (Lane& ln, Fx& f, float xl, float xr, float& l, float& r)
        {
            const double t = (double) f.t, joint = jmin ((double) fadeSamples, 0.006 * sr);
            const float m = jmax (std::abs (xl), std::abs (xr));
            f.env = m > f.env ? f.env + (m - f.env) * envA : jmax (1.0e-6f, f.env * envR);
            switch (f.kind)
            {
                case repeat:
                {
                    // primo giro: voce dal vivo (e' la presa); poi le ripetizioni
                    if (++f.seg >= f.segLen)
                    {
                        f.seg -= f.segLen; ++f.count;
                        const double u = jmin (1.0, t / jmax (1.0, f.len * f.v[2] * 0.01)), d0 = span (f.v[0]), d1 = span (f.v[1]);
                        f.segLen = jmax (0.004 * sr, d0 * std::pow (d1 / d0, u));
                        if (n - f.capture > ln.ring.size() - (int64) (2.0 * d0) - 4096) f.capture = n - (int64) f.period;   // presa troppo vecchia
                        f.period = jmin (d0, (double) (n - f.capture));
                        const float g = std::pow (1.0f - f.v[3] * 0.01f, (float) f.count);
                        const double sp = std::abs (f.v[4]) < 0.01f ? 1.0 : jlimit (0.25, 4.0, std::pow (2.0, (double) f.v[4] * f.count / 12.0));
                        jumpTo (f, (double) f.capture, sp, g, jmin (joint, f.segLen * 0.3));
                    }
                    else if (f.count > 0 && f.fade >= f.fadeLen && (f.cur.speed > 1.0 || f.segLen > f.period * 1.02))
                    {
                        // il pezzo finisce prima della ripetizione: riparte da capo
                        const double fd = jmin (joint, f.period * 0.2);
                        if (f.cur.pos + fd * f.cur.speed >= (double) f.capture + f.period) jumpTo (f, (double) f.capture, f.cur.speed, f.cur.g, fd);
                    }
                    heads (ln, f, l, r);
                    dcBlock (f, l, r);   // un pezzetto ripetuto ha quasi sempre una sua continua
                    break;
                }
                case tape:
                {
                    const int mode = roundToInt (f.v[0]);
                    const double down = jmin (span (f.v[1]), 3.6 * sr), up = jmin (span (f.v[2]), 3.6 * sr), T = f.stage == 0 ? down : up;
                    const double c = std::exp2 (-f.v[3] * 0.015), u = jmin (1.0, f.ph / T);
                    double sp = f.stage == 0 ? std::pow (1.0 - u, c) : std::pow (u, c);
                    f.ph += 1.0;
                    if (f.ph >= T && mode >= 2) { f.stage ^= 1; f.ph = 0; if (f.stage == 1) f.cur.pos = (double) n - lag; }   // qui il nastro e' fermo e muto
                    const double oldest = (double) (n - ln.ring.size()) + 8192.0;
                    if (f.cur.pos < oldest) f.cur.pos = oldest;
                    if (sp == 1.0) sp = 0.999999;
                    f.cur.speed = sp;
                    const float a = smooth01 ((float) sp / 0.14f);   // quasi fermo: si spegne invece di restare su un valore fisso
                    heads (ln, f, l, r);
                    l *= a; r *= a;
                    break;
                }
                case reverse:
                {
                    const double sp = jlimit (0.5, 2.0, f.v[2] * 0.01);
                    const bool pp = f.v[1] > 0.5f;
                    if (f.seg < 0 || ++f.seg >= f.segLen)
                    {
                        const bool first = f.seg < 0;
                        f.seg = first ? 0.0 : f.seg - f.segLen;
                        f.segLen = jmin (span (f.v[0]), 1.4 * sr);
                        const double fd = jmin (joint, f.segLen * 0.25);
                        if (! pp) jumpTo (f, (double) n - lag, -sp, 1.0f, first ? 1.0 : fd);
                        else if (first) f.dir = false;                                     // avanti: la voce dal vivo
                        else
                        {
                            f.dir = ! f.dir;
                            if (f.dir && (f.count++ == 0 || (double) n - f.src > 2.5 * sr)) f.src = (double) n - lag;
                            jumpTo (f, f.dir ? f.src : f.src - f.segLen * sp, f.dir ? -sp : sp, 1.0f, fd);
                        }
                    }
                    const float up = (float) (f.seg / f.segLen), c = f.v[3] * 0.01f;
                    heads (ln, f, l, r);
                    if (c > 0.001f && (! pp || f.dir))
                    {
                        const float tail = smooth01 ((float) ((f.segLen - f.seg) / jmin (joint * 1.5, f.segLen * 0.3)));   // il pezzo dopo riparte piano: niente gradino
                        const float g = 1.0f - c + c * up * up * tail * 1.35f;
                        l *= g; r *= g;
                    }
                    break;
                }
                case shuffle:
                {
                    if (f.seg < 0 || ++f.seg >= f.segLen)
                    {
                        const bool first = f.seg < 0;
                        f.seg = first ? 0.0 : f.seg - f.segLen;
                        const double a = span (f.v[0]), b = jmax (a, span (f.v[1]));
                        const bool again = ! first && draw (f) < f.v[4] * 0.01f;
                        if (! again)
                        {
                            const int steps = (int) std::floor (std::log2 (b / a) + 0.01);
                            f.segLen = a * std::exp2 ((double) (int) (draw (f) * (float) (steps + 1) * 0.999f));
                            const int slots = jmax (1, (int) (jmin (span (f.v[2]), 3.0 * sr) / f.segLen + 0.01));
                            double from = (double) n;
                            if (draw (f) < f.v[3] * 0.01f)
                                for (int q = 0; q < 4; ++q)   // meglio un pezzo dove c'e' voce
                                {
                                    from = (double) n - f.segLen * (double) (1 + (int) (draw (f) * (float) slots * 0.999f));
                                    if (energyAt ((int64) (from + f.segLen * 0.35)) > 4.0e-6f) break;
                                }
                            f.dir = draw (f) < f.v[5] * 0.01f;
                            f.src = std::floor (from);
                            if (f.dir && f.src >= (double) n) f.src = (double) n - std::floor (f.segLen);
                        }
                        const double fd = jmin (joint, f.segLen * 0.25);
                        jumpTo (f, f.dir ? jmin ((double) n - lag, f.src + f.segLen) : f.src, f.dir ? -1.0 : 1.0, 1.0f, first ? 1.0 : fd);
                    }
                    heads (ln, f, l, r);
                    break;
                }
                case hold: case pitch: case robot: grains (ln, f, l, r); if (f.kind == hold) dcBlock (f, l, r); break;
                case ring:
                {
                    f.fol += (m - f.fol) * (m > f.fol ? f.c1 : f.c2);
                    f.ph += f.period; if (f.ph >= 1.0) f.ph -= 1.0;
                    const float cl = osc (f.ph), cr = f.v[3] < 0.5f ? cl : osc (f.ph + f.v[3] / 360.0), d = f.v[1] * 0.01f, p = f.v[2] * 0.004f * f.fol;
                    l = xl * (1.0f - d + d * cl * 1.3f) + cl * p; r = xr * (1.0f - d + d * cr * 1.3f) + cr * p;
                    break;
                }
                case scratch:
                {
                    const double P = span (f.v[0]);
                    f.ph += 1.0 / P; if (f.ph >= 1.0) f.ph -= 1.0;
                    const double mid = 0.5 + 0.32 * f.v[2] * 0.01, amp = jmin (1.5 * sr, f.v[1] * 0.01 * P / MathConstants<double>::pi);
                    // indietro in "mid", avanti nel resto: a colpo secco il ritorno in avanti e' breve
                    const double q = f.ph < mid ? 0.5 * f.ph / mid : 0.5 + 0.5 * (f.ph - mid) / (1.0 - mid);
                    const double want = lag + amp * (0.5 - 0.5 * osc (q + 0.25));
                    if (f.t == 0) f.src = want;
                    const double last = f.src; f.src += (want - f.src) * 0.05;   // un nuovo Tempo non fa saltare la testina
                    double sp = 1.0 - (f.src - last); if (sp == 1.0) sp = 0.999999;
                    ln.ring.read ((double) n - f.src, sp, n, l, r);
                    if (f.v[3] > 0.1f || f.g < 0.999f)
                    {
                        const float open = sp < 0.15 ? 1.0f - f.v[3] * 0.01f : 1.0f;
                        f.g += (open - f.g) * gateK; l *= f.g; r *= f.g;
                    }
                    break;
                }
                case gate:
                {
                    const double D = span (f.v[0]);
                    const int ns = jlimit (1, 16, roundToInt (f.v[1]));
                    if (f.t > 0 && ++f.seg >= D) { f.seg = f.seg >= 2.0 * D ? 0.0 : f.seg - D; f.count = (f.count + 1) % ns; }
                    const float lev = f.gate[f.count % ns] * 0.01f, next = f.gate[(f.count + 1) % ns] * 0.01f, open = f.v[2] * 0.01f;
                    const double e = jmin (D * 0.5, jmax (0.0018 * sr, f.v[3] * 0.0045 * D));
                    float g;
                    if (open > 0.995f) g = f.seg < D - e ? lev : lev + (next - lev) * smooth01 ((float) ((f.seg - D + e) / e));   // sempre aperto: si passa da un livello all'altro
                    else
                    {
                        const double on = jlimit (0.0, D - 2.0 * e, D * open);
                        g = f.seg < on ? lev : f.seg < on + e ? lev * (1.0f - smooth01 ((float) ((f.seg - on) / e))) : f.seg < D - e ? 0.0f : next * smooth01 ((float) ((f.seg - D + e) / e));
                    }
                    const float dp = f.v[4] * 0.01f; g = 1.0f - dp + dp * g;
                    if (f.t == 0) f.g = g;
                    f.g += (g - f.g) * gateK;   // bordo mai istantaneo, anche se si cambiano i comandi
                    l = xl * f.g; r = xr * f.g;
                    break;
                }
                case crush:
                {
                    if (--f.seg <= 0)
                    {
                        f.seg = jmax (0.0, f.seg + f.period * (1.0 + f.v[4] * 0.009 * (2.0 * draw (f) - 1.0)));
                        const float e = jmax (1.0e-6f, f.env * 1.05f), q = f.c1;
                        const bool rise = f.v[5] > 0.5f;
                        const float live = jmin (1.0f, f.env / 0.0006f);   // nel silenzio il mezzo gradino si spegne
                        auto quant = [&] (float x) { const float y = jlimit (-1.0f, 1.0f, x / e) / q; return e * jlimit (-1.0f, 1.0f, (rise ? (std::floor (y) + 0.5f) * live : std::round (y)) * q); };
                        f.h[0] = quant (xl); f.h[1] = quant (xr);
                    }
                    for (int c = 0; c < 2; ++c)
                    {
                        float lo, bd, hi; f.f1.run (f.h[c], c, lo, bd, hi);
                        (c == 0 ? l : r) = f.h[c] + f.c2 * (lo - f.h[c]);
                    }
                    if (f.v[5] > 0.5f) dcBlock (f, l, r);
                    break;
                }
                case dist:
                {
                    const int type = roundToInt (f.v[0]);
                    static constexpr float level[4] { 0.72f, 0.70f, 0.82f, 1.5f };   // stesso volume della voce con ogni tipo
                    const float e = jmax (1.0e-5f, f.env), in = f.c1 / e * (type == 3 ? 0.35f : 1.0f), out = e * level[type & 3], tn = f.v[2] * 0.01f;
                    float* o[2] = { &l, &r }; const float x[2] = { xl, xr };
                    for (int c = 0; c < 2; ++c)
                    {
                        const double a = jlimit (-600.0, 600.0, (double) (x[c] * in)), b = f.ax[c]; f.ax[c] = a;
                        // forma con la primitiva: molte meno frequenze ripiegate
                        const double y = std::abs (a - b) > 1.0e-3 ? (area (type, a) - area (type, b)) / (a - b) : shape (type, 0.5 * (a + b));
                        float w = (float) y * out;
                        f.lp[c] += f.c2 * (w - f.lp[c]);
                        w += tn < 0 ? tn * 0.95f * (w - f.lp[c]) : tn * 1.6f * (w - f.lp[c]) - tn * 0.5f * f.lp[c];
                        *o[c] = w;
                    }
                    if (type == 3) dcBlock (f, l, r);
                    l = l * f.v[4] * 0.01f + xl * f.v[3] * 0.01f; r = r * f.v[4] * 0.01f + xr * f.v[3] * 0.01f;
                    break;
                }
                case filter:
                {
                    const int type = roundToInt (f.v[0]);
                    float* o[2] = { &l, &r }; const float x[2] = { xl, xr };
                    for (int c = 0; c < 2; ++c)
                    {
                        float lo, bd, hi, y;
                        f.f1.run (x[c], c, lo, bd, hi); y = type == 0 ? lo : type == 1 ? bd : hi;
                        f.f2.run (y, c, lo, bd, hi);    y = type == 0 ? lo : type == 1 ? bd : hi;
                        *o[c] = y * f.g * (type == 1 ? 1.5f : 1.0f);
                    }
                    break;
                }
                default: break;   // eco: la voce resta, la mandata parte in colour()
            }
        }
        void dcBlock (Fx& f, float& l, float& r) const
        {
            float* o[2] = { &l, &r };
            for (int c = 0; c < 2; ++c) { const float y = *o[c] - f.hx[c] + dcK * f.hp[c]; f.hx[c] = *o[c]; f.hp[c] = y; *o[c] = y; }
        }
        static double shape (int t, double x)
        {
            switch (t)
            {
                case 0:  return std::tanh (x);
                case 1:  return jlimit (-1.0, 1.0, x);
                case 2:  return std::sin (x * MathConstants<double>::halfPi);
                default: return jmin (1.0, std::abs (x));
            }
        }
        static double area (int t, double x)
        {
            const double a = std::abs (x);
            switch (t)
            {
                case 0:  return a + std::log1p (std::exp (-2.0 * a));
                case 1:  return a <= 1.0 ? 0.5 * x * x : a - 0.5;
                case 2:  return -std::cos (x * MathConstants<double>::halfPi) / MathConstants<double>::halfPi;
                default: return (x < 0 ? -1.0 : 1.0) * (a <= 1.0 ? 0.5 * a * a : a - 0.5);
            }
        }
        static float osc (double p) { return (float) std::sin (MathConstants<double>::twoPi * p); }

        /** Allunga, Tono e Robot: pezzetti di voce sovrapposti a meta', ognuno agganciato dove combacia col precedente. */
        void grains (Lane& ln, Fx& f, float& l, float& r)
        {
            if (--f.seg <= 0)
            {
                const bool first = f.count++ == 0;
                double H, rate, soft = 1.0, p;
                if (f.kind == robot)
                {
                    f.ph += sr / jlimit (40.0, 500.0, (double) f.v[0]); H = std::floor (f.ph); f.ph -= H;     // la nota resta esatta anche con periodi non interi
                    rate = std::exp2 (f.v[1] / 12.0); soft = 1.0 - 0.85 * f.v[2] * 0.01;
                    // il centro del pezzetto cade sul colpo di voce piu' forte degli ultimi 13 ms
                    const int64 e = n - (int64) lag, w = (int64) (0.013 * sr), st = jmax ((int64) 1, (int64) (sr / 48000.0)); int64 at = e; float top = -1;
                    for (int64 q = e - w; q <= e; q += st) if (const float a = std::abs (ln.ring.mono (q)); a > top) { top = a; at = q; }
                    p = jmin ((double) at - H * rate, (double) n - lag - 2.0 * H * jmax (0.0, rate - 1.0));
                }
                else
                {
                    double G = f.v[2] * 0.001 * sr;
                    if (f.kind == hold) { G *= std::exp2 (f.v[5] * 0.03 * (norm (det.fast) - 0.5)); soft = f.v[4] * 0.01; }
                    H = std::floor (jlimit (0.006 * sr, 0.12 * sr, G * 0.5));
                    const double u = jmin (1.0, (double) f.t / f.len), st = f.kind == hold ? f.v[1] : f.v[0] + f.v[1] * u;
                    rate = std::exp2 (st / 12.0);
                    const double W = 0.0075 * sr, top = (double) n - lag - W - 2.0 * H * jmax (0.0, rate - 1.0);
                    if (f.kind == hold)
                    {
                        if (! first) f.src += f.period * f.v[0] * 0.01;
                        if ((double) n - f.src > (double) ln.ring.size() - 0.6 * sr) f.src = top;
                        p = f.src + (draw (f) - 0.5) * f.v[3] * 0.0006 * sr;
                    }
                    else p = top;
                    p = jmin (p, top);
                    if (! first) p += align (ln, f.cur.pos, p, W);
                }
                const bool plain = std::abs (rate - 1.0) < 1.0e-6;
                if (plain) p = std::floor (p);
                f.period = H; f.seg = H;
                jumpTo (f, p, plain ? 1.0 : rate, 1.0f, first ? 1.0 : jmin (H, jmax (0.0015 * sr, H * soft)));
            }
            heads (ln, f, l, r);
        }

        // ------------------------------------------------------------ filtro, volume, pan e mix del blocco
        void colour (Fx& f, float w, float xl, float xr, float& l, float& r)
        {
            const int type = roundToInt (f.v[cType]);
            // un altro tipo di filtro: prima si torna alla voce piena, poi si entra nel nuovo
            if (f.fcAmt < 0.002f || f.t == 0) f.colType = type;
            const float want = type > 0 && type == f.colType ? 1.0f : 0.0f;
            f.fcTo += (want - f.fcTo) * (f.t == 0 ? 1.0f : gainK); f.fcAmt += (f.fcTo - f.fcAmt) * (f.t == 0 ? 1.0f : gainK);
            if (f.colType > 0 && (f.fcAmt > 0.0001f || want > 0))
            {
                float* o[2] = { &l, &r };
                for (int c = 0; c < 2; ++c)
                {
                    float lo, bd, hi; const float x = *o[c];
                    f.fc.run (x, c, lo, bd, hi);
                    const float y = f.colType == 1 ? lo : f.colType == 2 ? hi : f.colType == 3 ? bd : x - bd;
                    *o[c] = x + f.fcAmt * (y - x);
                }
            }
            else f.fcAmt = f.fcTo = 0;
            const float pan = f.v[cPan] * 0.01f;
            const float to[3] { f.vol * jmin (1.0f, 1.0f - pan), f.vol * jmin (1.0f, 1.0f + pan), f.v[cMix] * 0.01f };
            for (int i = 0; i < 3; ++i)
            {
                if (f.t == 0) f.ga[i] = f.gb[i] = to[i];
                else if (f.gb[i] != to[i]) { f.ga[i] += (to[i] - f.ga[i]) * gainK; f.gb[i] += (f.ga[i] - f.gb[i]) * gainK; if (std::abs (f.gb[i] - to[i]) + std::abs (f.ga[i] - to[i]) < 1.0e-5f) f.ga[i] = f.gb[i] = to[i]; }
            }
            const float gl = f.gb[0], gr = f.gb[1], mx = f.gb[2];
            if (f.kind == echo)
            {
                eco.send (*this, f, l * gl * w * mx, r * gr * w * mx);
                l = xl; r = xr;
                return;
            }
            l *= gl; r *= gr;
            if (mx < 1.0f) { l = xl + mx * (l - xl); r = xr + mx * (r - xr); }
        }

        // ------------------------------------------------------------ eco comune: la coda resta dopo il blocco
        struct Echo
        {
            Ring ring;
            bool alive = false;
            int64 w = 0, from = 0, quiet = 0;
            double D = 0, oldD = 0, want = 0; int xf = 0, xfLen = 1;
            float fb = 0, ret = 0, spread = 0, slew = 0, inL = 0, inR = 0, hp[2] {}, lp[2] {};
            void kill() { alive = false; from = w; inL = inR = 0; }
            void send (Engine& e, const Fx& f, float l, float r)
            {
                const double d = std::round (jlimit (64.0, 2.7 * e.sr, e.span (f.v[0])));
                const float tf = f.v[4] * 0.01f, tr = f.v[5] * 0.01f, ts = f.v[2] * 0.01f;
                if (! alive) { alive = true; from = w; quiet = 0; for (int q = 1; q <= 80; ++q) ring.put (w - q, 0.0f, 0.0f); D = oldD = want = d; fb = tf; ret = tr; spread = ts; xf = xfLen = 1; hp[0] = hp[1] = lp[0] = lp[1] = 0; }
                if (f.ds >= 0)   // comanda il blocco che suona, non quello che sfuma
                {
                    fb += (tf - fb) * e.echoK; ret += (tr - ret) * e.echoK; slew = f.v[1]; want = d;
                    if (std::abs (ts - spread) > 0.004f && xf >= xfLen) { oldD = D; oldSpread = spread; spread = ts; xf = 0; xfLen = jmax (32, (int) (0.03 * e.sr)); }
                }
                const float g = f.v[3] * 0.01f;
                inL += l * g; inR += r * g;
            }
            float oldSpread = 0;
            float tap (double d, int c) const
            {
                const double p = (double) w - d; float a, b;
                if (p < (double) from - 36.0) return 0;
                const bool whole = d == std::round (d);
                ring.read (p, whole ? 1.0 : 0.9999, w - 1, a, b);
                return c == 0 ? a : b;
            }
            double side (double d, float s) const { return s < 0.002f ? d : std::round (d * (1.0 + s * 0.5)); }
            void run (Engine& e, float& l, float& r)
            {
                if (want != D && xf >= xfLen)
                {
                    if (slew > 4.0f) { D += (want - D) / jmax (64.0, slew * 0.0004 * e.sr); if (std::abs (want - D) < 0.4) D = want; }   // il nastro scivola
                    else { oldD = D; oldSpread = spread; D = want; xf = 0; xfLen = jmax (32, (int) (0.03 * e.sr)); }
                }
                const bool gliding = want != D && slew > 4.0f;
                float y[2] = { tap (D, 0), tap (gliding ? D * (1.0 + spread * 0.5) : side (D, spread), 1) };
                if (xf < xfLen)
                {
                    const float a = tap (oldD, 0), b = tap (side (oldD, oldSpread), 1), g = smooth01 ((float) ++xf / (float) xfLen);
                    y[0] = a + g * (y[0] - a); y[1] = b + g * (y[1] - b);
                }
                float v[2];
                const float in[2] = { inL, inR };
                for (int c = 0; c < 2; ++c)
                {
                    // giro dell'eco: piu' scuro e senza bassi a ogni passaggio, mai oltre il massimo
                    hp[c] += e.echoHp * (y[c] - hp[c]);
                    lp[c] += e.echoLp * (y[c] - hp[c] - lp[c]);
                    float q = in[c] + fb * lp[c];
                    const float a = std::abs (q);
                    if (a > 0.9f) q = (q < 0 ? -1.0f : 1.0f) * (0.9f + 0.4f * std::tanh ((a - 0.9f) / 0.4f));
                    v[c] = q;
                }
                ring.put (w, v[0], v[1]); ++w;
                l = y[0] * ret; r = y[1] * ret;
                if (jmax (std::abs (v[0]), std::abs (v[1])) > 3.0e-6f) quiet = 0;
                else if (++quiet > (int64) (jmax (D, want) * 1.3) + 256) { alive = false; from = w; }
                inL = inR = 0;
            }
        } eco;

        // ------------------------------------------------------------ onda disegnata dietro ai blocchi
        void wave (float in, float out)
        {
            colIn = jmax (colIn, in); colOut = jmax (colOut, out);
            if ((n & 31) != 0) return;
            const int c = jlimit (0, columns - 1, (int) (fraction() * columns));
            const bool fresh = c != col; col = c;
            if (fresh || colIn > waveIn[c].load (std::memory_order_relaxed)) waveIn[c].store (colIn, std::memory_order_relaxed);
            if (fresh || colOut > waveOut[c].load (std::memory_order_relaxed)) waveOut[c].store (colOut, std::memory_order_relaxed);
            colIn = colOut = 0;
        }
        double fraction() const { const double len = scene().beats; return std::fmod (jmax (0.0, pos), len) / len; }
        void publish()
        {
            uiPos.store ((float) fraction(), std::memory_order_relaxed);
            uiRate.store (ran && ! stopped ? (float) (inc * sr / scene().beats) : 0.0f, std::memory_order_relaxed);
            uiScene.store (sceneNow, std::memory_order_relaxed);
            uiPad.store (lanes[numLanes].cur >= 0 ? padNow : 0, std::memory_order_relaxed);
            bool waiting = false;
            for (int l = 0; l <= numLanes; ++l) { uiPlaying[l].store (lanes[l].cur >= 0 ? (l < numLanes ? lanes[l].owner : padNow) : 0, std::memory_order_relaxed); waiting = waiting || lanes[l].armed != 0; }
            uiWaiting.store (waiting, std::memory_order_relaxed);
        }

        double sr = 48000, inc = 0, spb = 24000, pos = 0, nextAt = 0;
        float mixK = 0, tickK = 0, gateK = 0, envA = 0, envR = 0, dcK = 0, echoK = 0, echoHp = 0, echoLp = 0, fadeSamples = 256, mixNow = -1, mixTo = 0, gainK = 0;
        int64 n = 0, k = -1, loopBase = 0, lastBeat = -1, eIdx = 0;
        bool ran = false, stopped = false, padArmed = false;
        int restartSeen = -1, padNow = 0, padWant = 0, padCount = 0, sceneNow = -1, sylIdx = -1, hop = 240, eCount = 0, col = -1;
        float eAcc = 0, colIn = 0, colOut = 0;
        std::vector<float> energy;
        Lane lanes[numLanes + 1];
        Settings set;
        const Bank* bank = nullptr;
    };
}

namespace AuditionFx
{
    //==============================================================================
    class Glitch : public EffectBase
    {
    public:
        using Bank = GlitchDsp::Bank;
        explicit Glitch (const Info& i) : EffectBase (i)
        {
            StringArray scenes, pads { "Nessuno" };
            for (int s = 1; s <= GlitchDsp::numScenes; ++s) scenes.add ("Scena " + String (s));
            for (int k = 1; k < GlitchDsp::numKinds; ++k) pads.add (GlitchDsp::kinds()[(size_t) k].name);
            play    = addBool   ("play", "In moto", true);
            loop    = addBool   ("loop", "Ricomincia", true);
            scene   = addChoice ("scene", "Scena", scenes, 0);
            pad     = addChoice ("pad", "Tasto dal vivo", pads, 0);
            launch  = addChoice ("launch", "Quando scatta", { "Subito", "Al passo", "Al battito", "Alla battuta" }, 1);
            mode    = addChoice ("mode", "Ritmo", { "Segue il tempo", "Riparte a ogni frase", "Un blocco a sillaba" }, 0);
            wait    = addBool   ("wait", "Aspetta la voce", true);
            tempo   = addFloat  ("tempo", "Tempo", 40.0f, 240.0f, 120.0f, {}, 1, 110.0f);
            swing   = addFloat  ("swing", "Swing", 0.0f, 100.0f, 0.0f, "%", 0);
            amount  = addFloat  ("amount", "Quanto", 0.0f, 100.0f, 100.0f, "%", 0);
            vary    = addFloat  ("vary", "Varia", 0.0f, 100.0f, 0.0f, "%", 0);
            seed    = addFloat  ("seed", "Seme", 1.0f, 9999.0f, 1.0f, {}, 0);
            smooth  = addFloat  ("smooth", "Bordi", 1.0f, 60.0f, 6.0f, "ms", 0, 10.0f);
            mix     = addFloat  ("mix", "Mix", 0.0f, 100.0f, 100.0f, "%", 0);
            outGain = addFloat  ("out", "Uscita", -24.0f, 12.0f, 0.0f, "dB", 1);

            // comandi del blocco scelto: non sono parametri dell'host, stanno qui perche' vivano piu' della finestra
            for (int k = 1; k < GlitchDsp::numKinds; ++k)
                for (int c = 0; c < (int) GlitchDsp::kinds()[(size_t) k].own.size(); ++c) edit[k][c] = local (k, c);
            for (int c = GlitchDsp::numOwn; c < GlitchDsp::numVals; ++c) edit[0][c] = local (0, c);
            GlitchDsp::Kernels::get();
            factoryBank (bank);
            publish();
        }

        static void factoryBank (Bank& b)
        {
            b = Bank();
            const int order[GlitchDsp::numScenes] = { 0, 1, 3, 6, 9, 8, 5, 13 };
            for (int s = 0; s < GlitchDsp::numScenes; ++s) GlitchDsp::loadFactory (b, s, order[s]);
        }

        AudioParameterBool *play, *loop, *wait;
        AudioParameterChoice *scene, *pad, *launch, *mode;
        AudioParameterFloat *tempo, *swing, *amount, *vary, *seed, *smooth, *mix, *outGain;
        std::unique_ptr<AudioParameterFloat> edit[GlitchDsp::numKinds][GlitchDsp::numVals];
        GlitchDsp::Engine engine;
        std::atomic<int> restartCount { 0 }, version { 0 };
        std::atomic<float> hostBpm { 0.0f };            // > 0: il tempo arriva dall'host

        /** Scene: copia di chi modifica (mai il thread audio). */
        Bank copyBank() const { const ScopedLock sl (lock); return bank; }
        template <typename F> void changeBank (F&& f)
        {
            { const ScopedLock sl (lock); f (bank); publish(); }
            ++version;
            updateHostDisplay (ChangeDetails().withNonParameterStateChanged (true));
        }

        double getTailLengthSeconds() const override { return 6.0; }
        void prepareToPlay (double sr, int) override
        {
            engine.prepare (sr);
            setLatencySamples (0);
            gain.reset();
            fresh = true;
        }
        void processFx (AudioBuffer<float>& b, MidiBuffer& midi) override
        {
            ScopedNoDenormals noDenormals;
            const int nc = jmin (2, b.getNumChannels());
            if (nc == 0 || b.getNumSamples() == 0) return;
            // scene nuove: scambio senza attese
            if ((middle.load (std::memory_order_relaxed) & 4) != 0) { front = middle.exchange (front, std::memory_order_acq_rel) & 3; fresh = true; }
            GlitchDsp::Settings s;
            s.play = play->get(); s.loop = loop->get(); s.wait = wait->get();
            s.pad = pad->getIndex(); s.launch = launch->getIndex(); s.mode = mode->getIndex(); s.seed = roundToInt (seed->get());
            // note MIDI, se chi ospita le passa: 36-43 = scene, da 48 = tasti tenuti
            for (const auto m : midi)
            {
                const auto msg = m.getMessage(); const int note = msg.isNoteOnOrOff() ? msg.getNoteNumber() : -1;
                if (msg.isNoteOn() && note >= 36 && note < 44) { midiScene = note - 36; paramScene = scene->getIndex(); }
                else if (note >= 48 && note < 47 + GlitchDsp::numKinds) midiPad = msg.isNoteOn() ? note - 47 : (midiPad == note - 47 ? 0 : midiPad);
            }
            if (midiScene >= 0 && scene->getIndex() != paramScene) midiScene = -1;
            s.scene = midiScene >= 0 ? midiScene : scene->getIndex();
            if (midiPad > 0) s.pad = midiPad;
            s.bpm = tempo->get(); s.swing = swing->get() * 0.01f; s.amount = amount->get() * 0.01f; s.vary = vary->get() * 0.01f;
            s.mix = mix->get() * 0.01f; s.smoothMs = smooth->get(); s.restart = restartCount.load (std::memory_order_relaxed);
            float hb = 0.0f;
            if (auto* ph = getPlayHead())
                if (auto p = ph->getPosition())
                    if (auto bp = p->getBpm(); bp && *bp > 20.0 && *bp < 999.0)
                    {
                        hb = (float) *bp; s.bpm = *bp;
                        if (auto q = p->getPpqPosition(); q && p->getIsPlaying()) s.ppq = jmax (0.0, *q);
                    }
            hostBpm.store (hb, std::memory_order_relaxed);
            engine.process (b.getWritePointer (0), nc > 1 ? b.getWritePointer (1) : nullptr, b.getNumSamples(), s, slots[front], fresh);
            fresh = false;
            gain.apply (b, outGain->get() == 0.0f ? 1.0f : Decibels::decibelsToGain (outGain->get()), getSampleRate() > 0 ? getSampleRate() : 48000.0);
        }

        // ------------------------------------------------------------ salvataggio
        static String write (const GlitchDsp::Block& b, bool place)
        {
            StringArray a;
            if (place) { a.add (String (b.start)); a.add (String (b.len)); a.add (String (b.lane)); }
            a.add (String (b.kind));
            for (float v : b.v) a.add (String ((double) v));   // tutte le cifre: riaperto suona identico
            String g; for (auto q : b.gate) g << (g.isEmpty() ? "" : ",") << (int) q;
            a.add (g);
            return a.joinIntoString (" ");
        }
        static bool read (const String& t, GlitchDsp::Block& b, bool place)
        {
            const auto a = StringArray::fromTokens (t, " ", {});
            const int o = place ? 3 : 0;
            if (a.size() < o + 2 + GlitchDsp::numVals) return false;
            const int kind = a[o].getIntValue();
            if (kind < 1 || kind >= GlitchDsp::numKinds) return false;
            b.defaults (kind);
            if (place) { b.start = (uint8) jlimit (0, 63, a[0].getIntValue()); b.len = (uint8) jlimit (1, 64, a[1].getIntValue()); b.lane = (uint8) jlimit (0, GlitchDsp::numLanes - 1, a[2].getIntValue()); }
            for (int i = 0; i < GlitchDsp::numVals; ++i) b.v[i] = a[o + 1 + i].getFloatValue();
            const auto g = StringArray::fromTokens (a[o + 1 + GlitchDsp::numVals], ",", {});
            for (int i = 0; i < jmin (16, g.size()); ++i) b.gate[i] = (uint8) jlimit (0, 100, g[i].getIntValue());
            b.clean();
            return true;
        }
        void saveExtra (XmlElement& x) override
        {
            const auto b = copyBank();
            auto* all = x.createNewChildElement ("SCENE");
            for (auto& s : b.s)
            {
                auto* e = all->createNewChildElement ("SCENA");
                e->setAttribute ("battiti", s.beats); e->setAttribute ("divisioni", s.divs); e->setAttribute ("origine", s.origin);
                String w; for (auto q : s.weight) w << (w.isEmpty() ? "" : ",") << (int) q;
                e->setAttribute ("casuale", w);
                for (int i = 0; i < s.count; ++i) e->createNewChildElement ("BLOCCO")->setAttribute ("v", write (s.b[i], true));
                for (int k = 1; k < GlitchDsp::numKinds; ++k)
                {
                    GlitchDsp::Block d; d.defaults (k);
                    if (const auto t = write (s.brush[k], false); t != write (d, false)) e->createNewChildElement ("TASTO")->setAttribute ("v", t);
                }
            }
        }
        void loadExtra (const XmlElement& x) override
        {
            *pad = 0;   // un tasto tenuto non si riapre premuto
            auto b = std::make_unique<Bank>();
            if (auto* all = x.getChildByName ("SCENE"))
            {
                int i = 0;
                for (auto* e : all->getChildWithTagNameIterator ("SCENA"))
                {
                    if (i >= GlitchDsp::numScenes) break;
                    auto& s = b->s[i];
                    s.beats = (uint8) jlimit (1, 8, e->getIntAttribute ("battiti", 4)); s.divs = (uint8) jlimit (1, 8, e->getIntAttribute ("divisioni", 4));
                    s.origin = (int16) jlimit (-1, 100, e->getIntAttribute ("origine", -1));
                    if (s.origin >= (int) GlitchDsp::factories().size() && s.origin != 100) s.origin = -1;
                    const auto w = StringArray::fromTokens (e->getStringAttribute ("casuale"), ",", {});
                    for (int q = 0; q < jmin ((int) GlitchDsp::numKinds, w.size()); ++q) s.weight[q] = (uint8) jlimit (0, 3, w[q].getIntValue());
                    for (auto* q : e->getChildWithTagNameIterator ("BLOCCO")) { GlitchDsp::Block t; if (read (q->getStringAttribute ("v"), t, true)) b->add (i, t); }
                    for (auto* q : e->getChildWithTagNameIterator ("TASTO"))  { GlitchDsp::Block t; if (read (q->getStringAttribute ("v"), t, false)) s.brush[t.kind] = t; }
                    s.clean();
                    ++i;
                }
            }
            else factoryBank (*b);
            changeBank ([&b] (Bank& q) { q = *b; });
        }
        bool readAudition (const XmlElement&) override { return true; }
        void writeAudition (XmlElement&) override {}
        AudioProcessorEditor* createEditor() override;

    private:
        static std::unique_ptr<AudioParameterFloat> local (int k, int c)
        {
            const auto* q = &GlitchDsp::ctl (k, c);
            const bool whole = q->type != GlitchDsp::Unit::plain || q->unit == "st" || (q->unit.isEmpty() && q->hi <= 16.0f);
            NormalisableRange<float> r (q->lo, q->hi, whole ? 1.0f : 0.0f);
            if (q->centre > q->lo && q->centre < q->hi) r.setSkewForCentre (q->centre);
            return std::make_unique<AudioParameterFloat> (ParameterID { "b" + String (k) + "_" + String (c), 1 }, q->name, r, q->def,
                AudioParameterFloatAttributes().withLabel (q->type == GlitchDsp::Unit::plain ? q->unit : String())
                    .withStringFromValueFunction ([q] (float v, int) { return q->text (v); }));
        }
        void publish()
        {
            slots[back] = bank;
            back = middle.exchange (back | 4, std::memory_order_acq_rel) & 3;
        }
        CriticalSection lock;          // solo tra finestra, salvataggio e caricamento
        Bank bank;
        Bank slots[3];                 // tre copie: chi scrive e il thread audio non si aspettano mai
        std::atomic<int> middle { 1 };
        int back = 0, front = 2;
        bool fresh = true;
        int midiScene = -1, midiPad = 0, paramScene = 0;
        GainRamp gain;
    };
}
