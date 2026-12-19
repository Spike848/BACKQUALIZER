#pragma once
#include <JuceHeader.h>

/** Contenitore che ridimensiona il contenuto senza rompere testi e controlli.
    - Modalità "fit": il contenuto ha una dimensione di progetto fissa e viene ingrandito/rimpicciolito
      in modo uniforme (usata per le finestre degli effetti).
    - Modalità "fill": il contenuto usa tutto lo spazio; se la finestra è più piccola del minimo
      di progetto, tutto viene rimpicciolito in proporzione invece di sovrapporsi. In più c'è lo zoom
      (Ctrl + / Ctrl - / Ctrl 0). */
class ScaledContent : public juce::Component, private juce::ScrollBar::Listener
{
public:
    enum class Mode { fit, fill };

    ScaledContent (juce::Component* contentToOwn, int designW, int designH, Mode m)
        : content (contentToOwn), dw (juce::jmax (1, designW)), dh (juce::jmax (1, designH)), mode (m)
    {
        addAndMakeVisible (*content);
        addChildComponent (hbar);
        hbar.addListener (this);
        hbar.setAutoHide (false);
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
    std::function<bool (const juce::KeyPress&)> onKey;   // scorciatoie del contenuto (es. Ctrl+S)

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
            // sotto il minimo di progetto rimpicciolisce, ma non oltre l'85% dello zoom: i testi restano leggibili.
            // Se ancora non ci sta, compare una barra di scorrimento orizzontale.
            float s = zoom;
            s = juce::jmin (s, w / (float) dw, h / (float) dh);
            s = juce::jmax (s, zoom * minScaleOfZoom, 0.3f);
            const bool scroll = w / s < (float) dw - 0.5f;
            hbar.setVisible (scroll);
            const float barH = scroll ? (float) scrollBarHeight : 0.0f;
            const int cw = scroll ? dw : juce::roundToInt (w / s);
            const int ch = juce::roundToInt ((h - barH) / s);
            const double visible = (double) w / s;
            if (scroll)
            {
                hbar.setBounds (0, getHeight() - scrollBarHeight, getWidth(), scrollBarHeight);
                hbar.setRangeLimits (0.0, (double) dw, juce::dontSendNotification);
                hbar.setCurrentRange (juce::jlimit (0.0, juce::jmax (0.0, (double) dw - visible), offset), visible, juce::dontSendNotification);
                offset = hbar.getCurrentRangeStart();
            }
            else offset = 0.0;
            scale = s;
            content->setBounds (0, 0, cw, ch);
            applyTransform();
        }
    }

    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& d) override
    {
        // Maiusc + rotella (o rotella orizzontale) scorre di lato quando la finestra e' stretta
        if (hbar.isVisible() && (d.deltaX != 0.0f || e.mods.isShiftDown()))
            hbar.setCurrentRangeStart (hbar.getCurrentRangeStart() - (d.deltaX != 0.0f ? d.deltaX : d.deltaY) * 300.0);
        else
            juce::Component::mouseWheelMove (e, d);
    }

    bool keyPressed (const juce::KeyPress& k) override
    {
        if (onKey && onKey (k)) return true;
        if (mode != Mode::fill || ! k.getModifiers().isCommandDown()) return false;
        const auto c = k.getTextCharacter();
        const int code = k.getKeyCode();
        if (c == '+' || c == '=' || code == juce::KeyPress::numberPadAdd) { setZoom (zoom * 1.1f); return true; }
        if (c == '-' || code == juce::KeyPress::numberPadSubtract)          { setZoom (zoom / 1.1f); return true; }
        if (c == '0' || code == juce::KeyPress::numberPad0)                  { setZoom (1.0f); return true; }
        return false;
    }

private:
    void scrollBarMoved (juce::ScrollBar*, double start) override { offset = start; applyTransform(); }
    void applyTransform()
    {
        auto t = juce::AffineTransform::translation ((float) -offset, 0.0f).scaled (scale);
        content->setTransform (t.isIdentity() ? juce::AffineTransform() : t);
    }

    static constexpr float minScaleOfZoom = 0.85f;
    static constexpr int scrollBarHeight = 12;
    juce::ScrollBar hbar { false };
    double offset = 0.0;
    float scale = 1.0f;
    std::unique_ptr<juce::Component> content;
    int dw, dh;
    Mode mode;
    float zoom = 1.0f;
};
