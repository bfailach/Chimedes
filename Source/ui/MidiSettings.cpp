#include "MidiSettings.h"

#include <algorithm>

namespace chimedes::ui
{

namespace
{
    // macOS and Linux can create a port that other apps connect to.
    constexpr bool canCreatePort =
       #if JUCE_MAC || JUCE_LINUX || JUCE_BSD
        true;
       #else
        false;
       #endif
    const char* const ownPort = "chimedes-port";
}

MidiSettings::MidiSettings (audio::AudioEngine& engineToUse, juce::AudioDeviceManager& deviceManagerToUse)
    : input (engineToUse), engine (engineToUse), deviceManager (deviceManagerToUse)
{
    juce::PropertiesFile::Options options;
    options.applicationName = "Chimedes";
    options.folderName = "Chimedes";
    options.filenameSuffix = ".settings";
    options.osxLibrarySubFolder = "Application Support";
    file = std::make_unique<juce::PropertiesFile> (options);

    load();
}

void MidiSettings::start()
{
    deviceManager.addMidiInputDeviceCallback ({}, this);
    devicesChanged();
    connection = juce::MidiDeviceListConnection::make ([this] { devicesChanged(); });
}

MidiSettings::~MidiSettings()
{
    deviceManager.removeMidiInputDeviceCallback ({}, this);
    cancelPendingUpdate();
}

void MidiSettings::handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage& message)
{
    input.handle (message);
    triggerAsyncUpdate();
}

void MidiSettings::handleAsyncUpdate()
{
    for (const auto& [pitch, isDown] : input.takeNews())
        if (onNote)
            onNote (pitch, isDown);
}

void MidiSettings::load()
{
    output = { file->getValue ("midiOutputName"), file->getValue ("midiOutput") };
    playTracksHere = file->getBoolValue ("playTracksHere", true);

    const auto names = juce::StringArray::fromLines (file->getValue ("midiInputNames"));
    const auto identifiers = juce::StringArray::fromLines (file->getValue ("midiInputs"));
    for (int i = 0; i < identifiers.size(); ++i)
        if (identifiers[i].isNotEmpty())
            inputs.add ({ names[i], identifiers[i] });
}

void MidiSettings::save()
{
    juce::StringArray names, identifiers;
    for (const auto& device : inputs)
    {
        names.add (device.name);
        identifiers.add (device.identifier);
    }

    file->setValue ("midiOutputName", output.name);
    file->setValue ("midiOutput", output.identifier);
    file->setValue ("playTracksHere", playTracksHere);
    file->setValue ("midiInputNames", names.joinIntoString ("\n"));
    file->setValue ("midiInputs", identifiers.joinIntoString ("\n"));
    file->saveIfNeeded();
}

void MidiSettings::devicesChanged()
{
    connectOutput();
    connectInputs();
}

bool MidiSettings::connectOutput()
{
    auto wanted = juce::String();
    if (output.identifier == ownPort)
    {
        wanted = canCreatePort ? ownPort : "";
    }
    else if (output.isChosen())
    {
        for (const auto& info : juce::MidiOutput::getAvailableDevices())
            if (output.matches (info) && (wanted.isEmpty() || info.identifier == output.identifier))
                wanted = info.identifier;
    }

    bool opened = true;
    if (wanted != openOutput)
    {
        sender.stop();   // first: some systems open a device only once
        openOutput.clear();

        if (wanted.isNotEmpty())
        {
            std::shared_ptr<juce::MidiOutput> device = wanted == ownPort ? juce::MidiOutput::createNewDevice ("Chimedes")
                                                                         : juce::MidiOutput::openDevice (wanted);
            opened = device != nullptr;
            if (opened)
            {
                openOutput = wanted;
                sender.start ([device] (const juce::MidiMessage& message) { device->sendMessageNow (message); });
            }
        }
    }

    if (auto* device = deviceManager.getCurrentAudioDevice())
        if (const auto rate = device->getCurrentSampleRate(); rate > 0.0)
            engine.setOutputLatency (1000.0 * device->getOutputLatencyInSamples() / rate);

    updateTracksAudible();
    return opened;
}

void MidiSettings::connectInputs()
{
    for (const auto& info : juce::MidiInput::getAvailableDevices())
    {
        const auto wanted = std::any_of (inputs.begin(), inputs.end(), [&info] (const Device& d) { return d.matches (info); });
        if (deviceManager.isMidiInputDeviceEnabled (info.identifier) != wanted)
            deviceManager.setMidiInputDeviceEnabled (info.identifier, wanted);
    }

    input.releaseAll();   // the one that left may have had keys down
    triggerAsyncUpdate();
}

void MidiSettings::updateTracksAudible()
{
    // Without a device, silence would look like a fault.
    engine.setTracksAudible (playTracksHere || ! sender.isSending());
}

void MidiSettings::chooseOutput (const Device& device)
{
    output = device;
    if (! connectOutput())
    {
        juce::AlertWindow::showAsync (juce::MessageBoxOptions()
                                          .withIconType (juce::MessageBoxIconType::NoIcon)
                                          .withTitle ("Could not open " + device.name)
                                          .withMessage ("Another app may be using it.")
                                          .withButton ("OK"),
                                      nullptr);
        output = {};
    }
    save();
}

void MidiSettings::toggleInput (const juce::MidiDeviceInfo& info)
{
    if (inputs.removeIf ([&info] (const Device& d) { return d.matches (info); }) == 0)
        inputs.add ({ info.name, info.identifier });
    connectInputs();
    save();
}

void MidiSettings::showMenu (juce::Component& target)
{
    juce::PopupMenu menu;

    menu.addSectionHeader ("Send the tracks to (track 1 on channel 1, and so on):");
    menu.addItem ("Nowhere", true, ! output.isChosen(), [this] { chooseOutput ({}); });
    for (const auto& info : juce::MidiOutput::getAvailableDevices())
        menu.addItem (info.name, true, openOutput == info.identifier, [this, info] { chooseOutput ({ info.name, info.identifier }); });
    if (canCreatePort)
        menu.addItem ("A \"Chimedes\" port for other apps", true, openOutput == ownPort,
                      [this] { chooseOutput ({ "the Chimedes port", ownPort }); });
    if (output.isChosen() && openOutput.isEmpty())
        menu.addItem (output.name + " (not connected)", false, true, [] {});

    menu.addSeparator();
    menu.addItem ("Also play the tracks here", sender.isSending(), playTracksHere, [this]
    {
        playTracksHere = ! playTracksHere;
        updateTracksAudible();
        save();
    });

    menu.addSectionHeader ("Play notes from:");
    const auto devices = juce::MidiInput::getAvailableDevices();
    for (const auto& info : devices)
        menu.addItem (info.name, true, deviceManager.isMidiInputDeviceEnabled (info.identifier), [this, info] { toggleInput (info); });
    if (devices.isEmpty())
        menu.addItem ("No MIDI keyboard was found", false, false, [] {});

    // The actions are only called while the target, and so this object, exists.
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&target).withDeletionCheck (target));
}

} // namespace chimedes::ui
