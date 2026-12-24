# Effetti integrati

Cosa fa ogni comando, effetto per effetto, e come sono stati misurati. Nell'app basta fermare il mouse su un comando per leggere la spiegazione.
[Torna al README](../README.md)

## Restauro voce

<img src="../assets/gif/restauro-voce.gif" alt="Finestra di Restauro voce" width="640">

Per le voci registrate male: telefono, Zoom/Discord, audio a 8 kHz, microfono economico, stanza che rimbomba, picchi distorti.
Una rete neurale addestrata per questo programma ascolta la voce e, in un solo passaggio:

- toglie **rumore, rimbombo ed eco** della stanza;
- **ricostruisce le frequenze mancanti**: i bassi tagliati dal telefono, i buchi nei medi, gli alti persi;
- riporta il **timbro** verso quello di una registrazione da studio.

I picchi tagliati vengono ricostruiti prima della rete. Una voce già pulita cambia poco. È fatta per la voce, non per la musica.

| Comando | Cosa fa |
|---|---|
| Algoritmo | **Studio**: pulizia completa e timbro da voce registrata in studio. **Naturale**: pulizia e ricostruzione, timbro originale. **Delicata**: pulizia leggera, resta un po' di ambiente. **Solo ricostruzione**: niente pulizia, solo frequenze mancanti e timbro. |
| Mix | Quanto restauro: 0% = originale, 100% = tutto restaurato. |
| Mix bassi / medi / alti | Quanto restauro in ogni fascia, in proporzione al Mix (es. alti ricostruiti ma medi originali). |
| Incrocio bassi/medi, medi/alti | Dove finiscono le tre fasce dei Mix per banda. |
| Guadagno di input / output | Volume prima e dopo il restauro. |

Sotto c'è lo spettro: area piena = voce originale, linea = voce restaurata.

Misurato su 4 voci registrate in studio, rovinate apposta e poi restaurate, contro **dxRevive Pro 1.2.8**
(Accentize, algoritmo Studio 3, Mix 100%) sulle stesse identiche voci. Il numero è la differenza media dalla voce di studio originale,
in dB per banda e per finestra (più basso è meglio). Le voci di riferimento sono filtrate sotto 75 Hz, perché lì contengono solo il
rombo del microfono: senza filtro, togliere quel rombo conterebbe come errore.

| Voce rovinata da | dxRevive Pro | **Restauro voce** |
|---|---|---|
| Niente (voce già pulita) | 2,6 | **1,4** |
| Telefono (300-3400 Hz), fondo di rumore realistico | 5,6 | **4,7** |
| Telefono con rumore di fondo | **5,4** | 6,8 |
| Zoom (fino a 7 kHz) | 2,9 | **2,0** |
| Audio a 8 kHz | 3,1 | **2,7** |
| Microfono economico | **3,5** | 4,1 |
| Microfono economico con rumore | **4,1** | 5,5 |
| Codec con buchi nello spettro | 4,3 | **4,2** |
| Banda dei medi persa (1,4-2,4 kHz) | 4,6 | **2,6** |
| Rumore di fondo | **3,1** | 3,4 |
| Stanza con eco | **4,7** | 5,7 |
| Picchi tagliati | 2,6 | **1,9** |
| Rumore + eco + Zoom | **5,1** | 6,4 |
| **Media** | 4,0 | 3,9 |
| **Latenza** | 83 ms | **31 ms** |

In media i due si equivalgono. Restauro voce va meglio quando mancano frequenze, dxRevive quando ci sono molto rumore o eco.

## Correzione intonazione (autotune)

<img src="../assets/gif/autotune.gif" alt="Finestra di Correzione intonazione (autotune)" width="640">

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

## Riduzione rumore

<img src="../assets/screenshots/riduzione-rumore.png" alt="Finestra della riduzione rumore" width="640">

| Comando | Cosa fa |
|---|---|
| Algoritmo | **DeepFilterNet 3** (voce, qualità migliore, 40 ms), **RNNoise** (voce, leggerissimo, 30 ms), **Spettrale** (rispetta anche musica e canto, 20 ms), **Voce rapida** (voce, rete addestrata per questo programma, 10 ms). Per la qualità massima resta consigliato DeepFilterNet 3. |
| Intensità | Da Leggera (fino a -6 dB) a Massima. |
| Pulizia extra | Post-filtro di DeepFilterNet: meno rumore residuo. |
| Silenzio pause | Abbassa ancora il fondo quando non si parla. |
| Canali | Stereo, oppure Mono (metà CPU, per un microfono). Con L e R identici passa da solo a un canale. |
| Uscita | Volume in uscita. |

## Togli riverbero

<img src="../assets/gif/togli-riverbero.gif" alt="Finestra di Togli riverbero" width="640">

Per la stanza che rimbomba e per la voce lontana dal microfono. Una piccola rete neurale, addestrata per questo programma su migliaia
di stanze simulate, separa la voce diretta dalla stanza. Toglie anche il rumore di fondo. È fatta per la voce: su musica e strumenti non va usata.

| Comando | Cosa fa |
|---|---|
| Quantità | Quanto riverbero togliere: 0% = originale. |
| Rimbombo / Stanza / Scia degli alti | Quanto lavorare su bassi, medi e alti. Si trascinano anche dal grafico. |
| Ascolta cosa viene tolto | Fa sentire solo la parte eliminata. |
| Guadagno di output | Volume in uscita. |

Misurato su 4 voci in una stanza simulata che rimbomba (bassi che durano circa 1 secondo). Il numero è quanto resta nelle pause, in dB
rispetto alla voce (più basso è meglio):

| | Sotto 250 Hz | 250 Hz-1 kHz | 1-4 kHz | Sopra 4 kHz | Latenza |
|---|---|---|---|---|---|
| Senza effetto | 8,8 | -9,6 | -24,5 | -28,4 | |
| **Togli riverbero** | -15,2 | -26,9 | -36,0 | -37,8 | **10 ms** |
| dxRevive Pro | -14,3 | -29,2 | -37,7 | -38,6 | 83 ms |

Il timbro resta un po' più vicino all'originale con dxRevive (scarto medio 6,2 / 4,1 / 2,6 / 2,9 dB contro 7,7 / 4,9 / 3,0 / 2,9): il vantaggio
qui è poterlo usare in diretta.

## De-esser

<img src="../assets/screenshots/de-esser.png" alt="Finestra del de-esser" width="640">

| Comando | Cosa fa |
|---|---|
| Rilevamento | **Intelligente**: confronta le "s" con il resto della voce, stessa riduzione a qualsiasi volume. **Classico**: soglia fissa. |
| Sensibilità / Soglia | Quanto facilmente interviene (Soglia solo nel modo classico). |
| Inizio banda / Fine banda | Fascia delle sibilanti (l'"aria" sopra resta intatta). |
| Riduzione massima | Di quanto al massimo vengono abbassate le "s". |
| Modo | Solo sibilanti (abbassa solo la banda) oppure Tutto il segnale. |
| Ascolta cosa viene tolto | Fa sentire solo le sibilanti, per trovare la banda giusta. |

## Voce profonda

| Comando | Cosa fa |
|---|---|
| Intensità | Abbassa la voce fino a 1 semitono e la rende più piena e uniforme (livellamento su 3 bande e limitatore). |
| Modalità | Normale, oppure Incisiva (più bassi e più presenza). |
| Uscita | Volume in uscita. |

## Compressore di banda

| Comando | Cosa fa |
|---|---|
| Inizio / Fine banda | Fascia di frequenze da comprimere; il resto passa intatto. |
| Soglia, Rapporto, Ginocchio | Da che livello e quanto comprime, e quanto è morbido l'inizio della compressione. |
| Riduzione massima (range) | Limite alla riduzione. |
| Attacco / Rilascio | Velocità con cui interviene e torna a riposo. |
| Look-ahead | Anticipo per prendere anche l'attacco dei suoni. |
| Uscita | Volume in uscita. |

## Compressore multibanda

<img src="../assets/screenshots/multibanda.png" alt="Finestra del compressore multibanda" width="640">

| Comando | Cosa fa |
|---|---|
| Incroci basse/medie e medie/alte | Dove si dividono le 3 bande. A riposo la somma è identica all'ingresso. |
| Per ogni banda: soglia, rapporto, attacco, rilascio, guadagno, esclusa | Compressione indipendente di ogni banda. |
| Ginocchio, Look-ahead | Compressione più morbida; anticipo sui colpi improvvisi. |
| Uscita | Volume in uscita. |

## Compressore a banda singola, Dinamiche, Limitatore rigido, Equalizzatore parametrico

<img src="../assets/gif/equalizzatore.gif" alt="Equalizzatore parametrico" width="640">

Ricostruzioni compatibili con gli effetti di Adobe Audition: importando un `.sesx` le impostazioni vengono caricate identiche.

| Effetto | Comandi |
|---|---|
| Compressore a banda singola | Soglia, Rapporto, Attacco, Rilascio, Guadagno di output. |
| Dinamiche | Gate automatico (soglia, attacco, rilascio, blocco), Compressore (soglia, rapporto, attacco, rilascio, make-up), Espansore (soglia, rapporto), Limitatore (soglia, rilascio). Ogni sezione si accende a parte. |
| Limitatore rigido | Ampiezza massima, Incrementa input, Look-ahead, Rilascio, Collega canali, Picco effettivo (true peak), Latenza zero. |
| Equalizzatore parametrico | Passa-alto e passa-basso con pendenza, low e high shelf, 5 bande (frequenza, guadagno, Q o larghezza), guadagno. Punti trascinabili; doppio clic accende o spegne una banda, la rotella cambia la Q. |

## Vocoder intelligente, Colore retro, Controllo bassi, Pulisci voce, Equilibrio tonale, Voce a scatti

<table>
  <tr>
    <td width="50%"><img src="../assets/gif/vocoder.gif" alt="Vocoder intelligente"></td>
    <td width="50%"><img src="../assets/gif/colore-retro.gif" alt="Colore retro"></td>
  </tr>
  <tr>
    <td width="50%"><img src="../assets/gif/equilibrio-tonale.gif" alt="Equilibrio tonale"></td>
    <td width="50%"><img src="../assets/gif/voce-a-scatti.gif" alt="Voce a scatti"></td>
  </tr>
</table>

| Effetto | Comandi |
|---|---|
| Vocoder intelligente | Tonalità della canzone, Armonia, Portante, Retune, Formante, Ottava, Detune, Voci per nota, Larghezza, Mix; bande, sibilanti, taglio bassi, presenza. |
| Colore retro | Sette moduli (Rumore, Oscillazione, Distorsione, Digitale, Spazio, Perdita, Eco), ognuno con i suoi comandi, più Intensità globale, Compressione, Tono ed EQ master. |
| Controllo bassi | Comprimi sotto (60-250 Hz), Soglia, Guadagno bassi, Enhance e la sua frequenza, Solo bassi. |
| Pulisci voce | Riduzione, Ascolta rimosso. |
| Equilibrio tonale | Obiettivo (che suono raggiungere), Intensità, quattro punti da trascinare sul grafico, Correzione max, Mix, Uscita, Volume uguale, Quiete nelle pause, Ascolta la differenza. Nei comandi esperti: Attacco, Rilascio, limiti di frequenza, modo stereo. |
| Voce a scatti (glitch) | Schemi pronti, linea del tempo a 4 piste, 8 scene, 14 effetti più Casuale, tasti dal vivo, Quanto, Varia, Seme, BPM e Swing, Bordi, Mix, Uscita. |

## Equalizer APO e Allargamento stereo

| Effetto | Comandi |
|---|---|
| Equalizer APO | Testo della configurazione modificabile con "Applica". GraphicEQ a fase minima, quindi senza latenza. |
| Allargamento stereo | Larghezza 0-200% (0% mono, 100% invariato), Bassi in mono sotto una frequenza, Guadagno; misuratore di correlazione L/R (rosso se la fase si inverte). |

## Misurato contro i plugin famosi

Gli effetti integrati sono stati tarati confrontandoli con i plugin di riferimento, segnale per segnale.
La differenza vera la fa la latenza: in diretta ogni millisecondo si sente.

<table>
  <tr><th>Effetto integrato</th><th>Confrontato con</th><th>Loro</th><th>BACKQUALIZER</th></tr>
  <tr><td><b>Correzione intonazione</b></td><td>Auto-Tune Pro</td><td>55,6 ms</td><td><b>9,1 ms</b> (6× meno)</td></tr>
  <tr><td><b>Voce profonda</b></td><td>ERA 5 Voice Deepener</td><td>95 ms</td><td><b>13,7 ms</b> (7× meno)</td></tr>
  <tr><td><b>Compressore di banda</b></td><td>Pro-MB (Dynamic Phase)</td><td>20 ms</td><td><b>2 ms</b> (10× meno)</td></tr>
</table>

### Da dove vengono questi numeri

- **Autotune**: sugli stessi segnali (attacco, cambio nota, glissando, vibrato, sustain) l'andamento dell'intonazione resta entro 2-9 cent da MetaTune e Auto-Tune Pro, da retune speed −3 a 400 ms. Sulla voce vera, alle stesse impostazioni di MetaTune, le note risultano centrate un filo meglio e l'uscita ha meno della metà dei picchi di disturbo. MetaTune in modalità Low Latency dichiara 7,2 ms.
- **Voce profonda**: 0,3 dB di scarto medio da ERA 5 su toni, rumore e livelli; sulla voce vera ogni banda resta entro ±0,5 dB.
- **Compressore di banda**: curva statica entro 0,014 dB da Pro-MB in media (15 frequenze × 25 livelli); sulla voce la compressione coincide entro 0,1-0,4 dB.
- Latenze dichiarate dai plugin a 48 kHz. Tutto misurato con lo strumento di analisi incluso (`--test-plugin`).
