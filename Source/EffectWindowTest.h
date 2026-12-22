#pragma once
#include "MainComponent.h"

/** Prova dei comandi delle finestre degli effetti (testata, valori scritti, trascinamento fine, posizione delle finestre).
    Usata da --test-ui: scrive comandi.txt e le foto cmd_*.png. Non tocca le impostazioni vere: usa un file nella cartella della prova. */
namespace EffectWindowTest
{
    using namespace juce;

    inline MouseEvent mouse (Component& c, Point<float> at, Point<float> downAt, int mods, int clicks = 1, int heldMs = 40)
    {
        const auto now = Time::getCurrentTime();
        return MouseEvent (Desktop::getInstance().getMainMouseSource(), at, ModifierKeys (mods), 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                           &c, &c, now, downAt, now - RelativeTime::milliseconds (heldMs), clicks, at.getDistanceFrom (downAt) > 3.0f);
    }
    inline void pump (int ms)
    {
        const auto end = Time::getMillisecondCounter() + (uint32) ms;
        while (Time::getMillisecondCounter() < end)
        {
            while (juce::detail::dispatchNextMessageOnSystemQueue (true)) {}
            Thread::sleep (2);
        }
    }
    struct GestureCount : public AudioProcessorListener
    {
        int begins = 0, ends = 0, changes = 0;
        void audioProcessorParameterChanged (AudioProcessor*, int, float) override { ++changes; }
        void audioProcessorChanged (AudioProcessor*, const ChangeDetails&) override {}
        void audioProcessorParameterChangeGestureBegin (AudioProcessor*, int) override { ++begins; }
        void audioProcessorParameterChangeGestureEnd (AudioProcessor*, int) override { ++ends; }
    };

    inline String run (const File& dir, const std::function<void (Component&, const File&)>& save)
    {
        using namespace AuditionFx;
        String log;
        int bad = 0;
        auto check = [&] (const String& what, bool ok) { log << (ok ? "ok      " : "ERRORE  ") << what << "\n"; if (! ok) ++bad; };
        auto parse = [&] (const char* t, const char* unit, double want)
        {
            double v = 0.0;
            const bool ok = parseTypedValue (t, unit, v);
            check ("scritto \"" + String (t) + "\" [" + unit + "] = " + String (v, 3), ok && std::abs (v - want) < 1.0e-6);
        };
        parse ("3,5", "dB", 3.5); parse ("3.5 dB", "dB", 3.5); parse ("-12", "dB", -12); parse ("- 6,25 dB", "dB", -6.25); parse ("2k", "Hz", 2000);
        parse ("2k5", "Hz", 2500); parse ("1.2 kHz", "Hz", 1200); parse ("4:1", ":1", 4); parse ("0,3 s", "ms", 300); parse ("250 ms", "s", 0.25); parse ("+3", "dB", 3);
        { double v; check ("testo senza numero rifiutato", ! parseTypedValue ("abc", "dB", v) && ! parseTypedValue ("", "dB", v) && ! parseTypedValue ("-", "dB", v)); }

        auto makeSlot = []
        {
            auto s = std::make_unique<PluginSlot>();
            s->description = describe (infos()[2]);
            s->instance = create (s->description);
            s->instance->setRateAndBufferSizeDetails (48000.0, 480);
            s->instance->prepareToPlay (48000.0, 480);
            return s;
        };
        auto slot = makeSlot();
        GestureCount gestures;
        slot->instance->addListener (&gestures);
        const auto& params = slot->instance->getParameters();
        auto values = [&] { std::vector<float> v; for (auto* q : params) v.push_back (q->getValue()); return v; };

        PropertiesFile::Options opts;
        opts.millisecondsBeforeSaving = -1;
        PropertiesFile props (dir.getChildFile ("finestre.settings"), opts);
        props.clear();
        PluginWindow::Placement place { &props, "traccia:prova|x|0", "x", nullptr, 0 };
        auto open = [&] { return std::make_unique<PluginWindow> (*slot, "prova", [] (PluginWindow*) {}, place); };
        auto editorOf = [&] { return dynamic_cast<EditorBase*> (slot->instance->getActiveEditor()); };

        auto win = open();
        win->linkPower ([&] { slot->bypassed = ! slot->bypassed.load(); }, [] { return true; });
        auto* ed = editorOf();
        ValueSlider* k = nullptr;
        for (auto* c : ed->getChildren()) if (auto* s = dynamic_cast<ValueSlider*> (c); s != nullptr && s->isRotary() && k == nullptr) k = s;
        check ("finestra e manopola", ed != nullptr && k != nullptr);
        if (k == nullptr) return log;
        pump (1900);   // animazione di apertura

        const int left = ModifierKeys::leftButtonModifier, right = ModifierKeys::rightButtonModifier, shift = ModifierKeys::shiftModifier;
        const auto c = k->numberArea().getCentre();
        const double def = k->getDoubleClickReturnValue();

        // clic sul numero
        k->mouseDown (mouse (*k, c, c, left)); k->mouseUp (mouse (*k, c, c, left));
        check ("clic: aspetta un eventuale doppio clic", ! k->isEditing() && k->isWaitingToOpen());
        pump (MouseEvent::getDoubleClickTimeout() + 80);
        check ("clic sul numero apre il campo", k->isEditing());
        save (*ed, dir.getChildFile ("cmd_campo.png"));
        gestures = {};
        k->getField()->setText ("-33,5 dB"); k->getField()->onReturnKey();
        check ("Invio conferma: " + String (k->getValue(), 2), std::abs (k->getValue() + 33.5) < 0.01 && ! k->isEditing());
        check ("con inizio e fine del gesto", gestures.begins == 1 && gestures.ends == 1);
        k->keyPressed (KeyPress (KeyPress::returnKey));
        check ("Invio sulla manopola apre il campo", k->isEditing());
        k->getField()->setText ("-10"); k->getField()->onEscapeKey();
        check ("Esc annulla", std::abs (k->getValue() + 33.5) < 0.01 && ! k->isEditing());
        k->openField(); k->getField()->setText ("999"); k->getField()->onReturnKey();
        check ("fuori scala viene limitato: " + String (k->getValue(), 2), k->getValue() == k->getMaximum());
        k->openField(); k->getField()->setText ("ciao"); k->getField()->onReturnKey();
        check ("testo non valido: resta il valore", k->getValue() == k->getMaximum());

        // doppio clic
        k->mouseDown (mouse (*k, c, c, left)); k->mouseUp (mouse (*k, c, c, left));
        k->mouseDown (mouse (*k, c, c, left, 2)); k->mouseUp (mouse (*k, c, c, left, 2)); k->mouseDoubleClick (mouse (*k, c, c, left, 2));
        pump (MouseEvent::getDoubleClickTimeout() + 80);
        check ("doppio clic: predefinito e nessun campo", ! k->isEditing() && std::abs (k->getValue() - def) < 0.01);

        // trascinamento normale e fine
        auto drag = [&] (int mods)
        {
            k->setValue (def, sendNotificationSync);
            const double p0 = k->valueToProportionOfLength (k->getValue());
            k->mouseDown (mouse (*k, c, c, left | mods));
            for (int i = 1; i <= 40; ++i) k->mouseDrag (mouse (*k, c.translated (0.0f, (float) -i), c, left | mods));
            const auto end = c.translated (0.0f, -40.0f);
            k->mouseUp (mouse (*k, end, c, left | mods));
            return k->valueToProportionOfLength (k->getValue()) - p0;
        };
        const double coarse = drag (0), fine = drag (shift);
        check ("trascinamento 40 px: " + String (coarse, 4) + ", con Maiusc " + String (fine, 4), std::abs (coarse - 40.0 / 220.0) < 1.0e-3 && std::abs (fine - coarse * 0.125) < 1.0e-3);
        pump (MouseEvent::getDoubleClickTimeout() + 80);
        check ("dopo un trascinamento il campo non si apre", ! k->isEditing());
        // Maiusc premuto e lasciato a meta': nessun salto
        k->setValue (def, sendNotificationSync);
        k->mouseDown (mouse (*k, c, c, left));
        double prev = k->valueToProportionOfLength (k->getValue()), jump = 0.0;
        for (int i = 1; i <= 60; ++i)
        {
            k->mouseDrag (mouse (*k, c.translated (0.0f, (float) -i), c, left | (i > 20 && i <= 40 ? shift : 0)));
            const double now = k->valueToProportionOfLength (k->getValue());
            jump = jmax (jump, std::abs (now - prev)); prev = now;
        }
        k->mouseUp (mouse (*k, c.translated (0.0f, -60.0f), c, left));
        check ("Maiusc a meta' trascinamento: passo massimo " + String (jump, 4), jump < 1.2 / 220.0);
        // il tasto destro non muove la manopola (il menu e' chiuso subito)
        const double v0 = k->getValue();
        k->mouseDown (mouse (*k, c, c, right)); k->mouseDrag (mouse (*k, c.translated (0.0f, -50.0f), c, right)); k->mouseUp (mouse (*k, c.translated (0.0f, -50.0f), c, right));
        PopupMenu::dismissAllActiveMenus(); pump (60);
        check ("clic destro: il valore non cambia", k->getValue() == v0);

        // A/B
        const auto a = values();
        gestures = {};
        ed->bBtn.onClick();
        check ("B parte uguale ad A (nessun parametro toccato)", values() == a && gestures.changes == 0 && ed->bBtn.getToggleState());
        k->setTyped ("-50");
        const auto b = values();
        gestures = {};
        ed->aBtn.onClick();
        check ("torna ad A", values() == a && gestures.begins == 1 && gestures.ends == 1);
        ed->bBtn.onClick();
        check ("torna a B", values() == b);
        ed->copyCompare(); ed->aBtn.onClick();
        check ("copia B su A", values() == b);

        // ripristino
        ed->resetBtn.onClick();
        bool allDef = true;
        for (auto* q : params) allDef = allDef && std::abs (q->getValue() - q->getDefaultValue()) < 1.0e-5f;
        check ("Reset porta ai predefiniti e diventa Annulla", allDef && ed->canUndoReset() && ed->resetBtn.getButtonText() == "Annulla");
        save (*ed, dir.getChildFile ("cmd_annulla.png"));
        ed->resetBtn.onClick();
        check ("Annulla rimette i valori di prima", values() == b && ed->resetBtn.getButtonText() == "Reset");

        // accensione
        ed->powerBtn.onClick();
        pump (400);
        check ("spento dalla finestra", slot->bypassed.load() && ! ed->powerBtn.getToggleState());
        save (*ed, dir.getChildFile ("cmd_spento.png"));
        slot->bypassed = false;   // come dalla finestra principale
        pump (400);
        check ("riacceso da fuori: il pulsante segue", ed->powerBtn.getToggleState());

        // posizione e misura
        win->setBounds (win->getBounds().withPosition (333, 222).withSize (roundToInt (ed->getWidth() * 0.8), roundToInt (ed->getHeight() * 0.8)));
        const auto kept = win->getBounds();
        ed->bBtn.onClick();
        win = nullptr;
        win = open();
        ed = editorOf();
        check ("riaperta dove stava: " + win->getBounds().toString() + " (era " + kept.toString() + ")", win->getPosition() == kept.getPosition() && std::abs (win->getWidth() - kept.getWidth()) <= 1);
        check ("A/B ricordato dopo la chiusura", ed != nullptr && ed->bBtn.getToggleState());
        check ("senza collegamento niente pulsante di accensione", ed != nullptr && ! ed->powerBtn.isVisible());
        win = nullptr;
        slot->instance->removeListener (&gestures);

        float widest = 0.0f;
        for (auto& i : infos()) widest = jmax (widest, GlyphArrangement::getStringWidth (Font (FontOptions ("Segoe UI Semibold", 22.0f, Font::plain)), i.name));
        check ("il nome piu' lungo (" + String (widest, 0) + " px) sta nella testata piu' stretta (830)", widest <= (float) (830 - (EditorBase::LevelMeter::width + 12) - 10 - 66 - 8 - 56 - 12 - 98));

        // foto con audio, puntatore sul grafico e pulsante di accensione (solo su richiesta: BQ_FX_SHOTS=1)
        if (SystemStats::getEnvironmentVariable ("BQ_FX_SHOTS", {}).isNotEmpty())
            for (int fxIndex = 0; fxIndex < (int) infos().size(); ++fxIndex)
            {
                auto s = std::make_unique<PluginSlot>();
                s->description = describe (infos()[(size_t) fxIndex]);
                s->instance = create (s->description);
                s->instance->setRateAndBufferSizeDetails (48000.0, 480);
                s->instance->prepareToPlay (48000.0, 480);
                PluginWindow fw (*s, "prova", [] (PluginWindow*) {});
                fw.linkPower ([] {}, [] { return true; });
                auto* fe = dynamic_cast<EditorBase*> (s->instance->getActiveEditor());
                AudioBuffer<float> buf (2, 480);
                MidiBuffer midi;
                Random rnd (5);
                double t = 0.0;
                for (int blockNo = 0; blockNo < 230; ++blockNo)
                {
                    for (int i = 0; i < 480; ++i, t += 1.0 / 48000.0)
                    {
                        double v = 0.0;
                        for (int h = 1; h <= 24; ++h) v += std::sin (MathConstants<double>::twoPi * 180.0 * h * t) / h;
                        const float e = (float) (0.3 * std::pow (0.5 + 0.5 * std::sin (MathConstants<double>::twoPi * 0.45 * t), 2.0) * v), n = (rnd.nextFloat() - 0.5f) * 0.05f;
                        buf.setSample (0, i, e + n); buf.setSample (1, i, e * 0.8f - n);
                    }
                    s->instance->processBlock (buf, midi);
                    pump (10);
                }
                const bool graph = fe != nullptr && fe->testPointer (0.62f, 0.45f);
                log << "foto " << infos()[(size_t) fxIndex].name << (graph ? "  (con puntatore)" : "") << "\n";
                if (fe != nullptr) save (*fe, dir.getChildFile ("vivo" + String (fxIndex) + ".png"));
            }

        const Array<Rectangle<int>> screens { Rectangle<int> (0, 0, 1920, 1040), Rectangle<int> (1920, 0, 1280, 984) };
        const Rectangle<int> w (0, 0, 900, 400);
        auto at = [&] (int x, int y) { return WindowMemory::onScreen (w.withPosition (x, y), 32, screens).getPosition(); };
        check ("schermo: posizione valida lasciata com'e'", at (100, 100) == Point<int> (100, 100) && at (2000, 50) == Point<int> (2000, 50) && at (-300, 100) == Point<int> (-300, 100));
        check ("schermo staccato: rientra tutta", at (4000, 300) == Point<int> (2300, 300) && at (-3000, 100) == Point<int> (0, 100) && at (100, -900) == Point<int> (100, 32) && at (100, 3000) == Point<int> (100, 640));

        log << (bad == 0 ? "tutto a posto\n" : String (bad) + " errori\n");
        return log;
    }
}
