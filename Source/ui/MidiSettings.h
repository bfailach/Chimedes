#pragma once

#include <functional>
#include <memory>

#include <juce_audio_utils/juce_audio_utils.h>

#include "audio/AudioEngine.h"
#include "audio/LiveMidiInput.h"
#include "audio/MidiOutSender.h"

namespace chimedes::ui
{

// The MIDI devices in use and the menu to choose them. They belong to the computer, not
// to the project, so they are kept in the app's settings. A chosen device that is not
// connected is remembered, and used again as soon as it is back.
class MidiSettings : private juce::MidiInputCallback,
                     private juce::AsyncUpdater
{
public:
    MidiSettings (audio::AudioEngine& engineToUse, juce::AudioDeviceManager& deviceManagerToUse);
    ~MidiSettings() override;

    // Connects the devices chosen last time. Once the audio device is open: opening it
    // starts the device manager from scratch, and gives the latency.
    void start();

    void showMenu (juce::Component& target);

    audio::LiveMidiInput input;

    // A key of a MIDI keyboard went down or up. It is already sounding.
    std::function<void (int pitch, bool isDown)> onNote;

private:
    struct Device
    {
        juce::String name, identifier;

        bool isChosen() const { return identifier.isNotEmpty(); }

        // Some systems give a device another identifier each time: the name is enough.
        bool matches (const juce::MidiDeviceInfo& info) const { return identifier == info.identifier || name == info.name; }
    };

    void handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage& message) override;   // MIDI thread
    void handleAsyncUpdate() override;

    void load();
    void save();
    void chooseOutput (const Device& device);
    void toggleInput (const juce::MidiDeviceInfo& info);
    bool connectOutput();      // false if the chosen device is there but cannot be opened
    void connectInputs();
    void updateTracksAudible();
    void devicesChanged();

    audio::AudioEngine& engine;
    juce::AudioDeviceManager& deviceManager;
    audio::MidiOutSender sender { engine };
    std::unique_ptr<juce::PropertiesFile> file;

    Device output;                   // the chosen one, connected or not
    juce::String openOutput;         // identifier of the one in use
    juce::Array<Device> inputs;
    bool playTracksHere = true;      // the tracks also sound in Chimedes while MIDI goes out

    juce::MidiDeviceListConnection connection;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MidiSettings)
};

} // namespace chimedes::ui
