<p align="center">
  <img src="assets/backqualizer.png" alt="" width="200">
</p>

<h1 align="center">BACKQUALIZER</h1>

<p align="center">
  <a href="https://github.com/Spike848/BACKQUALIZER/releases/latest"><img src="https://img.shields.io/github/v/release/Spike848/BACKQUALIZER?style=flat-square&color=d4122e&label=versione" alt="versione"></a>
  <a href="#inizia"><img src="https://img.shields.io/badge/Windows-10%20%7C%2011-8a0f22?style=flat-square" alt="Windows 10 / 11"></a>
  <img src="https://img.shields.io/badge/plugin-VST2%20%7C%20VST3-d4122e?style=flat-square" alt="VST2 e VST3">
  <img src="https://img.shields.io/badge/effetti%20integrati-20-8a0f22?style=flat-square" alt="20 effetti integrati">
  <a href="LICENSE"><img src="https://img.shields.io/badge/licenza-AGPLv3-555555?style=flat-square" alt="licenza AGPLv3"></a>
</p>

<h3 align="center">Il tuo microfono, con il suono di uno studio. In diretta.</h3>

<p align="center">
  Un mixer per Windows con 20 effetti già dentro e posto per i tuoi plugin VST.<br>
  La voce entra dal microfono ed esce pulita su <b>Discord</b>, <b>OBS</b> o nel gioco. Gratis e open source.
</p>

<p align="center">
  <a href="https://github.com/Spike848/BACKQUALIZER/releases/latest/download/BACKQUALIZER.zip">
    <img src="assets/download.svg" alt="Scarica BACKQUALIZER per Windows" width="460">
  </a>
</p>

<p align="center">
  <img src="assets/gif/mixer.gif" alt="BACKQUALIZER in funzione: tracce in colonne con i meter, analizzatore di spettro al centro e catena effetti in basso" width="100%">
  <br>
  <sub><b>Rosso</b> è quello che regoli tu. <b>Rosa chiaro</b> è quello che il programma sente. Il sangue cola mentre suoni; in silenzio, tutto si calma.</sub>
</p>

## Guardalo suonare

Dalla 1.4.0 è nero e sangue: un cuore anatomico batte con la tua voce e il sangue cola dai pannelli. Si ferma da solo quando non succede niente, e sta fermo se hai spento le animazioni di Windows.

<table>
  <tr>
    <td width="50%" valign="top">
      <img src="assets/gif/autotune.gif" alt="Autotune: la nota cantata si accende sulla tastiera"><br>
      <b>Autotune, 9 ms</b><br>Dal ritocco invisibile al robot. Canti, vedi la nota, senti subito la correzione.
    </td>
    <td width="50%" valign="top">
      <img src="assets/gif/restauro-voce.gif" alt="Restauro voce: spettro prima e dopo il restauro"><br>
      <b>Restauro voce, 31 ms</b><br>Da telefono o microfono scadente a voce piena: via rumore ed eco, tornano le frequenze perse.
    </td>
  </tr>
  <tr>
    <td width="50%" valign="top">
      <img src="assets/gif/togli-riverbero.gif" alt="Togli riverbero: zone di rimbombo, stanza e scia sul grafico"><br>
      <b>Togli riverbero, 10 ms</b><br>La stanza rimbomba? Trascini le tre zone sul grafico e la voce torna asciutta.
    </td>
    <td width="50%" valign="top">
      <img src="assets/gif/voce-a-scatti.gif" alt="Voce a scatti: blocchi sulla linea del tempo sopra la forma della voce"><br>
      <b>Voce a scatti, zero latenza</b><br>Balbettii, nastro che si ferma, robot. 16 schemi a tempo e tasti da suonare dal vivo.
    </td>
  </tr>
</table>

<p align="center"><sub>Riprese vere dell'app a 50 fotogrammi al secondo, con voci di prova.</sub></p>

## 20 effetti, pronti all'uso

| Per... | Effetti |
|---|---|
| **Pulire la voce** | Riduzione rumore (DeepFilterNet 3 e altri tre motori), Pulisci voce, Togli riverbero, Restauro voce, De-esser |
| **Trasformarla** | Autotune, Vocoder intelligente, Voce profonda, Voce a scatti, Colore retro |
| **Darle il timbro giusto** | Equalizzatore parametrico, Equilibrio tonale, Controllo bassi, Equalizer APO (i tuoi file `.txt`) |
| **Controllare il volume** | Compressore, Compressore multibanda, Compressore di banda, Dinamiche, Limitatore rigido |
| **Aprire lo spazio** | Allargamento stereo |

Dieci di questi non aggiungono latenza. [Tutti i comandi, i confronti e le misure →](docs/EFFETTI.md)

In diretta ogni millisecondo si sente. Ecco il ritardo di alcuni effetti accanto a plugin famosi dello stesso tipo:

| | Plugin famoso | BACKQUALIZER |
|---|---|---|
| Autotune | Auto-Tune Pro, 55,6 ms | **9,1 ms** |
| Voce profonda | ERA 5 Voice Deepener, 95 ms | **13,7 ms** |
| Restauro voce | dxRevive Pro, 83 ms | **31 ms** |
| Compressore di banda | Pro-MB, 20 ms | **2 ms** |

## Fatto per restare acceso

- **Mixer vero**: ogni traccia ha ingresso, uscita, volume, pan e la sua catena di effetti, da riordinare trascinando.
- **I tuoi plugin**: VST2 e VST3. Se uno va in crash viene escluso e l'audio continua.
- **Leggero**: nascosto smette di disegnare, e le tracce in silenzio non usano CPU per gli effetti.
- **Sicuro in diretta**: **Blocca** (Ctrl+L) lascia attivi solo mute, solo, volume e preset. Preset al volo senza click.
- **Più schede audio insieme**, ASIO compreso, con il cavo virtuale per Discord e OBS.
- **Importa ciò che hai già**: Equalizer APO (`.txt`), sessioni Adobe Audition (`.sesx`), preset `.fxp` e `.vstpreset`.
- Annulla fino a 200 passi, confronto A/B in ogni effetto, salvataggio automatico, avvio con Windows.

## Inizia

1. [Scarica lo zip](https://github.com/Spike848/BACKQUALIZER/releases/latest/download/BACKQUALIZER.zip), estrailo e apri `BACKQUALIZER.exe`. Non c'è niente da installare.
2. In **Audio** scegli la scheda, meglio se con driver ASIO.
3. **Aggiungi traccia**: come ingresso il microfono, poi **Aggiungi effetto**.
4. Per Discord, OBS o un gioco installa un cavo virtuale (es. [VB-CABLE](https://vb-audio.com/Cable/)): manda l'uscita su **CABLE Input** e nell'altra app scegli **CABLE Output** come microfono.

> [!NOTE]
> L'app non è firmata, quindi Windows può avvisare: **Ulteriori informazioni → Esegui comunque**.

<details>
<summary><b>Compilare dai sorgenti</b></summary>

Servono Visual Studio 2022 (C++) e CMake 3.22 o superiore. JUCE 9.0.6 viene scaricato da solo.

```
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
```

L'eseguibile è in `build/Backqualizer_artefacts/Release/`. Note tecniche e storia delle versioni: [LEGGIMI.md](LEGGIMI.md).

</details>

## Licenza

BACKQUALIZER è distribuito con licenza **GNU AGPLv3** (vedi [LICENSE](LICENSE)).

Usa il framework [JUCE](https://juce.com) (AGPLv3), gli header VST2 open source [FST](https://git.iem.at/zmoelnig/FST) (GPLv3, in `ThirdParty/FST`),
[DeepFilterNet](https://github.com/Rikorose/DeepFilterNet) (MIT/Apache), [RNNoise](https://github.com/xiph/rnnoise) (BSD-3)
e parti della libreria del linguaggio [Blood](https://blood-lang.org), con cui è dipinto il sangue (licenze in `ThirdParty/blood/LICENZE.txt`).

Le reti di Togli riverbero, Voce rapida e Restauro voce sono state addestrate per questo programma con queste registrazioni:
[VCTK](https://datashare.ed.ac.uk/handle/10283/3443) (Yamagishi, Veaux, MacDonald), [VocalSet](https://zenodo.org/records/1193957) (Wilkins, Seetharaman, Wahl, Pardo)
e [DEMAND](https://zenodo.org/records/1227121) (Thiemann, Ito, Vincent), tutte con licenza [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/), tagliate e mescolate tra loro,
e con suoni di pubblico dominio (CC0) da [FSD50K](https://zenodo.org/records/4060432). Le stanze sono simulate.

<sub>VST è un marchio di Steinberg Media Technologies GmbH. Adobe Audition è un marchio di Adobe. Equalizer APO è un progetto indipendente.
Auto-Tune è un marchio di Antares Audio Technologies, MetaTune di Slate Digital, Pro-MB di FabFilter, ERA 5 di Accusonus, dxRevive di Accentize.
BACKQUALIZER non è affiliato a nessuno di loro e non contiene codice di questi programmi.</sub>
