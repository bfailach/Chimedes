// Tests of the audio engine. They run it directly, block by block, so they need no
// sound card.

#include "../TestFramework.h"
#include "AllocationCounter.h"

#include <atomic>
#include <chrono>
#include <cmath>
#include <thread>

#include "audio/AudioEngine.h"
#include "audio/LiveMidiInput.h"
#include "audio/MidiOutSender.h"
#include "audio/OfflineRender.h"
#include "engine/Scheduler.h"
#include "model/DemoProject.h"
#include "model/Instruments.h"
#include "model/Randomizer.h"

using namespace chimedes;

namespace
{
    constexpr int block = 512;

    std::shared_ptr<const engine::Schedule> scheduleOf (const model::Track& t)
    {
        const auto result = engine::buildSchedule (t);
        return result.ok() ? std::make_shared<const engine::Schedule> (*result.schedule) : nullptr;
    }

    // One note at the start of a 4-beat cycle.
    std::shared_ptr<const engine::Schedule> oneNote (double beats, model::InstrumentId instrument, double start = 0.0)
    {
        engine::Schedule s;
        s.events = { { start, beats, { 60 }, 100, 1, instrument } };
        s.cycleLengthBeats = 4.0;
        return std::make_shared<const engine::Schedule> (s);
    }

    audio::SampleData tone (int id, double seconds)
    {
        auto buffer = std::make_shared<juce::AudioBuffer<float>> (2, static_cast<int> (seconds * 48000.0));
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < buffer->getNumSamples(); ++i)
                buffer->setSample (c, i, 0.5f * std::sin (0.05f * static_cast<float> (i)));
        return { id, buffer, 48000.0, 60 };
    }

    struct Player
    {
        explicit Player (audio::AudioEngine& e, int samples = block) : engine (e), buffer (2, samples) {}

        // Renders one block and returns its peak.
        float next()
        {
            engine.getNextAudioBlock (juce::AudioSourceChannelInfo (&buffer, 0, buffer.getNumSamples()));
            return buffer.getMagnitude (0, buffer.getNumSamples());
        }

        float skip (int blocks)
        {
            float peak = 0.0f;
            for (int i = 0; i < blocks; ++i)
                peak = std::max (peak, next());
            return peak;
        }

        audio::AudioEngine& engine;
        juce::AudioBuffer<float> buffer;
    };

    // 16 tracks, together with every built-in instrument.
    model::Project fullProject()
    {
        model::Project p;
        const auto ids = model::instruments::builtInIds();
        for (std::uint32_t i = 0; i < model::maxTracks; ++i)
        {
            model::Track t;
            t.id = i + 1;
            model::randomizeGraph (t, 1000 + i);
            t.instrument = ids[i % ids.size()];
            for (std::size_t n = 0; n < t.nodes.size(); ++n)
                t.nodes[n].instrument = ids[(i + n) % ids.size()];
            p.tracks.push_back (t);
        }
        return p;
    }

    std::vector<char> render (const model::Project& p, const juce::File& file, double beats = 8.0)
    {
        const auto result = audio::renderProjectToWav (p, {}, beats, file, {}, nullptr);
        juce::MemoryBlock data;
        if (result.failed() || ! file.loadFileAsData (data))
            return {};
        return { data.begin(), data.end() };
    }
}

TEST ("audio: the callback neither allocates nor frees, with 16 tracks, samples and live edits")
{
    if (! allocations::available())
        return;

    audio::AudioEngine e;
    e.prepareToPlay (block, 48000.0);
    e.setSamples ({ tone (7, 0.4), tone (8, 0.4) });

    auto p = fullProject();
    for (std::size_t i = 0; i < p.tracks.size(); ++i)
    {
        if (i % 4 == 0)
            for (auto& n : p.tracks[i].nodes)
                n.instrument = 7;
        e.publishSchedule (static_cast<int> (i), scheduleOf (p.tracks[i]));
    }
    e.play();

    Player player (e);
    long total = 0;
    float peak = 0.0f;
    for (int i = 0; i < 3000; ++i)   // 32 seconds
    {
        // What the UI does meanwhile, outside the count.
        if (i % 7 == 0)   e.previewNoteOn (40 + i % 40, 100, 17 + i % 8);
        if (i % 7 == 4)   e.previewAllNotesOff();
        if (i % 50 == 0)  e.publishSchedule (i / 50 % 16, scheduleOf (p.tracks[static_cast<std::size_t> (i / 50 % 16)]));
        if (i % 90 == 0)  e.setSamples ({ tone (i % 180 == 0 ? 7 : 8, 0.4) });
        if (i % 47 == 0)  e.collectGarbage();
        if (i % 700 == 0) e.pause();
        if (i % 700 == 9) e.play();
        if (i == 2000)    e.restart();
        e.setBpm (60.0 + i % 340);

        const allocations::Scope count;
        peak = std::max (peak, player.next());
        total += count.changes();
    }

    CHECK (peak > 0.05f);
    CHECK (total == 0);
}

TEST ("audio: a removed sample is freed by the UI, once no note is using it")
{
    audio::AudioEngine e;
    e.prepareToPlay (block, 48000.0);

    std::weak_ptr<const juce::AudioBuffer<float>> audio;
    {
        const auto s = tone (7, 1.0);
        audio = s.buffer;
        e.setSamples ({ s });
    }

    Player player (e);
    e.previewNoteOn (60, 100, 7);
    CHECK (player.skip (4) > 0.1f);

    // Removed halfway: the note goes on and nothing is freed yet.
    e.setSamples ({});
    e.collectGarbage();
    CHECK (! audio.expired());
    CHECK (player.skip (4) > 0.1f);

    // The note ends inside the callback. The audio is still there until the UI asks.
    player.skip (200);
    CHECK (! audio.expired());
    e.collectGarbage();
    CHECK (audio.expired());
    CHECK (e.getNumRetired() == 0);
}

TEST ("audio: a replaced schedule is freed once the callback has taken the new one")
{
    audio::AudioEngine e;
    e.prepareToPlay (block, 48000.0);
    Player player (e);

    auto first = oneNote (1.0, 1);
    std::weak_ptr<const engine::Schedule> old = first;
    e.publishSchedule (0, std::move (first));
    e.play();
    player.next();

    e.publishSchedule (0, oneNote (2.0, 1));
    for (int i = 0; i < 10; ++i)
        e.collectGarbage();
    CHECK (! old.expired());   // the callback has not run: it could be using it

    player.next();
    e.collectGarbage();
    CHECK (old.expired());
    CHECK (e.getNumRetired() == 0);
}

TEST ("audio: a pause left pending by a stop does not cut the next playback")
{
    audio::AudioEngine e;
    e.prepareToPlay (block, 48000.0);
    e.publishSchedule (0, oneNote (3.0, 1));   // an organ holds its level
    Player player (e);
    e.play();
    player.skip (20);

    // All before the next callback, as quick clicks do.
    e.pause();
    e.stop();
    e.play();

    player.skip (60);   // 0.64 s of a 1.5 s note
    CHECK (player.next() > 0.01f);
    CHECK_NEAR (e.getPositionBeats(), 61 * block / 48000.0 * 2.0);
}

TEST ("audio: notes start within a sample of their beat, at every sample rate and block size")
{
    for (const auto rate : { 44100.0, 48000.0, 96000.0 })
        for (const auto size : { 64, 441, 512, 4096 })
        {
            audio::AudioEngine e;
            e.prepareToPlay (size, rate);
            e.publishSchedule (0, oneNote (0.5, 1, 1.0));   // on beat 1: half a second at 120 BPM
            e.play();

            Player player (e, size);
            const auto expected = static_cast<int> (0.5 * rate);
            int onset = -1;
            for (int start = 0; start < static_cast<int> (rate) && onset < 0; start += size)
            {
                player.next();
                for (int i = 0; i < size && onset < 0; ++i)
                    if (std::abs (player.buffer.getSample (0, i)) > 1.0e-5f)
                        onset = start + i;
            }
            CHECK (onset >= expected - 1);   // one sample early if the beat falls exactly between two blocks
            CHECK (onset < expected + static_cast<int> (0.002 * rate));   // the attack takes a moment
        }
}

TEST ("export: the same project gives the same WAV, also while the app plays")
{
    const auto dir = juce::File::createTempFile ("chimedes");
    dir.createDirectory();
    auto p = fullProject();
    const auto alone = render (p, dir.getChildFile ("a.wav"));

    std::atomic<bool> finished { false };
    std::thread live ([&]
    {
        audio::AudioEngine e;
        e.prepareToPlay (block, 48000.0);
        for (std::size_t i = 0; i < p.tracks.size(); ++i)
            e.publishSchedule (static_cast<int> (i), scheduleOf (p.tracks[i]));
        e.play();
        Player player (e);
        while (! finished)
            player.next();
    });
    const auto together = render (p, dir.getChildFile ("b.wav"));
    finished = true;
    live.join();

    CHECK (alone.size() > 100000);
    CHECK (alone == together);
    dir.deleteRecursively();
}

TEST ("export: length and format of the WAV, and no clipping")
{
    const auto file = juce::File::createTempFile (".wav");
    CHECK (! render (fullProject(), file, 8.0).empty());

    juce::WavAudioFormat format;
    std::unique_ptr<juce::AudioFormatReader> reader (format.createReaderFor (file.createInputStream().release(), true));
    REQUIRE (reader != nullptr);
    CHECK_NEAR (reader->sampleRate, 48000.0);
    CHECK (reader->numChannels == 2);
    CHECK (reader->bitsPerSample == 24);
    CHECK (reader->lengthInSamples == 48000 * (4 + 2));   // 8 beats at 120 BPM and the tail

    juce::AudioBuffer<float> audio (2, static_cast<int> (reader->lengthInSamples));
    CHECK (reader->read (&audio, 0, audio.getNumSamples(), 0, true, true));
    CHECK (audio.getMagnitude (0, audio.getNumSamples()) <= 0.981f);
    CHECK (audio.getMagnitude (0, audio.getNumSamples()) > 0.05f);
    reader.reset();
    file.deleteFile();
}

TEST ("export: a cancelled or failed export leaves the previous file as it was")
{
    const auto file = juce::File::createTempFile (".wav");
    file.replaceWithText ("previous");

    CHECK (audio::renderProjectToWav (fullProject(), {}, 8.0, file, {}, [] (double p) { return p < 0.5; }).failed());
    CHECK (file.loadFileAsString() == "previous");
    CHECK (audio::renderProjectToWav (fullProject(), {}, 0.0, file, {}, nullptr).failed());
    CHECK (file.loadFileAsString() == "previous");
    file.deleteFile();

    const auto nowhere = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("missing-folder/x.wav");
    CHECK (audio::renderProjectToWav (fullProject(), {}, 1.0, nowhere, {}, nullptr).failed());
}

TEST ("audio: editing, samples and transport from another thread while it plays")
{
    audio::AudioEngine e;
    e.prepareToPlay (block, 48000.0);
    const auto p = fullProject();
    e.play();

    std::atomic<bool> finished { false };
    std::atomic<int> blocks { 0 };
    std::atomic<bool> valid { true };
    std::thread callback ([&]
    {
        Player player (e);
        while (! finished)
        {
            if (! std::isfinite (player.next()))
                valid = false;
            ++blocks;
        }
    });

    const auto until = std::chrono::steady_clock::now() + std::chrono::seconds (2);
    for (int i = 0; std::chrono::steady_clock::now() < until; ++i)
    {
        e.publishSchedule (i % 16, i % 5 == 0 ? nullptr : scheduleOf (p.tracks[static_cast<std::size_t> (i % 16)]));
        e.previewNoteOn (30 + i % 60, 100, 7 + i % 12);
        if (i % 3 == 0)  e.collectGarbage();
        if (i % 11 == 0) e.setSamples ({ tone (7, 0.05), tone (9, 0.05) });
        if (i % 23 == 0) e.restart();
        if (i % 41 == 0) { e.pause(); e.play(); }
        e.setBpm (60.0 + i % 300);
        std::this_thread::sleep_for (std::chrono::microseconds (200));
    }
    finished = true;
    callback.join();

    CHECK (blocks > 20);
    CHECK (valid);

    // Stopped and collected, nothing stays behind except what a sounding note holds.
    e.stop();
    Player player (e);
    e.setSamples ({});
    e.previewAllNotesOff();
    player.skip (500);
    for (int i = 0; i < 3; ++i)
        e.collectGarbage();
    CHECK (e.getNumRetired() <= 1);   // the last built-in sound, held by voices that played it
}

// ---------------------------------------------------------------------------
// Mixer
// ---------------------------------------------------------------------------

namespace
{
    // Peak of each side of a held organ note, once any glide is over.
    std::pair<float, float> levels (double volumeDb, double pan, bool audible = true)
    {
        audio::AudioEngine e;
        e.setTrackMix (0, volumeDb, pan);
        e.setTracksAudible (audible);
        e.prepareToPlay (block, 48000.0);
        e.publishSchedule (0, oneNote (4.0, 1));
        e.play();
        Player player (e);
        player.skip (20);
        float l = 0.0f, r = 0.0f;
        for (int i = 0; i < 20; ++i)
        {
            player.next();
            l = std::max (l, player.buffer.getMagnitude (0, 0, block));
            r = std::max (r, player.buffer.getMagnitude (1, 0, block));
        }
        return { l, r };
    }
}

TEST ("mixer: volume scales the track, and pan turns the other side down")
{
    const auto [l, r] = levels (0.0, 0.0);
    CHECK (l > 0.01f && r > 0.01f);

    const auto [quietL, quietR] = levels (-20.0, 0.0);
    CHECK (std::abs (quietL / l - 0.1f) < 0.001f && std::abs (quietR / r - 0.1f) < 0.001f);

    // The reverb of the other side spills over a little: it is a shared room.
    const auto [leftL, leftR] = levels (0.0, -1.0);
    CHECK (leftL > 0.9f * l && leftR < 0.15f * r);
    const auto [rightL, rightR] = levels (0.0, 1.0);
    CHECK (rightL < 0.15f * l && rightR > 0.9f * r);

    CHECK (levels (model::minVolumeDb, 0.0).first < 1.0e-6f);
    CHECK (levels (0.0, 0.0, false).first < 1.0e-6f);
}

TEST ("mixer: a volume change glides instead of jumping")
{
    // A very low sine: from one sample to the next it barely moves, so a jump stands out.
    auto buffer = std::make_shared<juce::AudioBuffer<float>> (2, 96000);
    for (int c = 0; c < 2; ++c)
        for (int i = 0; i < buffer->getNumSamples(); ++i)
            buffer->setSample (c, i, 0.5f * std::cos (0.001f * static_cast<float> (i)));

    audio::AudioEngine e;
    e.prepareToPlay (64, 48000.0);
    e.setSamples ({ { 7, buffer, 48000.0, 60 } });
    e.publishSchedule (0, oneNote (3.0, 7));
    e.play();
    Player player (e, 64);
    player.skip (100);

    float last = player.buffer.getSample (0, 63), step = 0.0f;
    e.setTrackMix (0, -60.0, 0.0);
    for (int b = 0; b < 30; ++b)
    {
        player.next();
        for (int i = 0; i < 64; ++i)
        {
            step = std::max (step, std::abs (player.buffer.getSample (0, i) - last));
            last = player.buffer.getSample (0, i);
        }
    }
    CHECK (step < 0.002f);
    CHECK (std::abs (last) < 1.0e-6f);
}

TEST ("mixer: the WAV follows solo and volume from the first sample")
{
    const auto file = juce::File::createTempFile (".wav");
    auto p = fullProject();
    p.tracks[3].soloed = true;
    p.tracks[3].volumeDb = -9.0;

    // In its own slot, so it gets the same noise.
    auto alone = p;
    for (std::size_t i = 0; i < alone.tracks.size(); ++i)
        if (i != 3)
            alone.tracks[i].nodes.clear();
    alone.tracks[3].soloed = false;
    CHECK (! render (p, file).empty());
    CHECK (render (p, file) == render (alone, file));
    CHECK (render (p, file) != render (fullProject(), file));
    file.deleteFile();
}

// ---------------------------------------------------------------------------
// MIDI out and in
// ---------------------------------------------------------------------------

TEST ("midi out: each track on its channel, on time, and stopping leaves no note on")
{
    audio::AudioEngine e;
    e.prepareToPlay (block, 48000.0);
    e.publishSchedule (0, oneNote (0.5, 1, 1.0));    // from 0.5 to 0.75 s at 120 BPM
    e.publishSchedule (15, oneNote (3.0, 1));        // still on when it stops
    Player player (e);

    std::vector<audio::MidiOutNote> sent;
    const auto collect = [&] { e.getMidiOutQueue().readAll ([&] (const audio::MidiOutNote& n) { sent.push_back (n); }); };

    e.play();
    player.next();
    e.stop();
    player.next();
    collect();
    CHECK (sent.empty());   // nothing goes out until it is enabled

    e.setMidiOutEnabled (true);
    e.play();
    const auto before = juce::Time::getMillisecondCounterHiRes();
    player.next();
    const auto after = juce::Time::getMillisecondCounterHiRes();
    collect();
    REQUIRE (sent.size() == 1);
    CHECK (sent[0].channel == 16 && sent[0].pitch == 60 && sent[0].velocity == 100);
    const auto blockMs = 1000.0 * block / 48000.0;
    CHECK (sent[0].timeMs >= before + blockMs && sent[0].timeMs <= after + blockMs);

    // The block where beat 1 falls: 24000 = 46 blocks and 448 samples.
    player.skip (45);
    sent.clear();
    collect();
    CHECK (sent.empty());
    const auto start = juce::Time::getMillisecondCounterHiRes();
    player.next();
    const auto end = juce::Time::getMillisecondCounterHiRes();
    collect();
    REQUIRE (sent.size() == 1);
    CHECK (sent[0].channel == 1);
    const auto due = blockMs + 1000.0 * 448 / 48000.0;
    CHECK (sent[0].timeMs >= start + due - 0.03 && sent[0].timeMs <= end + due + 0.03);

    sent.clear();
    e.pause();
    player.next();
    collect();
    CHECK (sent.size() == 2);
    for (const auto& n : sent)
        CHECK (n.velocity == 0);
}

TEST ("midi out: a note shared by two instruments ends with the last one")
{
    std::vector<int> sent;   // velocities
    const auto send = [&sent] (int channel, int pitch, int velocity)
    {
        CHECK (channel == 2 && pitch == 60);
        sent.push_back (velocity);
    };

    audio::MidiNoteGate gate;
    gate.handle ({ 0.0, 2, 60, 0 }, send);     // off without on: ignored
    gate.handle ({ 0.0, 2, 60, 90 }, send);
    gate.handle ({ 0.0, 2, 60, 70 }, send);
    gate.handle ({ 0.0, 2, 60, 0 }, send);
    CHECK ((sent == std::vector<int> { 90, 0, 70 }));
    gate.handle ({ 0.0, 2, 60, 0 }, send);
    CHECK ((sent == std::vector<int> { 90, 0, 70, 0 }));

    gate.handle ({ 0.0, 2, 60, 50 }, send);
    gate.allNotesOff (send);
    gate.allNotesOff (send);
    CHECK ((sent == std::vector<int> { 90, 0, 70, 0, 50, 0 }));
}

TEST ("midi: with notes going out and coming in, the callback still does not allocate")
{
    if (! allocations::available())
        return;

    audio::AudioEngine e;
    e.prepareToPlay (block, 48000.0);
    const auto p = fullProject();
    for (std::size_t i = 0; i < p.tracks.size(); ++i)
        e.publishSchedule (static_cast<int> (i), scheduleOf (p.tracks[i]));
    e.setMidiOutEnabled (true);
    e.play();

    Player player (e);
    long total = 0;
    int out = 0;
    for (int i = 0; i < 1000; ++i)
    {
        if (i % 9 == 0) e.liveNoteOn (40 + i % 40, 100, 17);
        if (i % 9 == 5) e.liveNoteOff (40 + (i - 5) % 40, 17);
        e.setTrackMix (i % 16, -i % 60, (i % 21 - 10) / 10.0);
        if (i % 300 == 200) e.restart();

        {
            const allocations::Scope count;
            player.next();
            total += count.changes();
        }
        if (i % 20 == 0)   // in between, the queue fills up on purpose
            e.getMidiOutQueue().readAll ([&out] (const audio::MidiOutNote&) { ++out; });
    }
    CHECK (total == 0);
    CHECK (out > 100);
}

TEST ("midi in: a live note sounds while it is held, also when stopped")
{
    audio::AudioEngine e;
    e.prepareToPlay (block, 48000.0);
    Player player (e);
    CHECK (player.skip (5) < 1.0e-6f);
    e.liveNoteOn (60, 100, 1);
    player.skip (10);
    CHECK (player.skip (100) > 0.01f);
    e.liveNoteOff (60, 1);
    player.skip (400);
    CHECK (player.skip (5) < 1.0e-3f);
}

TEST ("midi out: the sender delivers each note when it is due, in order, and turns the rest off at the end")
{
    audio::AudioEngine e;
    audio::MidiOutSender sender (e);

    struct Sent { juce::MidiMessage message; double ms; };
    std::vector<Sent> sent;   // only read once the sender has stopped
    sender.start ([&sent] (const juce::MidiMessage& m) { sent.push_back ({ m, juce::Time::getMillisecondCounterHiRes() }); });

    const auto now = juce::Time::getMillisecondCounterHiRes();
    auto& queue = e.getMidiOutQueue();
    queue.push ({ now + 60.0, 1, 60, 100 });
    queue.push ({ now + 90.0, 1, 60, 0 });
    queue.push ({ now + 30.0, 2, 64, 80 });   // another track of the same block, due before
    juce::Thread::sleep (200);
    sender.stop();
    CHECK (! sender.isSending());

    REQUIRE (sent.size() == 4);
    CHECK (sent[0].message.isNoteOn() && sent[0].message.getChannel() == 2 && sent[0].message.getNoteNumber() == 64);
    CHECK (sent[1].message.isNoteOn() && sent[1].message.getChannel() == 1 && sent[1].message.getVelocity() == 100);
    CHECK (sent[2].message.isNoteOff() && sent[2].message.getChannel() == 1);
    CHECK (sent[3].message.isNoteOff() && sent[3].message.getChannel() == 2);   // it was still on

    // Never early. How late depends on how busy the machine is, so the margin is wide.
    for (const auto& [i, due] : { std::pair { 0, 30.0 }, std::pair { 1, 60.0 }, std::pair { 2, 90.0 } })
    {
        const auto late = sent[static_cast<std::size_t> (i)].ms - (now + due);
        CHECK (late >= 0.0 && late < 100.0);
    }
}

TEST ("midi in: a keyboard plays in key, and every note ends with the instrument it began with")
{
    audio::AudioEngine e;
    e.prepareToPlay (block, 48000.0);
    Player player (e);
    audio::LiveMidiInput input (e);
    using News = std::vector<std::pair<int, bool>>;

    input.setTarget (1, { true, 0, model::Scale::Major });
    input.handle (juce::MidiMessage::noteOn (1, 61, static_cast<juce::uint8> (100)));   // C#: plays C
    CHECK ((input.takeNews() == News { { 60, true } }));
    input.handle (juce::MidiMessage::noteOn (1, 60, static_cast<juce::uint8> (100)));   // the same note
    input.takeNews();
    input.handle (juce::MidiMessage::noteOff (1, 61));
    CHECK (input.takeNews().empty());   // the other key still holds it
    player.skip (100);
    CHECK (player.skip (20) > 0.01f);

    // Another track and key while it is held.
    input.setTarget (6, {});
    input.handle (juce::MidiMessage::noteOff (1, 60));
    CHECK ((input.takeNews() == News { { 60, false } }));
    player.skip (400);
    CHECK (player.skip (5) < 1.0e-3f);

    // A device that goes away with keys down.
    input.setTarget (1, {});
    input.handle (juce::MidiMessage::noteOn (1, 70, static_cast<juce::uint8> (100)));
    player.skip (20);
    input.releaseAll();
    input.releaseAll();
    CHECK ((input.takeNews() == News { { 70, true }, { 70, false } }));
    player.skip (400);
    CHECK (player.skip (5) < 1.0e-3f);
}
