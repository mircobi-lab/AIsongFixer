// MBStudio91 AI Song Fixer · il Push 2 come pannello completo: display, tasti, manopole, pad.
//
// Solo Standalone: il Push si collega alla porta MIDI del computer, cosa che un plugin in un host non fa.
// Numeri dei controlli: mappa Ableton (doc/Push2-map.json nel repo Ableton/push-interface).
//
// Pagine (tasti sopra il display, CC 102..105):
//   0 MIX      manopole 1-8: mud, harsh, sens, fizz, deess, vocal, air, warmth
//   1 PULIZIA  manopole 1-6: fizzfreq, lowcut, bassmono, input, mix, ceiling
//   2 LIMITER  manopole 1-4: ceiling, output, mix, limiter (sopra 0 acceso, sotto 0 spento)
//   3 FILE     manopola 1: posizione del brano
// Sempre: manopola master (CC 79) = output; CC 106 A/B originale, 107 fair compare, 108 delta,
// 109 limiter; play (85), stop (29), loop (56); pad 36..43 = preset di fabbrica.
#pragma once

#include "PluginProcessor.h"
#include "Push2Hook.h"
#include "push2/Push2Display.h"
#include <juce_audio_devices/juce_audio_devices.h>
#include <array>
#include <memory>

class Push2Surface final : public Push2Hook,
                           private juce::Timer,
                           private juce::MidiInputCallback
{
public:
    explicit Push2Surface (FixerProcessor&);
    ~Push2Surface() override;

    /** Cerca il Push ogni 2 secondi finche' non lo trova; chiamare una volta dall'editor. */
    void start();
    /** Luci spente, display libero, modalita' Live: il Push torna com'era. */
    void stop();
    bool isConnected() const { return input != nullptr && output != nullptr; }

    /** Immagine 960x160 del display (pubblica per la prova e per lo screenshot). */
    juce::Image render();

    enum class Page { mix, pulizia, limiter, file, count };
    Page getPage() const { return page; }
    void setPage (Page);

private:
    void timerCallback() override;               // 25 volte al secondo: LED e display
    void handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage&) override;
    void handleMidi (const juce::MidiMessage&);  // sul thread dei messaggi
    void tryOpen();
    void attach();
    void sendRaw (const juce::MidiMessage&);

    void onButton (int cc);
    void onEncoder (int index, int delta);
    void onPad (int note);
    void stepParam (const char* id, int delta);
    void toggleParam (const char* id);
    float paramValue (const char* id) const;
    juce::String labelOf (int index);
    juce::String valueOf (int index);
    const char* paramIdOf (int index) const;
    void updateLeds (bool force);
    void setLed (int cc, int colour, bool force);
    void playIntroLeds (double elapsed);         // animazione d'avvio sui pad: verde + blu scuro
    void sendPalette();                          // blu scuro personalizzato nella tavolozza del Push
    void resetParam (const char* id);            // torna al valore di fabbrica
    void resetPage();                            // tutte le manopole della pagina
    void resetAll();                             // tutti i parametri
    void stepPreset (int delta);
    void stepPage (int delta);
    float normalisedOf (int index);              // 0..1 per la barra sotto ogni cella del display

    FixerProcessor& proc;
    juce::WeakReference<Push2Surface>::Master masterReference;
    friend class juce::WeakReference<Push2Surface>;

    std::unique_ptr<juce::MidiInput> input;
    std::unique_ptr<juce::MidiOutput> output;
    std::unique_ptr<Push2Display> display;
    juce::String connectedName;
    int scanTicks = 0;
    Page page = Page::mix;
    std::array<int, 128> ledSent {};            // ultimo colore mandato per ogni CC (0..127)
    double introStart = 0.0;                    // inizio dell'animazione sul display (secondi)
    bool introLeds = false;                     // true mentre l'animazione d'avvio gira sui LED
    bool shiftHeld = false;                     // SHIFT premuto: manopole in passi fini
    int lastProgram = -1;
    bool lastPlaying = false;
    bool lastLoop = false;
};
