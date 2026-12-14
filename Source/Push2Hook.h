// Gancio per il Push 2: l'editor lo usa senza conoscerne l'implementazione.
// L'implementazione (libusb, MIDI) sta solo nel target Standalone, che la registra all'avvio.
// Plugin VST3 e AU non la includono, quindi non dipendono da libusb.
#pragma once

#include <functional>
#include <memory>

class FixerProcessor;

struct Push2Hook
{
    virtual ~Push2Hook() = default;
};

using Push2Factory = std::function<std::unique_ptr<Push2Hook> (FixerProcessor&)>;

// Vuota nei plugin; impostata da Push2Standalone.cpp solo nello Standalone
extern Push2Factory push2Factory;
