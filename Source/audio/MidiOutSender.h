#pragma once

#include <functional>

#include <juce_audio_basics/juce_audio_basics.h>

#include "audio/AudioEngine.h"

namespace chimedes::audio
{

// Sends the tracks' notes to a MIDI device. Talking to a device can block, so the
// audio thread only puts the notes in a queue, with the time each one is due, and this
// thread sends them. UI thread only, except for run().
class MidiOutSender : private juce::Thread
{
public:
    explicit MidiOutSender (AudioEngine& engineToUse);
    ~MidiOutSender() override;

    // Starts sending to a device: `send` hands it a message, always from the sender's
    // thread. If it was sending to another one, it leaves it first.
    void start (std::function<void (const juce::MidiMessage&)> send);

    // Turns off the notes still sounding on the device and leaves it.
    void stop();

    bool isSending() const noexcept { return sendToDevice != nullptr; }

private:
    void run() override;

    AudioEngine& engine;
    std::function<void (const juce::MidiMessage&)> sendToDevice;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MidiOutSender)
};

} // namespace chimedes::audio
