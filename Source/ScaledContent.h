#pragma once
#include <JuceHeader.h>

/** Contenitore che ridimensiona il contenuto senza rompere testi e controlli.
    - Modalità "fit": il contenuto ha una dimensione di progetto fissa e viene ingrandito/rimpicciolito
      in modo uniforme (usata per le finestre degli effetti).
    - Modalità "fill": il contenuto usa tutto lo spazio; se la finestra è più piccola del minimo
      di progetto, tutto viene rimpicciolito in proporzione invece di sovrapporsi. In più c'è lo zoom
      (Ctrl + / Ctrl - / Ctrl 0). */
class ScaledContent : public juce::Component
{
public:
    enum class Mode { fit, fill };

    ScaledContent (juce::Component* contentToOwn, int designW, int designH, Mode m)
        : content (contentToOwn), dw (juce::jmax (1, designW)), dh (juce::jmax (1, designH)), mode (m)
    {
        addAndMakeVisible (*content);
        setWantsKeyboardFocus (false);
        setSize (dw, dh);
    }

    juce::Component* getContent() const { return content.get(); }

    float getZoom() const { return zoom; }
    void setZoom (float z)
    {
        zoom = juce::jlimit (0.5f, 2.5f, z);
        resized();
        if (onZoomChanged) onZoomChanged (zoom);
    }
    std::function<void (float)> onZoomChanged;

    void resized() override
    {
        const float w = (float) juce::jmax (1, getWidth()), h = (float) juce::jmax (1, getHeight());
        if (mode == Mode::fit)
        {
            const float s = juce::jmin (w / (float) dw, h / (float) dh);
            const float x = (w - (float) dw * s) * 0.5f, y = (h - (float) dh * s) * 0.5f;
            content->setTransform (juce::AffineTransform::scale (s).translated (x, y));
            content->setBounds (0, 0, dw, dh);
        }
        else
        {
            float s = zoom;
            s = juce::jmin (s, w / (float) dw, h / (float) dh);   // sotto il minimo: rimpicciolisce tutto in proporzione
            s = juce::jmax (s, 0.3f);
            content->setTransform (std::abs (s - 1.0f) < 0.001f ? juce::AffineTransform() : juce::AffineTransform::scale (s));
            content->setBounds (0, 0, juce::roundToInt (w / s), juce::roundToInt (h / s));
        }
    }

    bool keyPressed (const juce::KeyPress& k) override
    {
        if (mode != Mode::fill || ! k.getModifiers().isCommandDown()) return false;
        const auto c = k.getTextCharacter();
        const int code = k.getKeyCode();
        if (c == '+' || c == '=' || code == juce::KeyPress::numberPadAdd) { setZoom (zoom * 1.1f); return true; }
        if (c == '-' || code == juce::KeyPress::numberPadSubtract)          { setZoom (zoom / 1.1f); return true; }
        if (c == '0' || code == juce::KeyPress::numberPad0)                  { setZoom (1.0f); return true; }
        return false;
    }

private:
    std::unique_ptr<juce::Component> content;
    int dw, dh;
    Mode mode;
    float zoom = 1.0f;
};
