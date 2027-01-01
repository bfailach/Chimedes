#include "audio/MidiOutSender.h"

#include <algorithm>

namespace chimedes::audio
{

MidiOutSender::MidiOutSender (AudioEngine& engineToUse)
    : juce::Thread ("MIDI out"), engine (engineToUse)
{
}

MidiOutSender::~MidiOutSender()
{
    stop();
}

void MidiOutSender::start (std::function<void (const juce::MidiMessage&)> send)
{
    stop();

    sendToDevice = std::move (send);
    engine.getMidiOutQueue().readAll ([] (const MidiOutNote&) {});   // leftovers of the previous device
    startThread (juce::Thread::Priority::highest);
    engine.setMidiOutEnabled (true);
}

void MidiOutSender::stop()
{
    if (! isSending())
        return;

    engine.setMidiOutEnabled (false);
    stopThread (2000);
    sendToDevice = nullptr;
}

void MidiOutSender::run()
{
    const auto send = [this] (int channel, int pitch, int velocity)
    {
        sendToDevice (velocity > 0 ? juce::MidiMessage::noteOn (channel, pitch, static_cast<juce::uint8> (velocity))
                                   : juce::MidiMessage::noteOff (channel, pitch));
    };

    MidiNoteGate gate;
    std::vector<MidiOutNote> waiting;   // by time; each block brings one track after another

    while (! threadShouldExit())
    {
        engine.getMidiOutQueue().readAll ([&waiting] (const MidiOutNote& note)
        {
            const auto place = std::upper_bound (waiting.begin(), waiting.end(), note,
                                                 [] (const MidiOutNote& a, const MidiOutNote& b) { return a.timeMs < b.timeMs; });
            waiting.insert (place, note);
        });

        const auto now = juce::Time::getMillisecondCounterHiRes();
        auto due = waiting.begin();
        for (; due != waiting.end() && due->timeMs <= now; ++due)
            gate.handle (*due, send);
        waiting.erase (waiting.begin(), due);

        wait (1);
    }

    gate.allNotesOff (send);
}

} // namespace chimedes::audio
