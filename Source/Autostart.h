#pragma once
#include <JuceHeader.h>

/** Avvio automatico con Windows (solo per l'utente corrente, parte nascosto nella tray). */
namespace Autostart
{
inline juce::String key() { return "HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Run\\BACKQUALIZER"; }
inline juce::File thisExe() { return juce::File::getSpecialLocation (juce::File::currentExecutableFile); }
inline juce::String command()
{
    return "\"" + thisExe().getFullPathName() + "\" --tray";
}
inline bool isEnabled()
{
   #if JUCE_WINDOWS
    return juce::WindowsRegistry::valueExists (key());
   #else
    return false;
   #endif
}
/** true se il registro e' stato davvero modificato. */
inline bool setEnabled (bool on)
{
   #if JUCE_WINDOWS
    if (on) return juce::WindowsRegistry::setValue (key(), command());
    return juce::WindowsRegistry::deleteValue (key()) || ! isEnabled();
   #else
    juce::ignoreUnused (on);
    return false;
   #endif
}
/** Se il programma e' stato spostato aggiorna il percorso salvato; un'altra copia ancora esistente non si tocca. */
inline void refreshPath()
{
   #if JUCE_WINDOWS
    if (! isEnabled()) return;
    const auto saved = juce::WindowsRegistry::getValue (key());
    if (saved == command()) return;
    // exe registrato: tra virgolette, oppure tutto cio' che precede " --"
    auto path = saved.trim();
    path = path.startsWithChar ('"') ? path.substring (1).upToFirstOccurrenceOf ("\"", false, false)
                                     : path.upToFirstOccurrenceOf (" --", false, false).trim();
    const bool gone = ! juce::File::isAbsolutePath (path) || ! juce::File (path).existsAsFile();
    if (gone || juce::File (path) == thisExe())
        setEnabled (true);
   #endif
}
}
