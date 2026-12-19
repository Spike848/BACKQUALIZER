<p align="center">
  <img src="assets/backqualizer.png" alt="BACKQUALIZER" width="260">
</p>

<h1 align="center">BACKQUALIZER</h1>

<p align="center">
  <b>Multitraccia in tempo reale per Windows con plugin VST2 e VST3.</b><br>
  Una valida alternativa a Equalizer APO: il tuo microfono (o qualsiasi ingresso) passa per la tua catena di effetti
  e arriva dove vuoi, per esempio su un cavo audio virtuale per Discord, OBS e giochi.
</p>

<p align="center">
  <a href="https://github.com/Spike848/BACKQUALIZER/releases/latest/download/BACKQUALIZER.zip">
    <img src="assets/download.svg" alt="Scarica BACKQUALIZER" width="520">
  </a>
</p>

<p align="center">
  <a href="https://github.com/Spike848/BACKQUALIZER/releases/latest"><img src="https://img.shields.io/github/v/release/Spike848/BACKQUALIZER?style=flat-square&color=ff4d1a&label=versione" alt="versione"></a>
  <img src="https://img.shields.io/badge/Windows-10%20%7C%2011-e8151b?style=flat-square" alt="Windows 10 / 11">
  <img src="https://img.shields.io/badge/plugin-VST2%20%7C%20VST3-ffc21f?style=flat-square" alt="VST2 e VST3">
</p>

---

## Perché BACKQUALIZER

| | Equalizer APO | BACKQUALIZER |
|---|---|---|
| Plugin VST2 | sì | sì |
| Plugin VST3 | no | **sì** |
| Più tracce, ognuna con i suoi effetti | no | **sì** |
| Ingresso e uscita scelti per ogni traccia | no | **sì** |
| Preset di Equalizer APO (.txt) | sì | **sì, importabili** |
| Sessioni di Adobe Audition (.sesx) | no | **sì, con le impostazioni** |
| Si installa nel driver di Windows | sì | **no**: è una normale app |

## Caratteristiche

- **Multitraccia in tempo reale**: ogni traccia ha ingresso, uscita, volume, pan, mute, solo, meter in dB e la sua catena di effetti.
- **VST2 e VST3**: scegli tu le cartelle da cui leggere i plugin (*Plugin... → Cartelle da cui leggere i plugin*).
- **Tasto MONO**: un microfono che entra da un solo lato arriva su entrambe le orecchie, perfettamente sincronizzato.
- **Più schede audio insieme**: per esempio microfono dalla scheda e uscita sul cavo virtuale.
- **Effetti integrati compatibili con Adobe Audition**: Dinamiche, Equalizzatore parametrico (con grafico trascinabile), Compressore a banda singola, Limitatore rigido. Importando un `.sesx` le impostazioni vengono caricate identiche, e si possono riesportare.
- **Equalizer APO**: importa i tuoi set `.txt` (Preamp, Filter PK/LS/HS/LSC/HSC/LP/HP/BP/NO/AP, GraphicEQ, Channel, Include) con anteprima della curva. La GraphicEQ usa un filtro a fase minima, quindi **senza latenza**.
- **Preset**: `.fxp` / `.fxb` (VST2), `.vstpreset` (VST3), catene di effetti `.bmfx`.
- **Bassa latenza e poca CPU**: con il driver ASIO e un buffer piccolo il ritardo resta minimo; l'indicatore in alto mostra la latenza reale.
- **Funziona in background**: chiudendo la finestra resta nella tray, e può partire da solo con Windows. Interfaccia ridimensionabile e con zoom.
- **Latenza sotto controllo**: clic sull'indicatore CPU/latenza per vedere quanto ritarda ogni plugin; il Limitatore rigido ha anche una modalità a latenza zero.

## Installazione

1. Premi il pulsante **Scarica** qui sopra (oppure vai su [Releases](https://github.com/Spike848/BACKQUALIZER/releases/latest)).
2. Estrai `BACKQUALIZER.zip` dove vuoi.
3. Avvia `BACKQUALIZER.exe`. Non serve installare niente.

> Windows potrebbe mostrare "Windows ha protetto il PC" perché l'eseguibile non è firmato digitalmente:
> clicca **Ulteriori informazioni → Esegui comunque**.

## Primi passi

1. **Audio...**: scegli la scheda audio (meglio il driver **ASIO** con buffer da 64-128 campioni).
2. **Plugin...**: controlla le cartelle dei plugin e premi **Scansiona tutto**.
3. **+ Traccia**: scegli l'ingresso (es. il microfono) e l'uscita (es. *CABLE Input* del cavo virtuale).
4. **+ FX**: aggiungi i plugin. Per i set di Equalizer APO usa **Preset... → Equalizer APO**.

## Compilare dai sorgenti

Servono Visual Studio 2022 (C++) e CMake 3.22 o superiore. JUCE 9.0.6 viene scaricato automaticamente.

```
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
```

L'eseguibile si trova in `build/Backqualizer_artefacts/Release/BACKQUALIZER.exe`.

## Licenza

BACKQUALIZER è distribuito con licenza **GNU AGPLv3** (vedi [LICENSE](LICENSE)).

Usa il framework [JUCE](https://juce.com) (AGPLv3) e gli header VST2 open source [FST](https://git.iem.at/zmoelnig/FST) (GPLv3, in `ThirdParty/FST`).
VST è un marchio di Steinberg Media Technologies GmbH. Adobe Audition è un marchio di Adobe. Equalizer APO è un progetto indipendente.
BACKQUALIZER non è affiliato a nessuno di loro e non contiene codice di questi programmi.
