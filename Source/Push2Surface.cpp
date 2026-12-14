// MBStudio91 AI Song Fixer · il Push 2 come pannello completo (vedi Push2Surface.h)
#include "Push2Surface.h"
#include "push2/Push2Protocol.h"
#include "StartupIntro.h"

namespace
{
// numeri dei controlli (Push2-map.json)
constexpr int upperPageCC = 102;   // 102..105: pagine
constexpr int abCC = 106, fairCC = 107, deltaCC = 108, limitCC = 109;
constexpr int playCC = 85, stopCC = 29, loopCC = 56;
constexpr int firstPresetNote = 36; // pad 36..43: preset di fabbrica

// colori della tavolozza di fabbrica del Push 2
constexpr int colourOff = 0, colourDark = 124, colourBlue = 125, colourGreen = 126, colourRed = 127;

juce::MidiMessage sysexOf (const push2::Bytes& bytes)
{
    return juce::MidiMessage::createSysExMessage (bytes.data() + 1, (int) bytes.size() - 2);
}

// Stesse regole di Sample Forge (ControllerLeds::detect): porta Push 2 in modalita' User
bool isPushPort (const juce::String& name)
{
    const auto s = name.toLowerCase();
    const bool port2 = s.contains ("midiout2") || s.contains ("midiin2") || s.contains ("port 2");
    const bool isPush2 = s.contains ("push 2") || s.contains ("push2") || s.contains ("push 3") || s.contains ("push3");
    return isPush2 && (s.contains ("user") || port2);
}

// Registro su file, come Sample Forge: serve a capire perche' un Push non si collega
void logPush (const juce::String& line)
{
    auto f = juce::FileLogger::getSystemLogFileFolder().getChildFile ("MBStudio91").getChildFile ("AIsongFixer-Push2.log");
    f.getParentDirectory().createDirectory();
    if (f.getSize() > 200000) f.deleteFile();
    f.appendText (juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H:%M:%S  ") + line + "\n", false, false, "\n");
}

bool isDbParam (const juce::String& id)
{
    return id == "input" || id == "output" || id == "ceiling";
}

bool isHzParam (const juce::String& id)
{
    return id == "fizzfreq" || id == "lowcut";
}

juce::String formatDb (float v)
{
    return (v >= 0 ? "+" : "") + juce::String (v, 1) + " DB";
}

juce::String formatTime (double seconds)
{
    const int s = juce::roundToInt (seconds);
    return juce::String::formatted ("%02d:%02d", s / 60, s % 60);
}
} // namespace

//==============================================================================
Push2Surface::Push2Surface (FixerProcessor& p) : proc (p)
{
    ledSent.fill (-1);
}

Push2Surface::~Push2Surface()
{
    stop();
}

void Push2Surface::start()
{
    introStart = juce::Time::getMillisecondCounterHiRes() / 1000.0;
    startTimer (40); // 25 volte al secondo
    tryOpen();
}

void Push2Surface::stop()
{
    stopTimer();
    if (isConnected())
    {
        // luci spente, modalita' Live: il Push torna com'era
        for (int cc = 0; cc < 128; ++cc) sendRaw (juce::MidiMessage::controllerEvent (1, cc, 0));
        for (int note = 36; note < 100; ++note) sendRaw (juce::MidiMessage::noteOn (1, note, (juce::uint8) 0));
        sendRaw (sysexOf (push2::setMidiMode (push2::midiModeLive)));
        juce::Thread::sleep (100); // lascia uscire i messaggi prima di azzerare l'USB
    }
    if (display != nullptr) display->setResetOnClose (true);
    display.reset();
    if (input != nullptr) input->stop();
    input.reset();
    output.reset();
    connectedName.clear();
    scanTicks = 0;
    ledSent.fill (-1);
}

//==============================================================================
void Push2Surface::tryOpen()
{
    // registra le porte viste solo quando la lista cambia (la scansione gira ogni 2 secondi)
    static juce::String lastListing;
    juce::StringArray ins, outs;
    for (auto& d : juce::MidiInput::getAvailableDevices()) ins.add (d.name);
    for (auto& d : juce::MidiOutput::getAvailableDevices()) outs.add (d.name);
    const auto listing = "IN: " + ins.joinIntoString (" | ") + "  OUT: " + outs.joinIntoString (" | ");
    if (listing != lastListing) { lastListing = listing; logPush ("porte MIDI viste: " + listing); }

    std::unique_ptr<juce::MidiInput> in;
    std::unique_ptr<juce::MidiOutput> out;
    juce::String name;

    for (auto& d : juce::MidiInput::getAvailableDevices())
        if (isPushPort (d.name)) { in = juce::MidiInput::openDevice (d.identifier, this); name = d.name; break; }

    for (auto& d : juce::MidiOutput::getAvailableDevices())
        if (isPushPort (d.name)) { out = juce::MidiOutput::openDevice (d.identifier); break; }

    if (in == nullptr || out == nullptr)
    {
        if (in != nullptr || out != nullptr)
            logPush ("Push trovato ma una porta non si apre: IN " + juce::String (in != nullptr ? "ok" : "no") + ", OUT " + juce::String (out != nullptr ? "ok" : "no"));
        return;
    }

    input = std::move (in);
    output = std::move (out);
    input->start();
    connectedName = name;
    logPush ("Push collegato sulla porta: " + name);
    attach();
}

void Push2Surface::attach()
{
    sendRaw (sysexOf (push2::setMidiMode (push2::midiModeUser)));
    sendRaw (sysexOf (push2::setTouchStripConfig (push2::stripPitchBend)));

    if (display == nullptr && juce::SystemStats::getEnvironmentVariable ("SF_NO_PUSH_DISPLAY", {}).isEmpty())
        display = std::make_unique<Push2Display>();

    lastProgram = -1;
    ledSent.fill (-1);
    introStart = juce::Time::getMillisecondCounterHiRes() / 1000.0;
    updateLeds (true);
}

void Push2Surface::sendRaw (const juce::MidiMessage& m)
{
    if (output != nullptr) output->sendMessageNow (m);
}

//==============================================================================
// Thread MIDI: si passa al thread dei messaggi, come le altre parti dell'interfaccia
void Push2Surface::handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage& m)
{
    juce::WeakReference<Push2Surface> weak (this);
    juce::MessageManager::callAsync ([weak, m]
    {
        if (weak != nullptr) weak->handleMidi (m);
    });
}

void Push2Surface::handleMidi (const juce::MidiMessage& m)
{
    if (m.isNoteOn() && m.getVelocity() > 0)
    {
        onPad (m.getNoteNumber());
        return;
    }

    if (m.isController())
    {
        const int cc = m.getControllerNumber();
        const int value = m.getControllerValue();

        if (cc >= push2::trackEncoderCC && cc < push2::trackEncoderCC + push2::numTrackEncoders)
        {
            onEncoder (cc - push2::trackEncoderCC, push2::encoderDelta (value));
            return;
        }

        if (cc == push2::masterEncoderCC)
        {
            stepParam ("output", push2::encoderDelta (value));
            return;
        }

        if (value > 0) onButton (cc);
    }
}

//==============================================================================
void Push2Surface::setPage (Page p)
{
    page = p;
    updateLeds (true);
}

void Push2Surface::onButton (int cc)
{
    if (cc >= upperPageCC && cc < upperPageCC + 4)
    {
        setPage ((Page) (cc - upperPageCC));
        return;
    }

    switch (cc)
    {
        case abCC:     toggleParam ("bypass"); break;
        case fairCC:   toggleParam ("fair");   break;
        case deltaCC:  toggleParam ("delta");  break;
        case limitCC:  toggleParam ("limit");  break;

        case playCC:
            if (proc.filePlayer.isLoaded())
            {
                if (proc.filePlayer.isPlaying()) proc.filePlayer.stop();
                else proc.filePlayer.play();
            }
            break;

        case stopCC:
            proc.filePlayer.stop();
            proc.filePlayer.setPosition (0.0);
            break;

        case loopCC:
            proc.filePlayer.setLooping (! proc.filePlayer.isLooping());
            break;

        default: break;
    }
}

void Push2Surface::onEncoder (int index, int delta)
{
    if (page == Page::file)
    {
        if (index == 0 && proc.filePlayer.isLoaded())
        {
            const double len = proc.filePlayer.getLength();
            const double pos = juce::jlimit (0.0, len, proc.filePlayer.getPosition() + delta * len * 0.01);
            proc.filePlayer.setPosition (pos);
        }
        return;
    }

    if (const char* id = paramIdOf (index)) stepParam (id, delta);
}

void Push2Surface::onPad (int note)
{
    const int preset = note - firstPresetNote;
    if (preset >= 0 && preset < 8 && preset < proc.getNumPrograms())
        proc.setCurrentProgram (preset);
}

//==============================================================================
// Parametri: le manopole usano la scala normalizzata, cosi' anche le scale logaritmiche (Hz) sono uniformi
const char* Push2Surface::paramIdOf (int index) const
{
    static const char* mix[]     = { "mud", "harsh", "sens", "fizz", "deess", "vocal", "air", "warmth" };
    static const char* pulizia[] = { "fizzfreq", "lowcut", "bassmono", "input", "mix", "ceiling" };
    static const char* limiter[] = { "ceiling", "output", "mix", "limit" };

    switch (page)
    {
        case Page::mix:     return index < 8 ? mix[index] : nullptr;
        case Page::pulizia: return index < 6 ? pulizia[index] : nullptr;
        case Page::limiter: return index < 4 ? limiter[index] : nullptr;
        case Page::file:
        case Page::count:   break;
    }
    return nullptr;
}

float Push2Surface::paramValue (const char* id) const
{
    return proc.apvts.getRawParameterValue (id)->load();
}

void Push2Surface::stepParam (const char* id, int delta)
{
    auto* param = proc.apvts.getParameter (id);
    if (param == nullptr || delta == 0) return;

    const auto range = proc.apvts.getParameterRange (id);
    if (juce::String (id) == "limit")
    {
        param->setValueNotifyingHost (delta > 0 ? 1.0f : 0.0f);
        return;
    }

    const float norm = range.convertTo0to1 (paramValue (id));
    param->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, norm + 0.01f * (float) delta));
}

void Push2Surface::toggleParam (const char* id)
{
    if (auto* param = proc.apvts.getParameter (id))
        param->setValueNotifyingHost (paramValue (id) > 0.5f ? 0.0f : 1.0f);
}

//==============================================================================
juce::String Push2Surface::labelOf (int index)
{
    if (page == Page::file) return index == 0 ? "POSIZIONE" : juce::String();
    const char* id = paramIdOf (index);
    if (id == nullptr) return {};

    const juce::String s (id);
    if (s == "mud") return "MUD";
    if (s == "harsh") return "HARSH";
    if (s == "sens") return "SENS";
    if (s == "fizz") return "FIZZ";
    if (s == "fizzfreq") return "FIZZ FREQ";
    if (s == "deess") return "DE-ESS";
    if (s == "vocal") return "VOCAL";
    if (s == "air") return "AIR";
    if (s == "warmth") return "WARMTH";
    if (s == "lowcut") return "LOW CUT";
    if (s == "bassmono") return "BASS MONO";
    if (s == "input") return "INPUT";
    if (s == "mix") return "MIX";
    if (s == "ceiling") return "CEILING";
    if (s == "output") return "OUTPUT";
    if (s == "limit") return "LIMITER";
    return s.toUpperCase();
}

juce::String Push2Surface::valueOf (int index)
{
    if (page == Page::file)
    {
        if (index != 0) return {};
        return formatTime (proc.filePlayer.getPosition()) + " / " + formatTime (proc.filePlayer.getLength());
    }
    const char* id = paramIdOf (index);
    if (id == nullptr) return {};

    const juce::String s (id);
    const float v = paramValue (id);
    if (s == "limit") return v > 0.5f ? "ON" : "OFF";
    if (isDbParam (s)) return formatDb (v);
    if (isHzParam (s)) return juce::String (juce::roundToInt (v)) + " HZ";
    return juce::String (juce::roundToInt (v * 100)) + "%";
}

//==============================================================================
void Push2Surface::setLed (int cc, int colour, bool force)
{
    if (! force && ledSent[(size_t) cc] == colour) return;
    ledSent[(size_t) cc] = colour;
    sendRaw (juce::MidiMessage::controllerEvent (1, cc, (juce::uint8) colour));
}

void Push2Surface::updateLeds (bool force)
{
    if (! isConnected()) return;

    for (int i = 0; i < 4; ++i)
        setLed (upperPageCC + i, (int) page == i ? colourBlue : colourDark, force);

    setLed (abCC,    proc.apvts.getRawParameterValue ("bypass")->load() > 0.5f ? colourBlue : colourDark, force);
    setLed (fairCC,  proc.apvts.getRawParameterValue ("fair")->load() > 0.5f ? colourGreen : colourDark, force);
    setLed (deltaCC, proc.apvts.getRawParameterValue ("delta")->load() > 0.5f ? colourGreen : colourDark, force);
    setLed (limitCC, proc.apvts.getRawParameterValue ("limit")->load() > 0.5f ? colourGreen : colourDark, force);
    setLed (playCC,  proc.filePlayer.isPlaying() ? colourGreen : colourDark, force);
    setLed (loopCC,  proc.filePlayer.isLooping() ? colourGreen : colourDark, force);
    setLed (stopCC,  colourOff, force);

    const int program = proc.getCurrentProgram();
    if (program != lastProgram || force)
    {
        lastProgram = program;
        for (int i = 0; i < 8; ++i)
        {
            const int colour = (i == program && i < proc.getNumPrograms()) ? colourGreen : colourOff;
            sendRaw (juce::MidiMessage::noteOn (1, firstPresetNote + i, (juce::uint8) colour));
        }
    }
}

//==============================================================================
juce::Image Push2Surface::render()
{
    const int w = push2::displayWidth, h = push2::displayHeight;
    juce::Image img (juce::Image::RGB, w, h, true);
    juce::Graphics g (img);
    g.fillAll (juce::Colours::black);

    // animazione d'avvio sul display, poi il pannello
    const double introElapsed = juce::Time::getMillisecondCounterHiRes() / 1000.0 - introStart;
    if (introElapsed < asf::intro::duration)
    {
        asf::intro::paint (g, juce::Rectangle<float> (0.0f, 0.0f, (float) w, (float) h), introElapsed);
        return img;
    }

    const juce::Font label (juce::FontOptions (13.0f));
    const juce::Font value (juce::FontOptions (26.0f));

    // intestazione: nome, pagina, stato e tempo
    g.setColour (juce::Colours::white);
    g.setFont (juce::FontOptions (16.0f));
    g.drawText ("AI SONG FIXER", 8, 0, 300, 24, juce::Justification::centredLeft);

    static const char* pageNames[] = { "MIX", "PULIZIA", "LIMITER", "FILE" };
    g.setColour (juce::Colour (0xff9b9da2));
    g.drawText (pageNames[(int) page], 0, 0, w, 24, juce::Justification::centred);

    const bool loaded = proc.filePlayer.isLoaded();
    const juce::String status = ! loaded ? juce::String ("NESSUN BRANO")
                                         : (proc.filePlayer.isPlaying() ? juce::String ("PLAY") : juce::String ("PAUSA"));
    const juce::String time = loaded ? formatTime (proc.filePlayer.getPosition()) + " / " + formatTime (proc.filePlayer.getLength())
                                     : juce::String();
    g.setColour (juce::Colours::white);
    g.drawText (status + "   " + time, w - 360, 0, 352, 24, juce::Justification::centredRight);

    // forma d'onda con testina di riproduzione
    const auto& overview = proc.filePlayer.getOverview();
    const juce::Rectangle<int> wave (8, 28, w - 16, 80);
    g.setColour (juce::Colour (0xff050506));
    g.fillRect (wave);
    if (! overview.empty())
    {
        g.setColour (juce::Colour (0xff3d8bff));
        const float mid = (float) wave.getCentreY();
        const float half = wave.getHeight() * 0.5f;
        const int n = (int) overview.size();
        for (int x = 0; x < wave.getWidth(); ++x)
        {
            const int i = juce::jlimit (0, n - 1, x * n / juce::jmax (1, wave.getWidth()));
            const float amp = juce::jlimit (0.0f, 1.0f, overview[(size_t) i]) * half;
            g.drawVerticalLine (wave.getX() + x, mid - amp, mid + amp);
        }
        if (loaded && proc.filePlayer.getLength() > 0.0)
        {
            const float px = wave.getX() + (float) (proc.filePlayer.getPosition() / proc.filePlayer.getLength()) * wave.getWidth();
            g.setColour (juce::Colours::white);
            g.drawVerticalLine (juce::roundToInt (px), (float) wave.getY(), (float) wave.getBottom());
        }
    }

    // le 8 celle di controllo: nome e valore della manopola
    const int cellW = w / 8;
    for (int i = 0; i < 8; ++i)
    {
        const juce::Rectangle<int> cell (i * cellW + 4, 116, cellW - 8, h - 120);
        g.setColour (juce::Colour (0xff26282b));
        g.drawRect (cell, 1);
        g.setColour (juce::Colour (0xff9b9da2));
        g.setFont (label);
        g.drawText (labelOf (i), cell.withHeight (18), juce::Justification::centred);
        g.setColour (juce::Colours::white);
        g.setFont (value);
        g.drawText (valueOf (i), cell.withTrimmedTop (18), juce::Justification::centred);
    }

    return img;
}

//==============================================================================
void Push2Surface::timerCallback()
{
    // Verifica grafica senza Push: ASF_PUSH2_SNAPSHOT=percorso.png salva il display una volta
    static bool snapshotDone = false;
    const double snapshotAt = juce::SystemStats::getEnvironmentVariable ("ASF_PUSH2_SNAPSHOT_AT", {}).getDoubleValue();
    if (! snapshotDone && juce::Time::getMillisecondCounterHiRes() / 1000.0 - introStart >= snapshotAt)
    {
        const auto path = juce::SystemStats::getEnvironmentVariable ("ASF_PUSH2_SNAPSHOT", {});
        if (path.isNotEmpty())
        {
            snapshotDone = true;
            const auto track = juce::SystemStats::getEnvironmentVariable ("ASF_PUSH2_LOAD", {});
            juce::String error;
            if (track.isNotEmpty() && ! proc.filePlayer.isLoaded()) proc.filePlayer.load (juce::File (track), error);
            juce::FileOutputStream out { juce::File (path) };
            if (out.openedOk())
            {
                out.setPosition (0);
                out.truncate();
                juce::PNGImageFormat().writeImageToStream (render(), out);
            }
        }
    }

    if (! isConnected())
    {
        if (++scanTicks >= 50) // ogni 2 secondi
        {
            scanTicks = 0;
            tryOpen();
        }
        return;
    }

    updateLeds (false);
    if (display != nullptr)
    {
        static juce::String lastDisplayError;
        const auto error = display->getLastError();
        if (error != lastDisplayError)
        {
            lastDisplayError = error;
            logPush ("display: " + (error.isEmpty() ? juce::String ("ok") : error));
        }
        display->setImage (render());
    }
}
