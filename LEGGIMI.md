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
- Autotest di un plugin: `"BACKQUALIZER.exe" --test-plugin "percorso\plugin.vst3" "log.txt"`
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

## Novita' 1.0.2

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
  - scorciatoie: Ctrl+N nuovo, Ctrl+O apri, Ctrl+S salva, Ctrl+Maiusc+S salva come, Ctrl+T nuova traccia, Ctrl+Z annulla, Ctrl+E nuovo effetto sulla traccia selezionata.
- Anteprima della finestra principale senza scheda audio: `"BACKQUALIZER.exe" --test-screens "cartella"` salva i PNG a 1500, 1150 e 800 pixel di larghezza.
- Eliminare una traccia o un effetto non chiede piu' conferma: per 8 secondi compare "Annulla" (anche Ctrl+Z). La traccia o l'effetto tornano esattamente com'erano, senza ricaricare i plugin.
- Progetto modificato: nella barra di stato il nome del progetto con "* modificato" (anche nel titolo della finestra). Nuovo e Apri chiedono se salvare solo se ci sono modifiche. Contano anche i parametri cambiati dentro i plugin.
- Tastiera: clic su una traccia per selezionarla (bordo bianco), poi frecce su/giu' per cambiare traccia, M mute, S solo, Canc elimina, Esc toglie la selezione, Ctrl+E aggiunge un effetto, Ctrl+Z annulla. I clic su pulsanti e menu della traccia non "rubano" piu' la tastiera (le frecce non cambiano per sbaglio l'ingresso o l'uscita).
- Effetti: nell'elenco aperto si riordinano trascinandoli in su o in giu'.
- Menu ingresso/uscita stretti: il nome finisce con "..." invece di essere schiacciato; il nome completo e' nel tooltip.
- Meter: se un segnale tocca 0 dB il valore resta su sfondo rosso finche' non ci clicchi (cosi' vedi anche un clip avvenuto mentre non guardavi). Il meter del master e' piu' grande.
- Finestre piccole: l'interfaccia non scende sotto l'85% dello zoom; se non ci sta compare una barra di scorrimento orizzontale (anche Maiusc + rotella).
- Sorgente: MainComponent e' ora un file di compilazione separato (MainComponent.cpp), compilato in parallelo con Main.cpp.
- Misura dell'avvio: `"BACKQUALIZER.exe" --test-startup "progetto.bmlive" "risultato.txt"` dice quanto impiega ogni plugin a caricarsi (senza aprire la scheda audio).
- Riferimenti del test grafico nella cartella `Test/riferimenti-ui`: `"BACKQUALIZER.exe" --test-ui "cartella" "Test/riferimenti-ui"` confronta pixel per pixel. `--test-screens` salva anche `main_azioni.png` e `main_annullato.png` (selezione, clip, Annulla).
