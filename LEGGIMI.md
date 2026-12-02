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

- **Importa da Equalizer APO**: pulsante "EQ APO..." nella barra in alto.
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
