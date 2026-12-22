<p align="center">
  <img src="assets/backqualizer.png" alt="" width="200">
</p>

<h1 align="center">BACKQUALIZER</h1>

<p align="center">
  <a href="https://github.com/Spike848/BACKQUALIZER/releases/latest"><img src="https://img.shields.io/github/v/release/Spike848/BACKQUALIZER?style=flat-square&color=ff7a1a&label=versione" alt="versione"></a>
  <a href="#inizia"><img src="https://img.shields.io/badge/Windows-10%20%7C%2011-8b5cf6?style=flat-square" alt="Windows 10 / 11"></a>
  <img src="https://img.shields.io/badge/plugin-VST2%20%7C%20VST3-ff7a1a?style=flat-square" alt="VST2 e VST3">
  <img src="https://img.shields.io/badge/effetti%20integrati-18-8b5cf6?style=flat-square" alt="18 effetti integrati">
  <a href="LICENSE"><img src="https://img.shields.io/badge/licenza-AGPLv3-555555?style=flat-square" alt="licenza AGPLv3"></a>
</p>

<h3 align="center">La tua voce, in diretta, con il suono di uno studio.</h3>

<p align="center">
  Autotune in 9 millisecondi. Rumore cancellato dall'IA. Vocoder, compressori, EQ e tutti i tuoi plugin VST.<br>
  Dritto su <b>Discord</b>, <b>OBS</b> o nel gioco. Gratis, open source, senza installare niente.
</p>

<p align="center">
  <a href="https://github.com/Spike848/BACKQUALIZER/releases/latest/download/BACKQUALIZER.zip">
    <img src="assets/download.svg" alt="Scarica BACKQUALIZER per Windows" width="460">
  </a>
</p>

<p align="center">
  <img src="assets/gif/mixer.gif" alt="BACKQUALIZER in funzione: tracce in colonne con i meter, analizzatore di spettro al centro e catena effetti in basso" width="100%">
  <br>
  <sub><b>Arancio</b> è quello che regoli tu. <b>Viola</b> è quello che il programma sente. In silenzio, tutto si calma.</sub>
</p>

<table align="center">
  <tr>
    <td align="center" width="25%"><h3>9,1 ms</h3>autotune, contro i 55,6 di Auto-Tune Pro</td>
    <td align="center" width="25%"><h3>18</h3>effetti già dentro, pronti all'uso</td>
    <td align="center" width="25%"><h3>0,1 s</h3>e la finestra è pronta</td>
    <td align="center" width="25%"><h3>0</h3>driver da installare</td>
  </tr>
</table>

## Guardalo suonare

<table>
  <tr>
    <td width="50%" valign="top">
      <img src="assets/gif/autotune.gif" alt="Autotune in funzione: la nota cantata si accende sulla tastiera"><br>
      <b>Autotune</b><br>Dal ritocco invisibile al robot. Canti, vedi la nota, senti la correzione subito.
    </td>
    <td width="50%" valign="top">
      <img src="assets/gif/vocoder.gif" alt="Vocoder in funzione: accordi accesi sulla ruota delle note e sulla tastiera"><br>
      <b>Vocoder intelligente</b><br>Scegli la tonalità e la tua voce diventa un accordo. Nessun synth da collegare, latenza zero.
    </td>
  </tr>
  <tr>
    <td width="50%" valign="top">
      <img src="assets/gif/equalizzatore.gif" alt="Equalizzatore in funzione: curva arancio sopra lo spettro della voce"><br>
      <b>Equalizzatore parametrico</b><br>Trascini il punto sopra la tua voce vera. Latenza zero.
    </td>
    <td width="50%" valign="top">
      <img src="assets/gif/colore-retro.gif" alt="Colore retro in funzione: cassetta che gira e sette moduli lo-fi"><br>
      <b>Colore retro</b><br>Nastro, fruscio, oscillazione, eco. La cassetta gira per davvero.
    </td>
  </tr>
</table>

<p align="center"><sub>Riprese vere dell'app a 50 fotogrammi al secondo, con musica di prova. Dal vivo si muove a 60.</sub></p>

## Perché?

Equalizer APO è fantastico, ma si ferma all'equalizzazione. I programmi da studio fanno tutto, ma non sono pensati
per stare accesi tutto il giorno dietro a Discord.

BACKQUALIZER sta nel mezzo. Microfono dentro, catena di effetti, uscita dove vuoi tu, per esempio su un cavo audio
virtuale. È una normale app: estrai lo zip e parti. Quando la nascondi smette di disegnare e lascia la CPU al gioco;
l'audio continua.

## Misurato contro i plugin famosi

Gli effetti integrati sono stati tarati confrontandoli con i plugin di riferimento, segnale per segnale.
La differenza vera la fa la latenza: in diretta ogni millisecondo si sente.

<table>
  <tr><th>Effetto integrato</th><th>Confrontato con</th><th>Loro</th><th>BACKQUALIZER</th></tr>
  <tr><td><b>Correzione intonazione</b></td><td>Auto-Tune Pro</td><td>55,6 ms</td><td><b>9,1 ms</b> (6× meno)</td></tr>
  <tr><td><b>Voce profonda</b></td><td>ERA 5 Voice Deepener</td><td>95 ms</td><td><b>13,7 ms</b> (7× meno)</td></tr>
  <tr><td><b>Compressore di banda</b></td><td>Pro-MB (Dynamic Phase)</td><td>20 ms</td><td><b>2 ms</b> (10× meno)</td></tr>
</table>

<details>
<summary><b>Da dove vengono questi numeri</b></summary>

- **Autotune**: sugli stessi segnali (attacco, cambio nota, glissando, vibrato, sustain) l'andamento dell'intonazione resta entro 2-9 cent da MetaTune e Auto-Tune Pro, da retune speed −3 a 400 ms. Sulla voce vera, alle stesse impostazioni di MetaTune, le note risultano centrate un filo meglio e l'uscita ha meno della metà dei picchi di disturbo. MetaTune in modalità Low Latency dichiara 7,2 ms.
- **Voce profonda**: 0,3 dB di scarto medio da ERA 5 su toni, rumore e livelli; sulla voce vera ogni banda resta entro ±0,5 dB.
- **Compressore di banda**: curva statica entro 0,014 dB da Pro-MB in media (15 frequenze × 25 livelli); sulla voce la compressione coincide entro 0,1-0,4 dB.
- Latenze dichiarate dai plugin a 48 kHz. Tutto misurato con lo strumento di analisi incluso (`--test-plugin`).

</details>

## Effetti integrati

Funzionano subito, anche senza nessun plugin installato. Si aggiungono con **+ Effetto** e ognuno ha la sua finestra.
Fermando il mouse su un comando compare una nuvoletta che spiega cosa fa.

| | Effetto | A cosa serve | Latenza |
|---|---|---|---|
| ✨ | **Restauro voce** | Voce da telefono, Zoom o microfono scadente → voce da studio: toglie rumore ed eco, ricostruisce bassi, medi e alti mancanti | 63 ms |
| 🎤 | **Correzione intonazione (autotune)** | Porta la voce sulla nota giusta, dal naturale al robotico | 6-12 ms |
| 🧹 | **Riduzione rumore** | Via ventole, fruscio e tastiera: DeepFilterNet 3, RNNoise o spettrale | 20-40 ms |
| 🫧 | **Pulisci voce** | Riduzione rumore immediata per la voce in diretta | 0 |
| 🐍 | **De-esser** | Doma le "s" troppo taglienti, a qualsiasi volume | 2 ms |
| 📻 | **Voce profonda** | Voce più grave, piena e uniforme, da radio | 13,7 ms |
| 🤖 | **Vocoder intelligente** | La tua voce suona accordi nella tonalità della canzone, senza portante esterna | 0 |
| 📼 | **Colore retro** | Nastro, vinile e lo-fi: rumore, oscillazione, distorsione, eco | 1,3 ms |
| 🔊 | **Controllo bassi** | Bassi compatti e più presenti | 0 |
| ⚖️ | **Equilibrio tonale** | Bilancia da solo bassi, medi e alti mentre suoni | 1,3 ms |
| 🎯 | **Compressore di banda** | Comprime solo una fascia (es. il rimbombo 150-600 Hz) | 2 ms |
| 🎚️ | **Compressore multibanda** | Bassi, medi e alti compressi ognuno per conto suo | 0 |
| 📉 | **Compressore a banda singola** | Il compressore classico, compatibile Audition | 0 |
| 🚪 | **Dinamiche** | Gate, espansore, compressore e limitatore in uno, compatibile Audition | 0 |
| 🧱 | **Limitatore rigido** | Il volume non supera mai il livello scelto, compatibile Audition | 0,5-20 ms o zero |
| 〰️ | **Equalizzatore parametrico** | EQ a 5 bande più filtri e shelf, punti da trascinare | 0 |
| 📄 | **Equalizer APO** | Usa direttamente i tuoi file `.txt` di Equalizer APO | 0 |
| ↔️ | **Allargamento stereo** | Stereo più largo o più stretto, bassi in mono | 0 |

<table>
  <tr>
    <td width="50%" valign="top"><img src="assets/screenshots/multibanda.png" alt="Finestra del compressore multibanda"></td>
    <td width="50%" valign="top"><img src="assets/screenshots/equilibrio-tonale.png" alt="Finestra di Equilibrio tonale"></td>
  </tr>
  <tr>
    <td width="50%" valign="top"><img src="assets/screenshots/riduzione-rumore.png" alt="Finestra della riduzione rumore"></td>
    <td width="50%" valign="top"><img src="assets/screenshots/de-esser.png" alt="Finestra del de-esser"></td>
  </tr>
</table>

### Tutti i comandi, effetto per effetto

<details>
<summary><b>Restauro voce</b></summary>

Per le voci registrate male: telefono, Zoom/Discord, audio a 8 kHz, microfono economico, stanza con eco, picchi distorti.
Ascolta la voce per circa un secondo, capisce da sola quali frequenze mancano e le ricrea dalla voce stessa:

- **bassi**: se sotto il taglio la voce vera c'è ancora (attenuata da microfono o linea) viene riportata su lei stessa, finché resta sopra il rumore; quello che manca davvero viene rigenerato dalle armoniche, a tempo con la voce e solo sopra la sua nota fondamentale (niente rimbombo finto sulle voci acute);
- **medi**: le bande sparite (codec, microfoni con buchi) riempite con la struttura armonica delle bande vicine;
- **alti**: ricostruiti fino a 20 kHz al livello giusto per quella voce in quel momento (anche le "s" tornano brillanti).

Il rumore lo toglie DeepFilterNet 3, i picchi tagliati vengono ricostruiti. Una voce già pulita esce invariata.

| Comando | Cosa fa |
|---|---|
| Algoritmo | **Studio**: pulizia completa e timbro da voce registrata in studio. **Naturale**: pulizia e ricostruzione, timbro originale. **Delicata**: pulizia leggera, resta un po' di ambiente. **Solo ricostruzione**: niente pulizia, solo frequenze mancanti e timbro. |
| Mix | Quanto restauro: 0% = originale, 100% = tutto restaurato. |
| Mix bassi / medi / alti | Quanto restauro in ogni fascia, in proporzione al Mix (es. alti ricostruiti ma medi originali). |
| Incrocio bassi/medi, medi/alti | Dove finiscono le tre fasce dei Mix per banda. |
| Guadagno di input / output | Volume prima e dopo il restauro. |

Sotto c'è lo spettro: area piena = voce originale, linea = voce restaurata.

Misurato su 6 voci registrate in studio (dataset EARS, 48 kHz), rovinate apposta e poi restaurate, contro **dxRevive Pro 1.2.8**
(Accentize, algoritmo Studio 3, Mix 100%) sulle stesse identiche voci. Il numero è la differenza media dalla voce di studio originale,
in dB per banda e per finestra (più basso è meglio). In modalità Studio entrambi cambiano anche il timbro verso quello "da studio",
per questo una voce già pulita non esce a 0.

| Voce rovinata da | Prima | dxRevive Pro | **Restauro voce** |
|---|---|---|---|
| Niente (voce già pulita) | 0 | 4,4 | **2,1** |
| Telefono (300-3400 Hz), fondo di rumore realistico | 11,1 | 6,6 | **6,1** |
| Telefono con rumore di fondo | 10,9 | 7,4 | **6,6** |
| Zoom (fino a 7 kHz) | 2,3 | 4,6 | **3,9** |
| Audio a 8 kHz | 2,0 | 4,9 | **2,8** |
| Microfono economico | 8,9 | **5,0** | 5,5 |
| Microfono economico con rumore | 10,8 | 6,1 | **5,4** |
| Codec con buchi nello spettro | 3,8 | 6,7 | **5,4** |
| Banda dei medi persa (1,4-2,4 kHz) | 6,7 | 6,1 | **2,8** |
| Rumore di fondo | 8,0 | 5,4 | **3,3** |
| Stanza con eco | 6,4 | 6,3 | **5,7** |
| Picchi tagliati | 1,2 | 4,7 | **2,3** |
| Rumore + eco + Zoom | 10,8 | **7,0** | 7,1 |

Sul timbro degli alti la differenza è più netta: per la voce al telefono con un fondo di rumore realistico l'errore sopra 4 kHz è
13,3 dB con dxRevive e 4,7 con Restauro voce. Senza nessun fondo di rumore (un filtro "perfetto" che lascia la voce a -90 dB)
dxRevive riesce a riamplificare quei residui e sul telefono vince (5,5 contro 6,5): in un file vero quei residui non ci sono.

</details>

<details>
<summary><b>Correzione intonazione (autotune)</b></summary>

Comandi come Auto-Tune e MetaTune, con una latenza di pochi millisecondi: si può cantare in diretta.

| Comando | Cosa fa |
|---|---|
| Tonalità | Nota di base della scala. C# e Db sono la stessa nota (es. Bb minor = A# / Bb + Minore naturale). |
| Scala | Note permesse: Cromatica (tutte), Maggiore, Minore naturale, armonica e melodica, Maggiore armonica, Pentatoniche, Blues, modi (Dorica, Frigia, Lidia, Misolidia, Locria), Personalizzata. |
| Note attive | 12 tasti C...B: clic per accendere o spegnere una nota (scala Personalizzata). Il trattino indica la nota che stai cantando. |
| Retune | Quanto in fretta la voce va sulla nota, da -3 a 400 ms. 0 = istantaneo (effetto robotico), 10-50 ms = naturale, oltre = leggero. Negativo = istantaneo con un piccolo scatto oltre la nota. |
| Note tenute | Sulle note tenute: negativo lascia passare il vibrato naturale e corregge solo l'intonazione media; positivo rende la nota ancora più piatta. |
| Intensità | Quanta correzione: 100% fino alla nota, 50% a metà strada. |
| Stabilizzatore nota | Evita i salti di nota quando la voce oscilla tra due note (Nessuno, Breve, Medio, Lungo). |
| Tolleranza | Entro questi cent dalla nota la voce non viene toccata: restano le sfumature naturali. |
| Riferimento La | Accordatura (440 Hz standard; es. 432 o 442 Hz). |
| Voce | Gamma della voce: Grave (da 55 Hz), Media (da 75 Hz), Acuta (da 120 Hz). Più è alta, più bassa è la latenza. |
| Doubler mix / larghezza | Aggiunge due copie della voce, come due riprese cantate, aperte a sinistra e a destra. |
| Uscita | Volume in uscita. |

</details>

<details>
<summary><b>Riduzione rumore</b></summary>

| Comando | Cosa fa |
|---|---|
| Algoritmo | **DeepFilterNet 3** (voce, qualità migliore, 40 ms), **RNNoise** (voce, leggerissimo, 30 ms), **Spettrale** (rispetta anche musica e canto, 20 ms). |
| Intensità | Da Leggera (fino a -6 dB) a Massima. |
| Pulizia extra | Post-filtro di DeepFilterNet: meno rumore residuo. |
| Silenzio pause | Abbassa ancora il fondo quando non si parla. |
| Canali | Stereo, oppure Mono (metà CPU, per un microfono). Con L e R identici passa da solo a un canale. |
| Uscita | Volume in uscita. |

</details>

<details>
<summary><b>De-esser</b></summary>

| Comando | Cosa fa |
|---|---|
| Rilevamento | **Intelligente**: confronta le "s" con il resto della voce, stessa riduzione a qualsiasi volume. **Classico**: soglia fissa. |
| Sensibilità / Soglia | Quanto facilmente interviene (Soglia solo nel modo classico). |
| Inizio banda / Fine banda | Fascia delle sibilanti (l'"aria" sopra resta intatta). |
| Riduzione massima | Di quanto al massimo vengono abbassate le "s". |
| Modo | Solo sibilanti (abbassa solo la banda) oppure Tutto il segnale. |
| Ascolta cosa viene tolto | Fa sentire solo le sibilanti, per trovare la banda giusta. |

</details>

<details>
<summary><b>Voce profonda</b></summary>

| Comando | Cosa fa |
|---|---|
| Intensità | Abbassa la voce fino a 1 semitono e la rende più piena e uniforme (livellamento su 3 bande e limitatore). |
| Modalità | Normale, oppure Incisiva (più bassi e più presenza). |
| Uscita | Volume in uscita. |

</details>

<details>
<summary><b>Compressore di banda</b></summary>

| Comando | Cosa fa |
|---|---|
| Inizio / Fine banda | Fascia di frequenze da comprimere; il resto passa intatto. |
| Soglia, Rapporto, Ginocchio | Da che livello e quanto comprime, e quanto è morbido l'inizio della compressione. |
| Riduzione massima (range) | Limite alla riduzione. |
| Attacco / Rilascio | Velocità con cui interviene e torna a riposo. |
| Look-ahead | Anticipo per prendere anche l'attacco dei suoni. |
| Uscita | Volume in uscita. |

</details>

<details>
<summary><b>Compressore multibanda</b></summary>

| Comando | Cosa fa |
|---|---|
| Incroci basse/medie e medie/alte | Dove si dividono le 3 bande. A riposo la somma è identica all'ingresso. |
| Per ogni banda: soglia, rapporto, attacco, rilascio, guadagno, esclusa | Compressione indipendente di ogni banda. |
| Ginocchio, Look-ahead | Compressione più morbida; anticipo sui colpi improvvisi. |
| Uscita | Volume in uscita. |

</details>

<details>
<summary><b>Compressore a banda singola, Dinamiche, Limitatore rigido, Equalizzatore parametrico</b></summary>

Ricostruzioni compatibili con gli effetti di Adobe Audition: importando un `.sesx` le impostazioni vengono caricate identiche.

| Effetto | Comandi |
|---|---|
| Compressore a banda singola | Soglia, Rapporto, Attacco, Rilascio, Guadagno di output. |
| Dinamiche | Gate automatico (soglia, attacco, rilascio, blocco), Compressore (soglia, rapporto, attacco, rilascio, make-up), Espansore (soglia, rapporto), Limitatore (soglia, rilascio). Ogni sezione si accende a parte. |
| Limitatore rigido | Ampiezza massima, Incrementa input, Look-ahead, Rilascio, Collega canali, Picco effettivo (true peak), Latenza zero. |
| Equalizzatore parametrico | Passa-alto e passa-basso con pendenza, low e high shelf, 5 bande (frequenza, guadagno, Q o larghezza), guadagno. Punti trascinabili; doppio clic accende o spegne una banda, la rotella cambia la Q. |

</details>

<details>
<summary><b>Vocoder intelligente, Colore retro, Controllo bassi, Pulisci voce, Equilibrio tonale</b></summary>

| Effetto | Comandi |
|---|---|
| Vocoder intelligente | Tonalità della canzone, Armonia, Portante, Retune, Formante, Ottava, Detune, Voci per nota, Larghezza, Mix; bande, sibilanti, taglio bassi, presenza. |
| Colore retro | Sette moduli (Rumore, Oscillazione, Distorsione, Digitale, Spazio, Perdita, Eco), ognuno con i suoi comandi, più Intensità globale, Compressione, Tono ed EQ master. |
| Controllo bassi | Comprimi sotto (60-250 Hz), Soglia, Guadagno bassi, Enhance e la sua frequenza, Solo bassi. |
| Pulisci voce | Riduzione, Ascolta rimosso. |
| Equilibrio tonale | Quantità, Attacco, Rilascio, livello e frequenza per banda, limiti di frequenza, modo stereo, Mix. |

</details>

<details>
<summary><b>Equalizer APO e Allargamento stereo</b></summary>

| Effetto | Comandi |
|---|---|
| Equalizer APO | Testo della configurazione modificabile con "Applica". GraphicEQ a fase minima, quindi senza latenza. |
| Allargamento stereo | Larghezza 0-200% (0% mono, 100% invariato), Bassi in mono sotto una frequenza, Guadagno; misuratore di correlazione L/R (rosso se la fase si inverte). |

</details>

## Tutto il resto

- **Tracce in colonne come un mixer**: ingresso, uscita, volume, pan, mute, solo, MONO, meter in dB e la sua catena di effetti.
- **VST2 e VST3**, dalle cartelle che scegli tu.
- **Effetti trascinabili** per cambiare l'ordine o spostarli su un'altra traccia o sul master.
- **Annulla e Ripeti** fino a 200 passi (Ctrl+Z, Ctrl+Y). Hai eliminato una traccia per sbaglio? Hai 8 secondi per riaverla con un clic.
- **Preset delle tracce**: una libreria comune di catene, da cambiare al volo con una dissolvenza di 60 ms. Niente click.
- **Più schede audio insieme**, compreso il cavo VB-Audio anche con ASIO, con latenza bassa e costante e nessun click.
- **Usa più core**: con almeno due tracce pesanti le elabora in parallelo, con risultato identico bit per bit (nel test 6 riduzioni rumore passano dal 78% al 34% di CPU).
- **Tracce in pausa nel silenzio**: una traccia senza segnale ferma i suoi plugin e riparte da sola al primo suono.
- **A prova di crash**: un plugin che va in crash viene escluso, l'audio continua e compare un avviso.
- **Si apre in un attimo**: la finestra è pronta in 0,1 secondi e i plugin dell'ultima sessione si caricano dietro le quinte. Le tracce restano mute finché la loro catena non è completa.
- **Leggero in secondo piano**: finestra coperta, ridotta o nella tray = niente disegno. Finché si vede resta fluida, anche mentre usi un altro programma.
- **Confronto A/B e Reset** in ogni effetto integrato; clic su un numero per scrivere il valore.
- **Blocca** (Ctrl+L): modalità live in cui restano attivi solo mute, solo, volume e preset. Niente disastri in diretta.
- **Latenza sotto controllo**: un clic sulla barra di stato mostra il ritardo e la CPU di ogni plugin e conta i "buchi" nell'audio.
- **Equalizer APO** (`.txt`) e **Adobe Audition** (`.sesx`): importa ed esporta con le stesse impostazioni.
- **Preset dei plugin**: `.fxp` / `.fxb`, `.vstpreset`, catene `.bmfx`.
- **Sta nella tray** e può partire da solo con Windows.

## Contro Equalizer APO

| | Equalizer APO | BACKQUALIZER |
|---|---|---|
| Plugin VST2 | sì | sì |
| Plugin VST3 | no | **sì** |
| Più tracce, ognuna con i suoi effetti | no | **sì** |
| Ingresso e uscita scelti per ogni traccia | no | **sì** |
| Effetti integrati (autotune, restauro voce, de-esser, riduzione rumore...) | no | **sì, 18** |
| Preset di Equalizer APO (.txt) | sì | **sì, importabili** |
| Sessioni di Adobe Audition (.sesx) | no | **sì, con le impostazioni** |
| Si installa nel driver di Windows | sì | **no**: è una normale app |

## Inizia

1. Premi **Scarica** qui sopra (oppure vai su [Releases](https://github.com/Spike848/BACKQUALIZER/releases/latest)).
2. Estrai `BACKQUALIZER.zip` dove vuoi.
3. Avvia `BACKQUALIZER.exe`. Fine, non c'è niente da installare.

> [!NOTE]
> Windows potrebbe mostrare "Windows ha protetto il PC" perché l'eseguibile non è firmato digitalmente:
> clicca **Ulteriori informazioni → Esegui comunque**.

### Primi passi

1. **Audio...**: scegli la scheda audio (meglio il driver **ASIO** con buffer da 64-128 campioni).
2. **Plugin...**: controlla le cartelle dei plugin e premi **Scansiona tutto**.
3. **+ Traccia**: scegli l'ingresso (es. il microfono) e l'uscita (es. *CABLE Input* del cavo virtuale).
4. **+ Effetto**: aggiungi effetti integrati o plugin. Per i set di Equalizer APO usa **Preset... → Equalizer APO**.

## Domande

<details>
<summary><b>Come lo uso su Discord, OBS o in un gioco?</b></summary>

Installa un cavo audio virtuale (es. VB-Audio CABLE), manda l'uscita della traccia o del master su **CABLE Input** e
scegli **CABLE Output** come microfono nell'altra app.

</details>

<details>
<summary><b>Quanta latenza aggiunge?</b></summary>

Quella della scheda audio più quella degli effetti che usi. Con ASIO e un buffer piccolo si resta su pochi millisecondi.
La barra di stato mostra la latenza reale e, con un clic, quanto ritarda ogni plugin.

</details>

<details>
<summary><b>Contiene codice di Auto-Tune, MetaTune, Pro-MB o ERA?</b></summary>

No. Gli effetti integrati sono scritti da zero e tarati misurando quei plugin dall'esterno, come scatole chiuse.

</details>

<details>
<summary><b>Un plugin si blocca o va in crash: perdo tutto?</b></summary>

Se va in crash mentre elabora l'audio viene escluso e il resto continua a suonare. La sessione viene comunque salvata
in automatico ogni 90 secondi quando cambia qualcosa.

</details>

## Compilare dai sorgenti

Servono Visual Studio 2022 (C++) e CMake 3.22 o superiore. JUCE 9.0.6 viene scaricato automaticamente.

```
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
```

L'eseguibile si trova in `build/Backqualizer_artefacts/Release/BACKQUALIZER.exe`. Le note tecniche e la storia
delle versioni sono in [LEGGIMI.md](LEGGIMI.md).

## Licenza

BACKQUALIZER è distribuito con licenza **GNU AGPLv3** (vedi [LICENSE](LICENSE)).

Usa il framework [JUCE](https://juce.com) (AGPLv3), gli header VST2 open source [FST](https://git.iem.at/zmoelnig/FST) (GPLv3, in `ThirdParty/FST`),
[DeepFilterNet](https://github.com/Rikorose/DeepFilterNet) (MIT/Apache) e [RNNoise](https://github.com/xiph/rnnoise) (BSD-3).

<sub>VST è un marchio di Steinberg Media Technologies GmbH. Adobe Audition è un marchio di Adobe. Equalizer APO è un progetto indipendente.
Auto-Tune è un marchio di Antares Audio Technologies, MetaTune di Slate Digital, Pro-MB di FabFilter, ERA 5 di Accusonus.
BACKQUALIZER non è affiliato a nessuno di loro e non contiene codice di questi programmi.</sub>
