// Tests of the audio engine. They run it directly, block by block, so they need no
// sound card.

#include "../TestFramework.h"
#include "AllocationCounter.h"

#include <atomic>
#include <chrono>
#include <cmath>
#include <thread>

#include "audio/AudioEngine.h"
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
