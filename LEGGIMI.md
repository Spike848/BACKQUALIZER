# BACKQUALIZER

Mixer multitraccia live con effetti VST2/VST3 in tempo reale (ingresso, poi catena di plugin, poi master, poi uscita, per esempio un cavo virtuale).

## Avvio
`build/BACKQUALIZER_artefacts/Release/BACKQUALIZER.exe`

## Uso rapido
1. **Audio...**: scegli il tipo di driver (Windows Audio, DirectSound o ASIO), il dispositivo di ingresso e quello di uscita (ad esempio *Line 1 (Virtual Audio Cable)*), il buffer e la frequenza di campionamento.
2. **Plugin...**: con *Scansiona VST3* e *Scansiona VST2* vengono cercati i plugin nelle cartelle predefinite (modificabili).
3. **+ Traccia**: per ogni traccia scegli l'ingresso (mono o stereo).
4. **+ FX** aggiunge un plugin. Clic sullo slot: apre l'editor. Clic destro: bypass, sposta, rimuovi.
   - Il pulsante **MONO** su una traccia manda il segnale d'ingresso (per esempio un microfono che entra solo da sinistra) identico su entrambe le orecchie.
5. Sul **Master** scegli l'uscita (per esempio il cavo virtuale). Anche il master può avere i suoi FX.
6. **Salva** e **Apri** gestiscono i progetti `.bmlive`, con i preset dei plugin inclusi. Alla chiusura l'ultima sessione viene salvata e riaperta da sola all'avvio successivo.

## Note tecniche
- I canali L e R vengono elaborati insieme, sullo stesso campione: non c'è nessuno sfasamento tra sinistra e destra.
- Ricompilare: `cmake --build build --config Release`
- Autotest di un plugin: `"BACKQUALIZER.exe" --test-plugin "percorso\plugin.vst3" "log.txt"` (con 3 o piu' argomenti lo stesso comando analizza un plugin di una sessione: vedi sotto)
- Header VST2: FST (GPLv3), in `ThirdParty/FST` (con patch locali alla struttura dati). Framework: JUCE 9 (licenza AGPLv3 / JUCE).


## Novità

- **Ingresso e uscita per traccia**: ogni traccia ha due menu, uno per l'ingresso e uno per l'uscita. Puoi usare anche dispositivi diversi da quello principale (stessa frequenza di campionamento). L'uscita "Master" manda la traccia al master.
- **Meter in dB** sotto il fader. Il numero è il picco: cliccaci sopra per azzerarlo.
- **Icona nella tray**: clic sinistro mostra/nasconde la finestra, clic destro apre il menu (Mostra/Nascondi/Esci).
- **Test L/R**: manda 2 secondi di click identici su sinistra e destra.
- **Preset**:
  - Pulsante "Preset...": importa ed esporta sessioni di Adobe Audition (.sesx), con tracce, volume, pan, mute, solo e tutti gli effetti con le loro impostazioni.
  - Clic destro sul nome della traccia: preset della catena effetti (.bmfx, oppure una traccia presa da un .sesx).
  - Clic destro su uno slot FX: preset del singolo plugin (.fxp/.fxb per VST2, .vstpreset per VST3, .bmpreset).
- **Effetti Audition integrati** (menu "+ FX" -> "Effetti Audition (integrati)"):
  - Dinamiche
  - Equalizzatore parametrico
  - Compressore a banda singola
  - Limitatore rigido

  Sono ricostruzioni nostre (nessun codice Adobe). Leggono e scrivono le impostazioni nello stesso formato di Audition: importando un .sesx le impostazioni vengono caricate, e riesportandolo Audition le ritrova identiche.

  Sull'EQ puoi trascinare i punti nel grafico; la rotella del mouse sopra un punto cambia la Q.

- **Preset delle tracce** (menu "Preset" accanto a "+ FX" su ogni traccia, master compreso):
  - I preset stanno in una libreria comune (cartella `%APPDATA%\BACKQUALIZER\Preset`, un file .bmfx per preset): ogni traccia li vede tutti, in qualsiasi progetto.
  - "Importa preset..." accetta più file insieme: .bmfx, sessioni Audition .sesx (ogni traccia con effetti diventa un preset) e preset Equalizer APO .txt.
  - Scegli un preset dal menu per cambiare al volo tutta la catena effetti, senza interruzioni nell'audio.
  - Le modifiche fatte agli effetti restano nel preset quando passi a un altro. Una catena non salvata viene conservata come "<traccia> (precedente)".
  - Puoi salvare la catena attuale come nuovo preset, sovrascrivere, rinominare o eliminare un preset (va nel Cestino). Tutto viene salvato subito.
- **Effetti a tendina**: su ogni traccia clicca "Effetti (n)" per aprire o chiudere l'elenco. Gli effetti stanno uno sotto l'altro, ognuno con ON/OFF, nome (clic apre, clic destro dà le opzioni) e x per rimuoverlo.
- **Equalizer APO**: clic destro sul nome della traccia -> "Importa preset Equalizer APO (.txt)". Supporta:
  - Preamp
  - Filter: PK, LS, HS, LSC, HSC (con pendenze), LP, HP, LPQ, HPQ, BP, NO, AP, Q oppure BW Oct
  - GraphicEQ (filtro FIR a fase minima, nessuna latenza)
  - Channel L/R
  - Include

  Nella finestra dell'effetto puoi modificare il testo e premere "Applica".
- **EQ parametrico**:
  - trascina un punto per spostarlo (se la banda è spenta si accende);
  - doppio clic su un punto accende o spegne la banda;
  - rotella del mouse sopra un punto cambia la Q.

- **Importa da Equalizer APO**: pulsante "Preset... → Equalizer APO" nella barra in alto.
  - Scegli la cartella con i tuoi set .txt (viene ricordata) o aggiungi file singoli.
  - Clicca un set per vedere la curva L/R e il testo, scegli la traccia e premi "Importa nella traccia" (doppio clic fa lo stesso).
  - Puoi trascinare i .txt nella finestra o direttamente su una traccia; trascinando un .sesx o un .bmlive sulla finestra principale lo apri.
- **Latenza**: in alto a destra c'è "Lat. X ms". Passandoci sopra col mouse vedi quanta latenza viene dalla scheda audio e quanta dai plugin. Ogni effetto con latenza la mostra accanto al nome.
  - Per il minimo: driver ASIO, buffer 64-128.
  - Gli effetti integrati non aggiungono latenza, a parte il Limitatore rigido, che usa il suo look-ahead come in Audition.
- **Background**: la X nasconde la finestra e l'audio continua. Per riaprire: clic sull'icona nella tray, oppure riapri il programma. Per chiudere davvero: tasto destro sull'icona nella tray -> "Esci".

- **Ridimensionamento**: puoi stringere o allargare la finestra quanto vuoi.
  - Sotto la dimensione minima tutto si rimpicciolisce in proporzione, senza sovrapposizioni.
  - Zoom dell'interfaccia: pulsante "100%" in alto a destra, oppure Ctrl + / Ctrl - / Ctrl 0.
  - Le finestre degli effetti integrati si ridimensionano trascinando l'angolo e mantengono le proporzioni.

## Novita' 1.0.1

- Il cavo virtuale VB-Audio compare tra le uscite anche quando la scheda principale usa ASIO: scegli "CABLE Input -> CABLE Output" e l'audio arriva su CABLE Output (da usare come microfono in Discord, OBS...).
- Tutti i dispositivi di Windows sono disponibili come ingressi/uscite aggiuntivi; se un driver rifiuta il dispositivo viene provato il successivo (prima la modalita' a bassa latenza).

## Novita' 1.4.0

- **Interfaccia nera e sangue** (stesso suono): un cuore anatomico batte con l'audio, il sangue cola da barre, riquadri, menu e finestre. Rosso = quello che regoli, rosa chiaro = quello che il programma misura. Si ferma da solo quando non succede nulla per un po', e resta fermo con le animazioni di Windows spente. Il sangue e' dipinto in Blood (`ThirdParty/blood`, gia' compilato; `ricostruisci.ps1` lo rifa'). L'icona della barra e quella vicino all'orologio sono le stesse.
- **Reti della voce piu' leggere**, stesso suono fino all'ultimo bit. A 48 kHz stereo, % di un core di un i9-14900KS: Voce rapida da 9,6 a 6,9, Togli riverbero da 5,2 a 3,7, Restauro voce da 5,7 a 4,3. RNNoise usa AVX2 dove il processore ce l'ha: da 1,6 a 1,1.
- Corretto: la casella del nome di un preset non riceveva la tastiera, bisognava prima cliccarci sopra.

## Novita' 1.3.0

- Nuovo effetto integrato **Togli riverbero** (guid `bq-voice-dereverb`), 10 ms a 48 kHz: rete neurale addestrata per questo programma, toglie dalla voce rimbombo, stanza e scia degli alti (e il rumore di fondo). Le tre zone si trascinano sul grafico; "Ascolta cosa viene tolto" fa sentire solo la parte eliminata.
- **Riduzione rumore**: quarto motore "Voce rapida", 10 ms invece di 40. DeepFilterNet 3 resta il motore predefinito e quello che pulisce meglio. Le nuove istanze partono con intensita' Forte (-18 dB) invece di Media: meno rumore residuo a pari qualita' della voce. Le sessioni salvate non cambiano.
- **Restauro voce** rifatto: una rete neurale addestrata per questo programma toglie rumore, rimbombo ed eco e ricostruisce le frequenze mancanti. Latenza 31 ms invece di 63. I picchi in uscita non superano mai -0,3 dBFS (o quelli dell'ingresso, se piu' alti). Nelle 13 prove di voce rovinata l'errore medio passa da 4,5 a 3,9 dB; e' leggermente peggiore di prima (0,1-0,4 dB) con banda dei medi persa, solo rumore, solo eco e picchi tagliati. I comandi sono gli stessi, ma le sessioni salvate con questo effetto suoneranno diverse.
- **Equilibrio tonale**: finestra e comandi rifatti; le sessioni salvate suonano come prima.
- Nuovo effetto integrato **Voce a scatti (glitch)**, latenza zero (guid `bq-voice-glitch`):
  - scegli uno schema pronto a sinistra e parla: i blocchi sulla linea del tempo colpiscono la voce a tempo. Trascina sul vuoto per aggiungere, il blocco per spostarlo, i bordi per allungarlo, Ctrl+trascina per copiarlo, doppio clic o Canc per toglierlo, rotella per la quantità, Ctrl+Z per annullare;
  - quattro piste che possono sovrapporsi: la voce le attraversa dall'alto in basso;
  - effetti: Ripeti, Nastro, Rovescio, Rimescola, Allunga, Tono, Robot, Metallo, Graffio, Taglia, Sgrana, Distorci, Filtro, Eco, Casuale. Ogni blocco ha i suoi comandi;
  - tasti dal vivo: tieni premuto per far scattare un effetto, subito o a tempo. "Aspetta la voce": un blocco che cade nel silenzio parte con la prima parola;
  - ritmo ai BPM scelti (anche con Tap), da capo a ogni frase, oppure un blocco a ogni sillaba;
  - 8 scene cambiabili mentre suona, "Genera" e "Cambia un po'", Quanto (quanti blocchi suonano), Varia (cambi a ogni giro) e Seme (stesso numero = stesso risultato);
  - prove: `--test-dsp` (solo questo effetto con `BQ_DSP_ONLY=glitch`), `--test-interaction "log.txt" fx19`.

## Novita' 1.2.0

- Nuovo effetto integrato **Restauro voce**, per le voci registrate male (telefono, Zoom/Discord, audio a 8 kHz, microfono economico, eco, picchi distorti):
  - capisce da solo quali frequenze mancano e le ricrea dalla voce stessa: bassi attenuati riportati su (se la voce vera c'e' ancora sopra il rumore) e quelli spariti rigenerati dalle armoniche (solo sopra la nota fondamentale), bande dei medi sparite riempite, alti ricostruiti fino a 20 kHz;
  - confrontato con dxRevive Pro sulle stesse voci: piu' vicino alla voce di studio originale in 11 casi su 13 (tabella di allora nel README della 1.2.0);
  - toglie il rumore (DeepFilterNet 3) e ricostruisce i picchi tagliati; una voce gia' pulita esce invariata;
  - algoritmi Studio, Naturale, Delicata e Solo ricostruzione; Mix generale e per bassi, medi e alti; spettro prima/dopo nella finestra.
- Prova a scatola chiusa del restauro: `--test-plugin "sessione" "interno:bq-voice-restore" "log.txt" restauro "voce.wav"` con `BQ_DEGRADE` (telefono, zoom, lp4k, mic, codec, buco, rumore, eco, clip, fondo). Al posto di `interno:...` si puo' dare `file:percorso\del\plugin.vst3` per provare nello stesso modo un plugin esterno.
- Altri cinque effetti integrati (ora sono 18):
  - **Vocoder intelligente**: accordi costruiti dalla voce stessa nella tonalita' scelta, senza portante esterna, latenza zero;
  - **Colore retro**: colore lo-fi a moduli (rumore, oscillazione, distorsione, digitale, spazio, perdita, eco), 1,3 ms;
  - **Controllo bassi**: compressore della banda bassa ed enhancer armonico, latenza zero;
  - **Pulisci voce**: riduzione rumore a 6 bande, latenza zero;
  - **Equilibrio tonale**: bilanciamento tonale adattivo, 64 campioni (1,3 ms a 48 kHz).
- **Effetti integrati: comandi senza click**: muovere una manopola, un menu o un pulsante non produce piu' scatti nell'audio, con qualsiasi buffer. A comandi fermi il suono non cambia, tranne le correzioni qui sotto.
  - `"BACKQUALIZER.exe" --test-fx-audit "risultato.txt" ["nome effetto"]`: muove tutti i comandi di ogni effetto e segnala click, NaN, ritardo dichiarato diverso da quello vero e CPU.
  - Compressore a banda singola: "Rilevatore pulito" (niente distorsione sui bassi, riduzione esatta). I progetti salvati prima restano col rilevatore classico.
  - Limitatore rigido: "Picco effettivo" tiene davvero i picchi tra un campione e l'altro (a latenza zero solo in parte).
  - Compressore di banda: filtro corretto con bande strette o riduzioni profonde. Voce profonda: voci sotto 80 Hz non piu' ruvide, acuti puliti.
  - Riduzione rumore: conversione di frequenza pulita a 44,1 e 96 kHz; motore spettrale piu' delicato con la voce.
  - Equilibrio tonale: circa un quinto della CPU di prima.
- **Finestre degli effetti**: misure IN e OUT vere (sinistra e destra, dB, picco tenuto, rosso oltre 0 dB, clic per azzerare), barre continue e fluide, nomi delle manopole leggibili sotto l'anello.
- **Grafica rifatta** (stesso suono): finestre degli effetti nello stile della finestra principale (notte viola, vetro scuro, arancio), manopole con anello continuo, numeri nitidi, comandi raggruppati in riquadri; finestra principale piu' ordinata (scala in dB nell'analizzatore, catena effetti piu' leggera, niente testi tagliati); impostazioni audio, elenco plugin, messaggi e menu nello stesso stile.
  - `"BACKQUALIZER.exe" --test-dialogs "cartella"`: fotografa finestre secondarie, menu e messaggi con dati finti.
- **Interfaccia: la luce e' il segnale** (stesso suono). Arancio = quello che regoli, viola = quello che il programma misura, rosso solo per clip e muto. In silenzio tutto e' calmo.
  - Finestre degli effetti: accensione, confronto **A/B** (clic destro: copia sull'altro), **Reset** annullabile. Clic su un numero per scrivere il valore ("2k5", "-12 dB"); Maiusc mentre trascini = regolazione fine. Puntatore con frequenza e dB sullo spettro. Posizione della finestra ricordata.
  - Colonne: clic sul valore di fader e pan per scriverlo; tacca a 0 dB.
  - Catena effetti: ogni scheda mostra la curva vera, la riduzione, la nota, CPU e latenza. Analizzatore: frequenza, nota e dB sotto il puntatore, pulsante "Picchi".
  - Equalizzatore: il punto non salta quando lo prendi di lato; doppio clic accende anche le bande spente. Esc chiude le finestre secondarie, Invio = Salva.
  - Animazioni spente se lo sono in Windows ("Effetti di animazione").
  - `"BACKQUALIZER.exe" --test-interaction "risultato.txt" ["parti"]`: prova i comandi con mouse e tastiera finti. `--test-strips "cartella"`: prova le colonne.
- **Interfaccia rifinita** (stesso suono): grafici degli effetti con lo stesso riquadro (legenda, frequenze e dB fuori dal disegno), un nome solo per ogni comando ("Uscita", "Mix", "Riduzione massima"), accenti veri, suggerimento su ogni comando, menu di aggiunta raggruppato. Con tante tracce e finestra larga l'analizzatore scende in basso a destra.
- **Consumi in secondo piano**: finestra coperta, ridotta a icona, nella tray, su un altro desktop, con schermo spento o PC bloccato = niente disegno e niente GPU; finestra che si vede = fotogrammi pieni, anche se stai usando un altro programma; in silenzio non si ridisegna. L'audio non cambia mai (`WindowActivity.h`).
  - `"BACKQUALIZER.exe" --test-background "risultato.txt" ["filtro"]`: misura CPU e GPU nei vari stati. Va fatta con lo schermo acceso.
  - Risolta una caduta rara con la scheda grafica sotto sforzo (`CachedImage.h`: niente rilettura delle immagini dalla GPU).
- **Una finestra di effetto alla volta**: aprire un effetto chiude la finestra di quello di prima (anche plugin esterni e altre tracce). Ognuna si riapre dove l'avevi lasciata.

## Novita' 1.1.0

- Grafica piu' moderna e leggibile (carattere Segoe UI, contrasti piu' alti, anello giallo sul controllo selezionato da tastiera, nomi leggibili dai lettori di schermo).
- Equalizer APO si trova ora in Preset... -> Equalizer APO.
- Clic sull'indicatore CPU/latenza: latenza di ogni plugin (clic su un plugin per aprirlo).
- Limitatore rigido: opzione "Latenza zero".
- Avvio con Windows (nella tray): dal menu dell'icona nella tray o in Audio...
- Un progetto nuovo parte con una sola traccia.
- Cavo virtuale e dispositivi aggiuntivi: l'audio viene ricampionato di pochissimo per seguire l'orologio dell'altra scheda. La latenza resta bassa e costante (nei test circa 6-12 ms invece di 13-65) e non si sentono piu' click quando gli orologi si allontanano.
- EQ parametrico: accendere una banda o trascinare un punto non fa piu' click.
- Equalizer APO: mentre cambi la configurazione l'EQ non salta piu' nessun blocco.
- Motore: meno lavoro per ogni traccia a ogni blocco.
- Autotest DSP senza scheda audio: `"BACKQUALIZER.exe" --test-dsp "log.txt"` (deriva del cavo, click dell'EQ, CPU). Le modalita' `--test-...` funzionano anche con il programma gia' aperto.
- Tracce mute: gli effetti finiscono di svuotarsi (riverberi, delay, look-ahead) e poi si fermano. Togliendo il mute non riparte un pezzo di audio vecchio.
- Interfaccia piu' leggera:
  - meter e finestre degli effetti integrati si ridisegnano solo quando cambia qualcosa di visibile;
  - con la finestra nella tray l'interfaccia quasi non lavora.
- Equalizer APO: "Importa..." apre di nuovo la cartella `C:\Program Files\EqualizerAPO\config` (prima il percorso era sbagliato).
- Autotest grafico: `"BACKQUALIZER.exe" --test-ui "cartella" ["riferimento"]` salva meter ed editor in PNG e, se indichi una cartella di riferimento, li confronta pixel per pixel.
- Aspetto "terminale": fondo nero, testi bianchi in carattere monospazio (Consolas), angoli vivi, bordi sottili grigi. Vale anche per le finestre degli effetti integrati.
- Finestra principale piu' compatta: barra in alto da 38 pixel, tracce alte 54 invece di 100 (circa il doppio delle tracce visibili), barra di stato da 22.
- Finestra principale ridisegnata:
  - barra in alto a gruppi con icone: file | "+ Traccia" in evidenza | Audio, Plugin, Preset | Test L/R e zoom. Nelle finestre strette i pulsanti dei file mostrano solo l'icona;
  - barra di stato in basso: scheda audio a sinistra; CPU, latenza e controllo L/R a destra, con un pallino colorato (verde/giallo/rosso). Il clic apre ancora il dettaglio della latenza;
  - se non c'e' una scheda audio attiva compare una striscia di avviso con "Configura audio";
  - tracce piu' ordinate: nome con IN e OUT affiancati sotto, M / S / MONO in fila (M rosso, S giallo), un solo meter sotto il fader;
  - tracce mute (o escluse dal solo): oscurate, con l'etichetta MUTA o ESCLUSA accanto al nome;
  - effetti visibili anche con l'elenco chiuso, come "chip" cliccabili. Clic apre l'effetto, clic destro le opzioni, pallino verde se acceso e grigio se spento, "+N" se non ci stanno tutti;
  - "Aggiungi traccia" in fondo all'elenco;
  - l'icona per eliminare la traccia e' un cestino e diventa rossa al passaggio del mouse;
  - scorciatoie: Ctrl+N nuovo, Ctrl+O apri, Ctrl+S salva, Ctrl+Maiusc+S salva come, Ctrl+T nuova traccia, Ctrl+Z annulla, Ctrl+Y ripeti, Ctrl+L blocca, Ctrl+E nuovo effetto sulla traccia selezionata.
- Anteprima della finestra principale senza scheda audio: `"BACKQUALIZER.exe" --test-screens "cartella"` salva i PNG a 1500, 1150 e 800 pixel di larghezza.
- Eliminare una traccia o un effetto non chiede piu' conferma: per 8 secondi compare "Annulla" (anche Ctrl+Z). La traccia o l'effetto tornano esattamente com'erano, senza ricaricare i plugin.
- Progetto modificato: nella barra di stato il nome del progetto con "* modificato" (anche nel titolo della finestra). Nuovo e Apri chiedono se salvare solo se ci sono modifiche. Contano anche i parametri cambiati dentro i plugin.
- Tastiera: clic su una traccia per selezionarla (bordo bianco), poi frecce su/giu' per cambiare traccia, M mute, S solo, Canc elimina, Esc toglie la selezione, Ctrl+E aggiunge un effetto, Ctrl+Z annulla. I clic su pulsanti e menu della traccia non "rubano" piu' la tastiera (le frecce non cambiano per sbaglio l'ingresso o l'uscita).
- Effetti: nell'elenco aperto si riordinano trascinandoli in su o in giu'.
- Menu ingresso/uscita stretti: il nome finisce con "..." invece di essere schiacciato; il nome completo e' nel tooltip.
- Meter: quando il picco tocca 0 dB il valore diventa rosso per circa 1,5 secondi e poi torna a seguire il segnale. Il meter del master e' piu' grande.
- Finestre piccole: l'interfaccia non scende sotto l'85% dello zoom; se non ci sta compare una barra di scorrimento orizzontale (anche Maiusc + rotella).
- Sorgente: MainComponent e' ora un file di compilazione separato (MainComponent.cpp), compilato in parallelo con Main.cpp.
- Misura dell'avvio: `"BACKQUALIZER.exe" --test-startup "progetto.bmlive" "risultato.txt"` dice quanto impiega ogni plugin a caricarsi (senza aprire la scheda audio).
- **Effetti integrati** (funzionano subito, anche senza nessun plugin installato): nel menu "+ Effetto" sono in cima, i plugin VST/VST3 sono nel sottomenu. Oltre a EQ parametrico, limitatore rigido, dinamiche, compressore a banda singola ed Equalizer APO ci sono:
  - **Allargamento stereo**: larghezza 0-200% (0% = mono, 100% = invariato), bassi in mono sotto una frequenza scelta, guadagno, misuratore di correlazione L/R (rosso se la fase si inverte);
  - **Compressore multibanda**: 3 bande con incroci Linkwitz-Riley (a riposo la somma delle bande e' identica all'ingresso), soglia, rapporto, attacco, rilascio, guadagno ed esclusione per banda, riduzione visibile per ogni banda;
  - **De-esser**: frequenza, soglia, riduzione massima, modo "solo sibilanti" (abbassa solo le alte quando c'e' una "s") o "tutto il segnale", ascolto delle sole sibilanti per trovare la frequenza;
  - **Riduzione rumore** con due motori: **DeepFilterNet 3** (qualita' migliore, circa 15% di un core in stereo) e **RNNoise** (leggerissimo, circa 3%). Intensita': leggera (-6 dB), media (-12), forte (-18), molto forte (-30), massima. Canali stereo o mono (meta' CPU). Latenza fissa 40 ms con entrambi i motori (cambiando motore l'allineamento non cambia); a 44,1 kHz l'audio viene convertito a 48 kHz e ritorno.
- Meter a 60 aggiornamenti al secondo (prima 30): piu' fluidi. La linea bianca sottile sul meter e' il livello medio (RMS), cioe' il volume percepito; le barre restano il picco.
- Salvataggio automatico della sessione: se cambia qualcosa viene salvata al massimo ogni 90 secondi (oltre che alla chiusura), cosi' un blocco del PC non fa perdere il lavoro.
- Cambio di preset della traccia con dissolvenza incrociata di 60 ms: niente click (nel test il salto passa da 28,7 volte il normale a 1,0).
- **Blocca** (in alto a destra, o Ctrl+L): modalita' live, restano attivi solo mute, solo, volume e menu dei preset; tutto il resto e' spento e oscurato (anche Canc, trascinamento di file e le scorciatoie con Ctrl, tranne Ctrl+S). Lo stato resta al riavvio.
- CPU per plugin: nel pannello della latenza (clic su CPU/latenza in basso) ogni plugin mostra la parte del tempo di ogni blocco audio che usa, media e massima; in rosso oltre il 50%.
- **Annulla e Ripeti a piu' livelli** (Ctrl+Z, Ctrl+Y o Ctrl+Maiusc+Z, fino a 200 passi): volume e pan (un trascinamento = un passo), mute, solo, mono, nome, spostamento di tracce ed effetti, accensione degli effetti, aggiunta ed eliminazione di tracce ed effetti, cambio preset e "Svuota catena". La barra di stato dice cosa e' stato annullato. Aprire o creare un progetto azzera la cronologia. Non si annullano i cambi di ingresso/uscita e le regolazioni dentro i plugin.
- Protezione dai crash dei plugin: se un plugin va in crash mentre elabora l'audio (es. accesso a memoria non valida) viene escluso, l'audio continua e compare un avviso. Per riusarlo va rimosso e aggiunto di nuovo. Non protegge da plugin che si bloccano in un ciclo infinito o che rovinano la memoria senza andare in crash: per quello servirebbe far girare ogni plugin in un processo separato.
- Compilazione di sviluppo senza LTO: `cmake -B build-dev -DBQ_DEV=ON` poi `cmake --build build-dev --config Release`. Una modifica a MainComponent.cpp si ricompila in circa 9 secondi invece di 26 (l'exe e' un po' piu' lento: per i live usare la build normale).
- Librerie della riduzione rumore in `ThirdParty/`: RNNoise 0.2 (BSD-3, sorgenti C con il modello) e DeepFilterNet 3 (MIT/Apache, libreria statica con il modello incorporato, ricompilabile con le istruzioni in `ThirdParty/DeepFilterNet/LEGGIMI_BACKMULTITRACK.txt`). Se mancano, l'effetto passa l'audio invariato e lo dice.
- `--test-dsp` controlla anche: dissolvenza del cambio preset, protezione dai crash, effetti nuovi (mono perfetto a 0%, multibanda neutro a 0 dB, de-esser, intensita' e latenza reale della riduzione rumore) e la loro CPU. `--test-screens` salva anche `main_bloccato.png` e `annulla.txt` (prova di annulla/ripeti a piu' livelli).
- **Piu' core**: quando ci sono almeno due tracce pesanti (es. riduzione rumore, tanti plugin) le tracce vengono elaborate contemporaneamente su piu' core (fino a 4 core in aiuto). Si attiva e si disattiva da solo in base al carico; il risultato e' identico bit per bit. Nella barra di stato compare "xN" accanto alla CPU. Si puo' spegnere in Audio... ("Usa piu' core per le tracce pesanti") se un plugin da' problemi. Nel test con 6 tracce di DeepFilterNet la CPU passa dal 78% al 34% del tempo reale; con 6 tracce di 40 compressori multibanda dal 57% al 19%.
- Riduzione rumore: i canali e le tracce non calcolano piu' il blocco da 10 ms tutti nello stesso istante (sfasati di 0, 160 o 320 campioni, senza cambiare la latenza ne' l'allineamento L/R). Con 6 tracce di DeepFilterNet e buffer da 256 il blocco peggiore scende da 12,3 a circa 4-5,7 ms: niente piu' buchi nell'audio.
- De-esser: in modo "solo sibilanti" usa uno scaffale sulle alte che segue la riduzione, cosi' toglie davvero quanto indicato (10 dB impostati: -8,9 dB a 7 kHz, prima -4,9); "Ascolta" fa sentire la banda delle sibilanti.
- Meter piu' leggeri da disegnare (circa -28%): segmenti a coordinate intere e scala dei dB disegnata una volta sola in un'immagine.
- `--test-dsp` misura anche piu' core contro un core; `--test-screens` salva `prestazioni.txt` (costo del timer, del ridisegno completo e di un meter).
- **Avvio progressivo**: la finestra compare subito e i plugin dell'ultima sessione si caricano uno alla volta (stato nella barra in basso: "Caricamento plugin 3/20..."). Le tracce restano mute finche' la loro catena non e' completa, cosi' non esce mai audio senza effetti. Sulla sessione di prova la finestra e' utilizzabile dopo circa 0,1 s invece di 0,7 s. Salvare, cambiare preset, aggiungere un effetto o eliminare una traccia completano prima il caricamento: non si salva mai una sessione a meta'.
- **Buchi nell'audio**: ogni blocco che richiede piu' del 95% del tempo disponibile viene contato, insieme alle interruzioni segnalate dal driver (dove il driver le fornisce, es. ASIO). Per 10 secondi la CPU nella barra di stato diventa rossa con "! N buchi". Nel pannello della latenza: numero di blocchi lenti, blocco piu' pesante, interruzioni del driver e "Azzera i contatori".
- Compressore multibanda: **ginocchio morbido** (knee, 0-24 dB, predefinito 6) e **look-ahead** (0-10 ms, predefinito 0). Con 5 ms un colpo improvviso esce a -10,9 dBFS invece di -7,2; il ritardo aggiunto e' indicato come latenza del plugin.
- `--test-startup` misura anche l'avvio progressivo; `--test-screens` salva `avvio.txt` (riapertura progressiva identica a quella normale).
- **Tracce in colonne** (come un mixer): ogni traccia e' una colonna stretta con nome, ingresso/uscita, M/S/MONO, preset, effetti uno sotto l'altro, pan, fader e meter verticali. Il master e' una colonna fissa a destra; se le tracce non ci stanno si scorre in orizzontale. La finestra puo' essere molto piu' stretta (minimo di progetto 760x520): sotto i 980 px la barra in alto mostra solo le icone.
- **Barra del titolo nera** con testo bianco (anche nelle finestre dei plugin), su Windows 11; su Windows 10 tema scuro di sistema.
- **Tracce in pausa nel silenzio** (Audio... > "Sospendi le tracce in silenzio", attivo di default): una traccia con ingresso sotto -120 dBFS e uscita sotto -90 dBFS da 2 secondi ferma i suoi plugin (etichetta "PAUSA") e riparte da sola al primo segnale, senza differenze nel suono. Escluse le tracce senza ingresso e quelle con strumenti/MIDI; ogni 250 ms la catena viene comunque controllata.
- **Riduzione rumore congelata nel silenzio**: con l'ingresso muto il motore non calcola nulla (CPU da circa 11% a 0,5% per istanza) e riparte con lo stesso ritardo.
- **Pannello latenza**: tipo di driver e consiglio per passare a "Windows Audio (Low Latency Mode)", ASIO o modalita' esclusiva (con ritorno automatico al driver di prima se non funziona); in evidenza il plugin che ritarda di piu'.
- **Colonne strette** (menu dello zoom): colonne da 112 px, circa il 40% di tracce in piu' nella finestra.
- **De-esser professionale**: rilevamento intelligente che confronta le "s" con il resto della voce (stessa riduzione a qualsiasi volume: sussurro o urlo, senza regolare la soglia), banda delle sibilanti con inizio e fine regolabili (l'"aria" sopra resta intatta), separazione con filtro FIR a fase lineare (senza sibilanti l'uscita e' identica all'ingresso), look-ahead di 2 ms per prendere anche l'attacco delle "s", "Ascolta cosa viene tolto" e indicatore delle sibilanti rispetto alla soglia. Resta il rilevamento classico a soglia fissa. Latenza 2 ms, CPU circa 0,7% di un core.
- **Riduzione rumore, terzo motore "Spettrale"** (OM-LSA con stima automatica del rumore): non e' addestrato sul parlato, quindi rispetta musica, canto e strumenti (un accordo tenuto resta a -0,7 dB, mentre DeepFilterNet lo toglie come fosse rumore) e toglie fino a circa 30 dB di fruscio. Le note tenute sono protette dalla stima del rumore. Stessa latenza degli altri motori.
- Riduzione rumore: **Pulizia extra** (post-filtro di DeepFilterNet) e **Silenzio pause** (espansore sul fondo residuo, fino a -30 dB in piu' quando non si parla; per la voce parlata).
- Riduzione rumore piu' leggera da aprire: si crea solo il motore scelto (e il secondo canale solo in stereo). Con RNNoise o Spettrale un'istanza si crea in meno di 1 ms con meno di 2 MB (prima circa 400 ms e 22 MB); DeepFilterNet in mono meta' tempo e memoria. Lo spettrale resta sempre pronto come riserva mentre si cambia motore, cosi' la latenza non cambia. Se un modello non si carica non si riprova di continuo.
- La riduzione rumore avvisa quando L e R sono identici (microfono duplicato): con Canali = Mono si usa meta' CPU e memoria con lo stesso risultato.
- Motore spettrale con meta' CPU (circa 2,2% di un core in stereo), stesso risultato.
- De-esser: a riposo (senza sibilanti) circa 0,12% di CPU invece di 0,7%; filtro simmetrico piu' veloce quando interviene (0,37%).
- `--test-dsp` scrive `dsp-avanzamento.txt` accanto all'exe (ultimo test iniziato) e misura tempo e memoria di creazione della riduzione rumore.
- **Riduzione rumore con meno latenza**: ogni motore ha il suo ritardo invece di essere allineato al piu' lento: DeepFilterNet 40 ms, RNNoise 30 ms, Spettrale 20 ms (passi da 5 ms invece di 10). Cambiando motore la latenza della traccia cambia (si sente un piccolo salto solo in quel momento).
- **Mono automatico** nella riduzione rumore: con L e R identici da 1 secondo (microfono duplicato su due canali) si elabora un canale solo, con meta' CPU, e lo si copia sull'altro; quando tornano diversi il canale destro riparte dallo stesso punto con una sfumatura, senza salti. Avviso nell'editor ("elaborati una volta sola").
- `--test-startup` misura anche la memoria e la CPU di ogni plugin della sessione con audio simulato (tutte le tracce suonano, anche quelle mute) e mostra la latenza di ciascun plugin.
- **Voce profonda** (nuovo effetto integrato): clone di ERA 5 Voice Deepener ricavato dalle misure, con latenza 17 ms invece di 95 ms (poi ridotta a 13,7 ms, vedi sotto).
  - Intonazione: -Intensita' x 1 semitono (formanti comprese), con testine a giunte sincronizzate al periodo della voce: il ritardo oscilla attorno a un valore costante, quello dichiarato.
  - Livellamento a 3 bande (incroci Linkwitz-Riley a 475 Hz e 5 kHz): ogni banda segue il proprio livello con rapporto basso e senza soglia; la banda bassa riceve piu' guadagno ("voce piu' piena"). Tabelle per modalita' (Normale / Incisiva = Normal / Punchy) e intensita'.
  - Limitatore d'uscita con look-ahead 1 ms.
  - Scarto da ERA 5 misurato: 0,3 dB medi su toni, rumore e livelli; su voce vera ogni banda entro +-0,5 dB e scarto nel tempo pari a quello di ERA 5 con se stesso.
- **Compressore di banda** (nuovo effetto integrato): copia di Pro-MB (banda singola, modo Dynamic Phase) ricavata dalle misure, con latenza 2 ms (look-ahead + 1 ms di anticipo, come fa Pro-MB grazie alla sua latenza globale) invece di 20 ms. I valori predefiniti sono quelli della traccia Microfono (158-632 Hz, soglia -24,39 dB, range 6 dB, 4:1, knee 24 dB, attacco/rilascio 20%, look-ahead 1 ms).
  - Rilevatore: picco quasi reale (campione + tre punti interpolati) della banda, massimo scorrevole su circa 2 ms, spinta d'attacco sopra +20 dB, attacco a un polo e rilascio a due stadi dipendente dal programma. Riduzione anticipata di 2 ms con rampa di 1 ms. Tempi tarati sulla riduzione istantanea di Pro-MB (voce a -30/-24/-12 dBFS e raffiche di tono), pesando l'errore con l'energia del segnale: residuo sull'audio -42/-50 dB sotto il segnale.
  - Banda: passa-alto x passa-basso Linkwitz-Riley 24 dB/ottava. Il guadagno e' applicato con un EQ dinamico a fase minima di modulo 1 + (g - 1)|H|, quindi a riposo il segnale passa intatto e la fase cambia solo mentre comprime (come Pro-MB: scarto di fase misurato 0,05 gradi). La tabella dei coefficienti si ricalcola per fattorizzazione spettrale quando cambiano gli incroci.
  - Curva statica: 720 curve misurate (knee x range x rapporto) in `DynamicBandCurves.h`, interpolate. Scarto medio da Pro-MB 0,014 dB su 15 frequenze x 25 livelli.
  - Tempi: attacco a un polo e rilascio a due poli, tabelle % -> ms misurate. Rilevatore di picco sulla banda.
  - Su voce vera (prova.mp3, da -30 a -12 dBFS) la quantita' di compressione coincide entro 0,1-0,4 dB. Lo scarto residuo e' 35-38 dB sotto il segnale (circa quanto cambia Pro-MB passando da attacco 20% a 25%). Resta sugli attacchi: il rilevatore di Pro-MB lavora senza il ritardo di gruppo del filtro di banda, perche' ha 20 ms di latenza.
- Nuvolette di spiegazione anche nelle finestre degli effetti integrati (mouse fermo mezzo secondo su un comando).
- **Correzione intonazione (autotune)** (nuovo effetto integrato): porta la voce sulla nota della scala con la latenza di 6-12 ms secondo la gamma della voce (Media: 9,1 ms; Auto-Tune Pro 55,6 ms, MetaTune Low Latency 7,2 ms). Comandi come MetaTune e Auto-Tune: tonalita' (es. Bb minor = A# / Bb + Minore, A# major = A# / Bb + Maggiore), 14 scale (cromatica, maggiore, minore naturale/armonica/melodica, maggiore armonica, pentatoniche, blues, modi), Retune speed da -3 a 400 ms (0 = istantaneo; negativo = istantaneo con un piccolo scatto oltre la nota), Sustain da -100 a +100 (negativo: sulle note tenute passa il vibrato naturale e si corregge solo l'intonazione media; positivo: ancora piu' piatto), Amount, Note stabilizer (niente salti quando la voce oscilla tra due note), Tolleranza in cent (come Flex-Tune), Riferimento La, gamma della voce; scala personalizzata con le note attivabili una per una (tasti C...B, come MetaTune), correzioni fino a un'ottava, Doubler (mix e ampiezza). L'intonazione e' rilevata con YIN (finestra di due periodi, aggiornata ogni 1,33 ms) e spostata nel tempo con giunte di un periodo dove il segnale combacia, senza FFT. Confronto con MetaTune e Auto-Tune Pro sugli stessi segnali (attacco, cambio nota, glissando, vibrato, sustain): 2-9 cent di differenza nell'andamento dell'intonazione; sulla voce vera note centrate un po' meglio di MetaTune Low Latency, uscita piu' pulita.
- `--test-plugin "sessione" "nome" "risultato.txt" [dettagli | confronta | bande | mappa | mappa-nostro | impulso | voce "file audio" [tempi]]`: analisi a scatola chiusa di un plugin della sessione e confronto con "Voce profonda".
  - Modi per compressori: `dinamica ["indice=valore,..."]` (curva statica per frequenza e livello, salti di livello, fase, due toni, rumore; valore normalizzato o `@reale`; `f=Hz`, `solo=1`, `fase=1`), `curve` (griglia knee x range x rapporto), `voce-dinamica "file audio"` (plugin della sessione contro il nostro Compressore di banda su voce vera), `voce-stereo "file audio"` (riduzione istantanea di entrambi: voce a sinistra, tono debole a destra col collegamento stereo; scrive `grs.f32` in `BQ_OUTDIR`, livello con `BQ_LEVEL`), `voce-uscita "file audio"` (ingresso e uscita allineati in `x.f32`/`y.f32`), `intonazione ["file audio"]` (parametri da `BQ_SET`, "indice=valore" separati da ";", `@` = valore reale; senza file legge le frequenze da `BQ_PITCHFILE`, una ogni ms; scrive `x.f32`/`y.f32` e l'intonazione di ingresso e uscita `fx.f32`/`fy.f32` ogni 2,5 ms; `BQ_MAP=i,j` elenca i valori dei parametri). Nome `interno:<guid>` = un nostro effetto integrato invece di un plugin della sessione.
- **Robustezza** (code review completa):
  - campioni NaN/Inf emessi da un plugin azzerati subito (contatore per plugin), meter sempre validi;
  - multi-core: se un thread di supporto si ferma, il thread audio finisce lui il lavoro e per un po' resta su un solo core;
  - protezione crash anche su preparazione e caricamento dello stato dei plugin; un plugin bloccato resta escluso (non salvato come spento) e la sua latenza non conta;
  - aprire un file corrotto non interrompe il caricamento della sessione in corso; le modifiche alle catene aspettano la fine del caricamento progressivo;
  - preset `.bmpreset` con intestazione (formato + plugin), verificata in lettura; i vecchi senza intestazione si caricano solo sul plugin giusto;
  - Equalizer APO: i file `Include:` vengono salvati nel progetto, cambio configurazione senza click;
  - annullabili anche instradamenti, import di catene e di file APO.
- **Trascinamento degli effetti**: si trascina un effetto (riga o chip) per cambiarne l'ordine o spostarlo su un'altra traccia o sul master; una linea mostra dove arrivera', Esc annulla, Annulla/Ripeti funzionano. Bloccato: niente trascinamento.
- **Latenze piu' basse degli effetti integrati**: Voce profonda 13,7 ms (prima 17,2, stessa somiglianza a ERA 5), riduzione rumore spettrale 20 ms (prima 25), Limitatore rigido con look-ahead da 0,5 ms e predefinito 1,5 ms (prima minimo 5 ms; nei .sesx di Audition i valori sotto 5 ms diventano 5). RNNoise (30 ms) e DeepFilterNet (40 ms) hanno l'anticipo fissato dai modelli addestrati; il De-esser (2 ms) usa un filtro a fase lineare per non colorare la voce.
- Riferimenti del test grafico nella cartella `Test/riferimenti-ui`: `"BACKQUALIZER.exe" --test-ui "cartella" "Test/riferimenti-ui"` confronta pixel per pixel. `--test-screens` salva anche `main_azioni.png` e `main_annullato.png` (selezione, clip, Annulla).
