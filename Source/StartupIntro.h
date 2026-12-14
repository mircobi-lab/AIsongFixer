// Animazione d'avvio dello Standalone: logo MBSTUDIO91, triangoli che si allontanano, dissolvenza.
// La stessa funzione disegna la finestra (tutte le piattaforme) e il display del Push 2.
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace asf::intro
{
constexpr double duration = 3.0; // secondi

// Disegna il frame dell'animazione al tempo t (secondi) dentro area
void paint (juce::Graphics&, juce::Rectangle<float> area, double t);

// Finestra d'avvio: copre l'editor per la durata dell'animazione, senza bloccare i clic
class StartupSplash final : public juce::Component, private juce::Timer
{
public:
    StartupSplash();
    void paint (juce::Graphics&) override;

private:
    void timerCallback() override;
    double elapsed() const;

    double startTime = 0.0;
};
} // namespace asf::intro
