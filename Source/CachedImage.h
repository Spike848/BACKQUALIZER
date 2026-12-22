#pragma once
// Immagini in cache disegnate dalla scheda grafica, senza la copia automatica in memoria.
// JUCE dopo ogni disegno rilegge l'immagine dalla GPU: costa, e se la lettura fallisce (GPU sotto sforzo) il programma cade
// (readFromDirect2DBitmap non controlla l'errore). Senza copia, se la scheda grafica si perde l'immagine va ridisegnata: vedi cacheLost.
inline juce::Image cachedImage (juce::Image::PixelFormat f, int w, int h, bool clear)
{
    juce::Image img (f, w, h, clear);
    img.setBackupEnabled (false);
    return img;
}
/** Vero se il contenuto non c'e' piu' (scheda grafica scollegata o riavviata): va ridisegnata. */
inline bool cacheLost (const juce::Image& img)
{
    if (auto p = img.getPixelData())
        if (auto* e = p->getBackupExtensions()) return e->needsBackup() && ! e->canBackup();
    return false;
}
