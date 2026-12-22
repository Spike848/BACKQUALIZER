#pragma once
#include "CachedImage.h"
#include <JuceHeader.h>

/** Carattere dei numeri e delle scale: Bahnschrift, il DIN stretto delle serigrafie sui banchi audio (c'e' in Windows 10 e 11).
    Se manca si usa Segoe UI. h = altezza del carattere, strong = valori principali. */
inline juce::Font numberFont (float h, bool strong = false)
{
    static const bool have = juce::Font::findAllTypefaceNames().contains ("Bahnschrift");
    if (! have) return juce::Font (juce::FontOptions (strong ? "Segoe UI Semibold" : "Segoe UI", h, juce::Font::plain));
    return juce::Font (juce::FontOptions ("Bahnschrift", strong ? "SemiBold" : "Regular", h));
}
