#pragma once

#include <array>
#include <atomic>
#include <memory>
#include <vector>

#include <juce_audio_basics/juce_audio_basics.h>

#include "engine/Schedule.h"
#include "engine/Sequencer.h"
#include "audio/InstrumentSynth.h"
#include "audio/NoteQueues.h"
#include "audio/SampleSynth.h"

namespace chimedes::audio
{

// Plays the tracks' schedules. It is a JUCE AudioSource: the same class serves the
// sound card and offline rendering (WAV export).
//
// Threading rules:
//   - publishSchedule, setTrackMix, play, pause, stop, setBpm, collectGarbage and
//     preview notes (previewNoteOn/Off): UI thread only.
//   - liveNoteOn/Off: one thread at a time (see LiveMidiInput).
//   - getNextAudioBlock: audio thread only. It does not allocate or free memory
//     (Tests/audio checks it). Schedules, transport, the mix and preview notes arrive
//     through atomics and lock-free queues; notes for MIDI devices leave the same way. The only lock is the one inside
//     juce::Synthesiser; the UI takes it just to swap the list of samples, an
//     exchange of pointers, when a sample is loaded or removed.
//   - Old schedules and samples are never freed on the audio thread: collectGarbage
//     does it on the UI thread once audio can no longer be using them.
class AudioEngine : public juce::AudioSource
{
public:
    static constexpr int maxTracks = static_cast<int> (model::maxTracks);
    static constexpr int voicesPerTrack = 24;

    AudioEngine();
    ~AudioEngine() override;

    // juce::AudioSource
    void prepareToPlay (int samplesPerBlockExpected, double sampleRate) override;
    void releaseResources() override;
    void getNextAudioBlock (const juce::AudioSourceChannelInfo& block) override;

    // --- UI thread -----------------------------------------------------------

    // Publishes a track's schedule (0..maxTracks-1). nullptr silences it.
    // Takes effect on the next audio block, keeping the position in the cycle.
    void publishSchedule (int slot, std::shared_ptr<const engine::Schedule> schedule);

    // A track's volume in decibels and pan (-1 to 1). It glides to them, so moving a
    // slider does not click; set before prepareToPlay, they apply from the first sample.
    void setTrackMix (int slot, double volumeDb, double pan) noexcept;

    // Whether the tracks are heard here. Turned off to only play a MIDI device; the
    // preview notes always sound.
    void setTracksAudible (bool shouldBeAudible) noexcept { tracksAudible.store (shouldBeAudible); }

    void play() noexcept;
    void pause() noexcept;
    void stop() noexcept;

    // Back to beat 0 and keep playing (stop + play in the same audio block).
    void restart() noexcept;
    bool isPlaying() const noexcept { return playing.load(); }

    void setBpm (double newBpm) noexcept;
    double getBpm() const noexcept { return bpm.load(); }

    // Beats elapsed since playback started (for the timeline).
    double getPositionBeats() const noexcept { return positionBeats.load(); }

    // Frees retired schedules and samples that audio no longer uses. Call it periodically.
    void collectGarbage();

    // How many retired schedules and sounds are still waiting to be freed.
    int getNumRetired() const noexcept;

    // Preview notes (playing the panel's keyboard). They sound even when not
    // playing and do not affect the tracks. If the queue is full, they are dropped.
    void previewNoteOn (int pitch, int velocity, int instrument) noexcept;
    void previewNoteOff (int pitch, int instrument) noexcept;
    void previewAllNotesOff() noexcept;

    // The same for a MIDI keyboard, from its own thread.
    void liveNoteOn (int pitch, int velocity, int instrument) noexcept;
    void liveNoteOff (int pitch, int instrument) noexcept;

    // --- MIDI out ------------------------------------------------------------

    // While enabled, every note the tracks play also goes to the queue, on the channel
    // of its track (slot + 1), with the time it is due. MidiOutSender reads it.
    void setMidiOutEnabled (bool shouldBeEnabled) noexcept { midiOutEnabled.store (shouldBeEnabled); }
    MidiOutQueue& getMidiOutQueue() noexcept { return midiOutQueue; }

    // How long audio takes to be heard, so that MIDI waits for it.
    void setOutputLatency (double milliseconds) noexcept { outputLatencyMs.store (milliseconds); }

    // Replaces the loaded samples (instruments 7..16) on every track and in the
    // preview notes. Notes still sounding with a removed sample end normally.
    // UI thread only.
    void setSamples (const std::vector<SampleData>& samples);

private:
    struct TrackSlot
    {
        std::atomic<const engine::Schedule*> pending { nullptr };  // written by the UI
        std::atomic<const engine::Schedule*> inUse { nullptr };    // written by audio
        engine::Sequencer sequencer;
        InstrumentSynthesiser synth;
        juce::MidiBuffer midi;

        // Mixer: gain of each side, written by the UI, and the glide towards it, on audio.
        std::array<std::atomic<float>, 2> targetGain { 1.0f, 1.0f };
        std::array<juce::SmoothedValue<float>, 2> gain;
    };

    struct Published
    {
        std::shared_ptr<const engine::Schedule> schedule;
        int slot = 0;
        int retiredTicks = -1;  // -1 = current
    };

    void collectPreview();
    void addPreview (const PreviewMessage& message);

    // Sends the notes that are sounding on a track off to the MIDI device.
    void stopTrackNotes (TrackSlot& slot, int channel, double timeMs);

    // Renders a piece of a track into `trackBuffer`. Its notes also go to the MIDI
    // queue, if enabled, `timeMs` being when the piece is heard.
    void renderTrack (TrackSlot& slot, int channel, int numSamples, double fromBeat, double beatsPerSample, double timeMs);
    void mixTrack (TrackSlot& slot, int numSamples);

    std::array<std::unique_ptr<TrackSlot>, maxTracks> slots;
    std::vector<Published> published;  // UI only

    std::atomic<bool> playing { false };
    std::atomic<bool> pauseRequested { false };
    std::atomic<bool> stopRequested { false };
    std::atomic<double> bpm { 120.0 };
    std::atomic<double> positionBeats { 0.0 };

    double sampleRate = 44100.0;
    double position = 0.0;  // audio only

    // Everything is mixed here first: channels 0-1 dry, 2-3 the reverb send.
    // Blocks longer than it are rendered in pieces.
    juce::AudioBuffer<float> mix { 4, 1024 };
    juce::AudioBuffer<float> trackBuffer { 4, 1024 };   // one track, before its volume and pan
    juce::Reverb reverb;
    double sendCoefficient = 0.98;          // high-pass on the send, so the room is not boomy
    std::array<double, 2> sendState {}, sendPrevious {};

    std::atomic<bool> tracksAudible { true };
    std::atomic<bool> midiOutEnabled { false };
    std::atomic<double> outputLatencyMs { 0.0 };
    MidiOutQueue midiOutQueue;      // from audio to the MIDI thread

    PreviewQueue previewQueue;      // from the UI to audio
    PreviewQueue liveQueue;         // from a MIDI keyboard to audio
    InstrumentSynthesiser previewSynth;
    juce::MidiBuffer previewMidi;

    static constexpr int sampleVoicesPerTrack = 12;

    // Removed sounds: kept until this is their last reference, so a voice that is
    // still finishing one never frees it on the audio thread.
    juce::ReferenceCountedArray<juce::SynthesiserSound> retiredSounds;   // UI only

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AudioEngine)
};

} // namespace chimedes::audio
