#pragma once
#include <JuceHeader.h>

/** Barra del titolo di Windows nera con testo bianco (Windows 10 2004+ / 11). */
void bqSetDarkTitleBar (void* hwnd);

namespace DarkTitleBar
{
    /** Da chiamare quando la finestra e' visibile (serve la finestra vera di Windows). */
    inline void apply (juce::Component& window)
    {
        if (auto* peer = window.getPeer())
            bqSetDarkTitleBar (peer->getNativeHandle());
    }
}
