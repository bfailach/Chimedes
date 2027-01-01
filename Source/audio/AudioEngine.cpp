#include "audio/AudioEngine.h"

#include <algorithm>


namespace chimedes::audio
{

namespace
{
    // Room for the messages of one piece of audio (up to 1024 samples or a device
    // block). A note uses about 20 bytes, so this is over 3000 notes in a piece.
    constexpr std::size_t midiBytes = 64 * 1024;

    // How long volume and pan take to reach a new value.
    constexpr double gainGlideSeconds = 0.02;
}

AudioEngine::AudioEngine()
{
    std::uint32_t firstNote = 0;
    for (auto& slot : slots)
    {
        slot = std::make_unique<TrackSlot>();
        slot->synth.setFirstNoteNumber (firstNote += 100003);

        // One sound for every built-in (they share a channel; see InstrumentSynth.h).
        slot->synth.addSound (new InstrumentSound());

        for (int i = 0; i < voicesPerTrack; ++i)
            slot->synth.addVoice (new InstrumentVoice());

        for (int i = 0; i < sampleVoicesPerTrack; ++i)
            slot->synth.addVoice (new SampleVoice());
    }

    previewSynth.addSound (new InstrumentSound());

    // A soft, fairly large room. Each instrument decides how much it sends to it.
    juce::Reverb::Parameters room;
    room.roomSize = 0.8f;
    room.damping = 0.55f;
    room.wetLevel = 0.3f;
    room.dryLevel = 0.0f;
    room.width = 1.0f;
    reverb.setParameters (room);

    for (int i = 0; i < 16; ++i)
        previewSynth.addVoice (new InstrumentVoice());

    for (int i = 0; i < 8; ++i)
        previewSynth.addVoice (new SampleVoice());
}

AudioEngine::~AudioEngine() = default;

// ---------------------------------------------------------------------------
// Audio thread
// ---------------------------------------------------------------------------

void AudioEngine::prepareToPlay (int samplesPerBlockExpected, double newSampleRate)
{
    sampleRate = newSampleRate;
    mix.setSize (4, std::max (1024, samplesPerBlockExpected));
    trackBuffer.setSize (4, mix.getNumSamples());
    reverb.setSampleRate (newSampleRate);
    reverb.reset();
    sendCoefficient = std::exp (-juce::MathConstants<double>::twoPi * 180.0 / newSampleRate);
    sendState = {};
    sendPrevious = {};

    for (auto& slot : slots)
    {
        slot->synth.setCurrentPlaybackSampleRate (newSampleRate);
        slot->midi.ensureSize (midiBytes);  // so nothing is allocated inside the audio callback

        const auto audible = tracksAudible.load();
        for (std::size_t side = 0; side < 2; ++side)
        {
            slot->gain[side].reset (newSampleRate, gainGlideSeconds);
            slot->gain[side].setCurrentAndTargetValue (audible ? slot->targetGain[side].load() : 0.0f);
        }
    }

    previewSynth.setCurrentPlaybackSampleRate (newSampleRate);
    previewMidi.ensureSize (midiBytes);
}

void AudioEngine::releaseResources()
{
}

void AudioEngine::getNextAudioBlock (const juce::AudioSourceChannelInfo& block)
{
    const juce::ScopedNoDenormals noDenormals;   // decaying tails must not get slow
    block.clearActiveBufferRegion();

    // When the first sample of this block is heard: at best, once the block is over.
    const auto blockMs = 1000.0 * block.numSamples / sampleRate;
    const auto heardAt = midiOutEnabled.load() ? juce::Time::getMillisecondCounterHiRes() + std::max (blockMs, outputLatencyMs.load()) : 0.0;

    // Both are read here: a pause left pending by a stop would cut the next notes.
    const bool pauseNow = pauseRequested.exchange (false);

    if (stopRequested.exchange (false))
    {
        for (std::size_t i = 0; i < slots.size(); ++i)
        {
            auto& slot = slots[i];
            stopTrackNotes (*slot, static_cast<int> (i) + 1, heardAt);
            slot->sequencer.rewind();
            slot->synth.allNotesOff (0, false);
        }

        position = 0.0;
        positionBeats.store (0.0);
    }
    else if (pauseNow)
    {
        for (std::size_t i = 0; i < slots.size(); ++i)
        {
            auto& slot = slots[i];
            stopTrackNotes (*slot, static_cast<int> (i) + 1, heardAt);
            slot->synth.allNotesOff (0, true);  // with release tail
        }
    }

    // Takes each track's latest schedule. It is announced first and then read again:
    // if it is still the current one, collectGarbage has seen, or will see, that it
    // is in use. If the UI published another one meanwhile, that one is taken.
    for (auto& slot : slots)
    {
        const auto* schedule = slot->pending.load();
        for (;;)
        {
            slot->inUse.store (schedule);
            const auto* latest = slot->pending.load();
            if (latest == schedule)
                break;
            schedule = latest;
        }
        slot->sequencer.setSchedule (schedule);
    }

    const bool isRunning = playing.load();
    const auto beatsPerSample = bpm.load() / (60.0 * sampleRate);

    collectPreview();   // at the start of the first piece

    auto& out = *block.buffer;
    const auto outChannels = out.getNumChannels();

    for (int done = 0; done < block.numSamples;)
    {
        const auto n = std::min (block.numSamples - done, mix.getNumSamples());
        mix.clear (0, n);

        for (std::size_t i = 0; i < slots.size(); ++i)
        {
            auto& slot = *slots[i];
            trackBuffer.clear (0, n);

            if (isRunning)
            {
                renderTrack (slot, static_cast<int> (i) + 1, n, position, beatsPerSample,
                             heardAt + 1000.0 * done / sampleRate);
            }
            else
            {
                slot.midi.clear();  // no new notes, but release tails keep sounding
                slot.synth.renderNextBlock (trackBuffer, slot.midi, 0, n);
            }

            mixTrack (slot, n);
        }

        if (isRunning)
            position += n * beatsPerSample;

        previewSynth.renderNextBlock (mix, previewMidi, 0, n);
        previewMidi.clear();

        for (int c = 0; c < 2; ++c)
        {
            auto* s = mix.getWritePointer (2 + c);
            auto& y = sendState[static_cast<std::size_t> (c)];
            auto& x1 = sendPrevious[static_cast<std::size_t> (c)];
            for (int i = 0; i < n; ++i)
            {
                const auto x = static_cast<double> (s[i]);
                y = sendCoefficient * (y + x - x1);     // one-pole high-pass, about 180 Hz
                x1 = x;
                s[i] = static_cast<float> (y);
            }
        }
        reverb.processStereo (mix.getWritePointer (2), mix.getWritePointer (3), n);

        const auto* dryL = mix.getReadPointer (0);
        const auto* dryR = mix.getReadPointer (1);
        const auto* wetL = mix.getReadPointer (2);
        const auto* wetR = mix.getReadPointer (3);
        const auto start = block.startSample + done;

        if (outChannels == 1)
        {
            auto* o = out.getWritePointer (0, start);
            for (int i = 0; i < n; ++i)
                o[i] += 0.5f * (dryL[i] + wetL[i] + dryR[i] + wetR[i]);
        }
        else if (outChannels >= 2)
        {
            auto* oL = out.getWritePointer (0, start);
            auto* oR = out.getWritePointer (1, start);
            for (int i = 0; i < n; ++i)
            {
                oL[i] += dryL[i] + wetL[i];
                oR[i] += dryR[i] + wetR[i];
            }
        }

        done += n;
    }

    if (isRunning)
        positionBeats.store (position);
}

void AudioEngine::collectPreview()
{
    previewMidi.clear();
    previewQueue.readAll ([this] (const PreviewMessage& m) { addPreview (m); });
    liveQueue.readAll ([this] (const PreviewMessage& m) { addPreview (m); });
}

void AudioEngine::addPreview (const PreviewMessage& m)
{
    constexpr int startSample = 0;

    const auto channel = engineChannelFor (m.instrument);
    if (channel == builtInChannel)
        previewMidi.addEvent (juce::MidiMessage::programChange (channel, m.instrument), startSample);

    if (m.pitch < 0)
        previewMidi.addEvent (juce::MidiMessage::allNotesOff (channel), startSample);
    else if (m.velocity > 0)
        previewMidi.addEvent (juce::MidiMessage::noteOn (channel, m.pitch, static_cast<juce::uint8> (std::clamp (m.velocity, 1, 127))), startSample);
    else
        previewMidi.addEvent (juce::MidiMessage::noteOff (channel, m.pitch), startSample);
}

void AudioEngine::stopTrackNotes (TrackSlot& slot, int channel, double timeMs)
{
    // The synthesiser turns its own notes off; only the MIDI device needs each one.
    const bool toDevice = midiOutEnabled.load();
    slot.sequencer.allNotesOff (position, [&] (double, int pitch, int, int, bool)
    {
        if (toDevice)
            midiOutQueue.push ({ timeMs, channel, std::clamp (pitch, 0, 127), 0 });
    });
}

void AudioEngine::mixTrack (TrackSlot& slot, int numSamples)
{
    const auto audible = tracksAudible.load();

    for (std::size_t side = 0; side < 2; ++side)
    {
        auto& gain = slot.gain[side];
        gain.setTargetValue (audible ? slot.targetGain[side].load() : 0.0f);

        // Channels 0-1 are the dry sound and 2-3 what goes to the reverb: a track's
        // echo follows its volume and pan.
        const auto dry = static_cast<int> (side), send = dry + 2;
        if (! gain.isSmoothing())
        {
            for (const auto channel : { dry, send })
                mix.addFrom (channel, 0, trackBuffer, channel, 0, numSamples, gain.getTargetValue());
            continue;
        }

        const auto* dryIn = trackBuffer.getReadPointer (dry);
        const auto* sendIn = trackBuffer.getReadPointer (send);
        auto* dryOut = mix.getWritePointer (dry);
        auto* sendOut = mix.getWritePointer (send);
        for (int i = 0; i < numSamples; ++i)
        {
            const auto g = gain.getNextValue();
            dryOut[i] += g * dryIn[i];
            sendOut[i] += g * sendIn[i];
        }
    }
}

void AudioEngine::renderTrack (TrackSlot& slot, int trackChannel, int numSamples,
                               double fromBeat, double beatsPerSample, double timeMs)
{
    slot.midi.clear();
    const bool toDevice = midiOutEnabled.load();

    const auto toBeat = fromBeat + numSamples * beatsPerSample;

    slot.sequencer.process (fromBeat, toBeat, [&] (double beat, int pitch, int velocity, int instrument, bool isNoteOn)
    {
        // The first sample at or after the beat. The tiny margin absorbs the rounding of
        // the division, which could otherwise move a note one sample.
        const auto offset = std::clamp (static_cast<int> (std::ceil ((beat - fromBeat) / beatsPerSample - 1.0e-6)), 0, numSamples - 1);
        // Samples: their own channel. Built-ins: the shared channel, after a
        // program change that says which instrument (see InstrumentSynth.h).
        const auto channel = engineChannelFor (instrument);
        if (channel == builtInChannel)
            slot.midi.addEvent (juce::MidiMessage::programChange (channel, instrument), offset);

        const auto message = isNoteOn
            ? juce::MidiMessage::noteOn (channel, pitch, static_cast<juce::uint8> (std::clamp (velocity, 1, 127)))
            : juce::MidiMessage::noteOff (channel, pitch);

        slot.midi.addEvent (message, offset);

        if (toDevice)
            midiOutQueue.push ({ timeMs + 1000.0 * offset / sampleRate, trackChannel, std::clamp (pitch, 0, 127),
                                 isNoteOn ? std::clamp (velocity, 1, 127) : 0 });
    });

    slot.synth.renderNextBlock (trackBuffer, slot.midi, 0, numSamples);
}

// ---------------------------------------------------------------------------
// UI thread
// ---------------------------------------------------------------------------

void AudioEngine::publishSchedule (int slot, std::shared_ptr<const engine::Schedule> schedule)
{
    if (slot < 0 || slot >= maxTracks)
    {
        jassertfalse;
        return;
    }

    for (auto& p : published)
        if (p.slot == slot && p.retiredTicks < 0)
            p.retiredTicks = 0;

    const auto* raw = schedule.get();

    if (schedule != nullptr)
        published.push_back ({ std::move (schedule), slot, -1 });

    slots[static_cast<std::size_t> (slot)]->pending.store (raw);
}

void AudioEngine::setSamples (const std::vector<SampleData>& samples)
{
    const auto replace = [this, &samples] (InstrumentSynthesiser& synth)
    {
        juce::ReferenceCountedArray<juce::SynthesiserSound> list;
        list.add (new InstrumentSound());
        for (const auto& s : samples)
            if (s.buffer != nullptr && s.buffer->getNumSamples() > 1)
                list.add (new SampleSound (s));

        synth.swapSounds (list);
        retiredSounds.addArray (list);
    };

    for (auto& slot : slots)
        replace (slot->synth);
    replace (previewSynth);
}

int AudioEngine::getNumRetired() const noexcept
{
    return retiredSounds.size()
         + static_cast<int> (std::count_if (published.begin(), published.end(), [] (const Published& p) { return p.retiredTicks >= 0; }));
}

void AudioEngine::collectGarbage()
{
    // Removed sounds that no voice holds any more. They are out of the synthesisers'
    // lists, so no new note can take them.
    for (int i = retiredSounds.size(); --i >= 0;)
        if (retiredSounds.getObjectPointerUnchecked (i)->getReferenceCount() == 1)
            retiredSounds.remove (i);

    // A retired schedule is freed after two calls (hundreds of milliseconds, much
    // longer than an audio block) and only if audio is not using it.
    for (auto& p : published)
        if (p.retiredTicks >= 0)
            ++p.retiredTicks;

    published.erase (std::remove_if (published.begin(), published.end(), [this] (const Published& p)
    {
        return p.retiredTicks >= 2
            && slots[static_cast<std::size_t> (p.slot)]->inUse.load() != p.schedule.get();
    }), published.end());
}

void AudioEngine::play() noexcept
{
    playing.store (true);
}

void AudioEngine::pause() noexcept
{
    if (playing.exchange (false))
        pauseRequested.store (true);
}

void AudioEngine::stop() noexcept
{
    playing.store (false);
    stopRequested.store (true);
}

void AudioEngine::restart() noexcept
{
    // The audio thread handles the stop request before reading `playing`, so the
    // next block rewinds and plays on.
    stopRequested.store (true);
    playing.store (true);
}

void AudioEngine::setTrackMix (int slot, double volumeDb, double pan) noexcept
{
    if (slot < 0 || slot >= maxTracks)
    {
        jassertfalse;
        return;
    }

    // Balance: in the centre both sides stay as they are, and moving to one side turns
    // the other one down.
    const auto volume = model::volumeGain (volumeDb);
    auto& target = slots[static_cast<std::size_t> (slot)]->targetGain;
    target[0].store (static_cast<float> (volume * (1.0 - std::clamp (pan, 0.0, 1.0))));
    target[1].store (static_cast<float> (volume * (1.0 + std::clamp (pan, -1.0, 0.0))));
}

void AudioEngine::previewNoteOn (int pitch, int velocity, int instrument) noexcept
{
    previewQueue.push ({ std::clamp (pitch, 0, 127), std::max (1, velocity), instrument });
}

void AudioEngine::previewNoteOff (int pitch, int instrument) noexcept
{
    previewQueue.push ({ std::clamp (pitch, 0, 127), 0, instrument });
}

void AudioEngine::previewAllNotesOff() noexcept
{
    previewQueue.push ({ -1, 0, static_cast<int> (model::instruments::organ) });   // every built-in
    for (auto id = model::instruments::firstSample; id <= model::instruments::lastSample; ++id)
        previewQueue.push ({ -1, 0, static_cast<int> (id) });
}

void AudioEngine::liveNoteOn (int pitch, int velocity, int instrument) noexcept
{
    liveQueue.push ({ std::clamp (pitch, 0, 127), std::max (1, velocity), instrument });
}

void AudioEngine::liveNoteOff (int pitch, int instrument) noexcept
{
    liveQueue.push ({ std::clamp (pitch, 0, 127), 0, instrument });
}

void AudioEngine::setBpm (double newBpm) noexcept
{
    bpm.store (std::clamp (newBpm, 20.0, 400.0));
}

} // namespace chimedes::audio
