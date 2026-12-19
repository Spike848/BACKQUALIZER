#pragma once
#include <JuceHeader.h>

/** Avvio automatico con Windows (solo per l'utente corrente, parte nascosto nella tray). */
namespace Autostart
{
inline juce::String key() { return "HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Run\\BACKQUALIZER"; }
inline juce::String command()
{
    return "\"" + juce::File::getSpecialLocation (juce::File::currentExecutableFile).getFullPathName() + "\" --tray";
}
inline bool isEnabled()
{
   #if JUCE_WINDOWS
    return juce::WindowsRegistry::valueExists (key());
   #else
    return false;
   #endif
}
inline void setEnabled (bool on)
{
   #if JUCE_WINDOWS
    if (on) juce::WindowsRegistry::setValue (key(), command());
    else    juce::WindowsRegistry::deleteValue (key());
   #else
    juce::ignoreUnused (on);
   #endif
}
/** se il programma e' stato spostato, aggiorna il percorso salvato */
inline void refreshPath() { if (isEnabled() && juce::WindowsRegistry::getValue (key()) != command()) setEnabled (true); }
}
