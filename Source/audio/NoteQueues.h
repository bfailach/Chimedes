#pragma once

#include <array>
#include <atomic>

#include <juce_audio_basics/juce_audio_basics.h>

// Lock-free queues of notes in and out of the audio thread, each with a single
// writer and a single reader. Nothing here allocates; a full queue drops the note.
namespace chimedes::audio
{

template <typename Message, int capacity>
class NoteQueue
{
public:
    void push (const Message& message) noexcept
    {
        const auto scope = fifo.write (1);
        if (scope.blockSize1 > 0)
            items[static_cast<std::size_t> (scope.startIndex1)] = message;
        else if (scope.blockSize2 > 0)
            items[static_cast<std::size_t> (scope.startIndex2)] = message;
    }

    // Calls take (message) with everything that has arrived, in order.
    template <typename Take>
    void readAll (Take&& take)
    {
        const auto scope = fifo.read (fifo.getNumReady());
        scope.forEach ([&] (int i) { take (items[static_cast<std::size_t> (i)]); });
    }

private:
    juce::AbstractFifo fifo { capacity };
    std::array<Message, static_cast<std::size_t> (capacity)> items {};
};

// A note for a built-in or a sample, outside the tracks (the panel's keyboard, a MIDI
// keyboard).
struct PreviewMessage
{
    int pitch = 0;          // -1 = all notes off
    int velocity = 0;       // 0 = note-off
    int instrument = 1;
};

using PreviewQueue = NoteQueue<PreviewMessage, 256>;

// A note of a track on its way to a MIDI device.
struct MidiOutNote
{
    double timeMs = 0.0;    // when to send it, in juce::Time::getMillisecondCounterHiRes
    int channel = 1;        // 1..16: the track's number
    int pitch = 0;
    int velocity = 0;       // 0 = note-off
};

using MidiOutQueue = NoteQueue<MidiOutNote, 4096>;

// Keeps track of the notes sent to a device. In one track, two instruments can hold
// the same note at once, but on a MIDI channel a note is only on or off: it is turned
// off when the last of them ends, and a second start plays it again.
class MidiNoteGate
{
public:
    // send (channel, pitch, velocity), with velocity 0 for a note-off.
    template <typename Send>
    void handle (const MidiOutNote& note, Send&& send)
    {
        auto& count = counts[static_cast<std::size_t> ((note.channel - 1) & 15)][static_cast<std::size_t> (note.pitch & 127)];
        if (note.velocity > 0)
        {
            if (count > 0)
                send (note.channel, note.pitch, 0);
            ++count;
            send (note.channel, note.pitch, note.velocity);
        }
        else if (count > 0 && --count == 0)   // without its note-on (sent before connecting), nothing to do
        {
            send (note.channel, note.pitch, 0);
        }
    }

    template <typename Send>
    void allNotesOff (Send&& send)
    {
        for (int c = 0; c < 16; ++c)
            for (int p = 0; p < 128; ++p)
                if (auto& count = counts[static_cast<std::size_t> (c)][static_cast<std::size_t> (p)]; count > 0)
                {
                    send (c + 1, p, 0);
                    count = 0;
                }
    }

private:
    std::array<std::array<int, 128>, 16> counts {};
};

} // namespace chimedes::audio
