#pragma once

#include <algorithm>
#include <array>
#include <utility>
#include <vector>

#include <juce_audio_basics/juce_audio_basics.h>

#include "audio/AudioEngine.h"
#include "model/Scales.h"

namespace chimedes::audio
{

// Plays the notes of a MIDI keyboard with the instrument being edited. They go straight
// from the MIDI thread to the audio thread, without waiting for the UI, which collects
// them afterwards (takeNews) to propose them for the selected node.
class LiveMidiInput
{
public:
    explicit LiveMidiInput (AudioEngine& engineToUse) : engine (engineToUse) {}

    // --- UI thread -----------------------------------------------------------

    // Instrument and key of the next notes; the ones being held keep theirs.
    void setTarget (int newInstrument, const model::KeyLock& newKey)
    {
        const juce::ScopedLock sl (lock);
        instrument = newInstrument;
        key = newKey;
    }

    // The notes that have gone down (true) or up (false) since the last call. With the
    // key lock on, they are already in the key.
    std::vector<std::pair<int, bool>> takeNews()
    {
        const juce::ScopedLock sl (lock);
        return std::exchange (news, {});
    }

    // A device that goes away never sends the release of its keys.
    void releaseAll()
    {
        const juce::ScopedLock sl (lock);
        for (int k = 0; k < 128; ++k)
            release (k);
    }

    // --- MIDI thread ---------------------------------------------------------

    void handle (const juce::MidiMessage& message)
    {
        // Several devices can play at once: with the lock, the queue has one writer.
        // The audio thread never takes it.
        const juce::ScopedLock sl (lock);

        if (message.isNoteOn())
        {
            const auto k = message.getNoteNumber();
            release (k);
            auto& h = held[static_cast<std::size_t> (k)];
            h = { model::snapToKey (key, k), instrument };
            engine.liveNoteOn (h.pitch, message.getVelocity(), h.instrument);
            news.push_back ({ h.pitch, true });
        }
        else if (message.isNoteOff())
        {
            release (message.getNoteNumber());
        }
        else if (message.isAllNotesOff() || message.isAllSoundOff())
        {
            for (int k = 0; k < 128; ++k)
                release (k);
        }
    }

private:
    struct Held
    {
        int pitch = -1;      // -1 = not held
        int instrument = 1;

        bool operator== (const Held&) const = default;
    };

    void release (int k)
    {
        auto& h = held[static_cast<std::size_t> (k)];
        if (h.pitch < 0)
            return;

        const auto note = h;
        h = {};

        // With the key lock, two keys can share a note: it ends with the last one.
        if (std::find (held.begin(), held.end(), note) != held.end())
            return;

        engine.liveNoteOff (note.pitch, note.instrument);
        news.push_back ({ note.pitch, false });
    }

    AudioEngine& engine;
    juce::CriticalSection lock;
    std::array<Held, 128> held {};
    std::vector<std::pair<int, bool>> news;
    int instrument = 1;
    model::KeyLock key;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LiveMidiInput)
};

} // namespace chimedes::audio
