#include "TestFramework.h"
#include "TestGraphs.h"

#include <algorithm>

#include "engine/Export.h"
#include "engine/Scheduler.h"
#include "model/DemoProject.h"
#include "model/ProjectFile.h"
#include "model/Randomizer.h"
#include "model/Scales.h"

using namespace chimedes;

TEST ("scales: every one starts on the tonic and goes up within the octave")
{
    for (const auto& s : model::allScales())
    {
        CHECK (s.semitones.front() == 0);
        CHECK (s.semitones.back() < 12);
        CHECK (std::is_sorted (s.semitones.begin(), s.semitones.end()));
        CHECK (std::adjacent_find (s.semitones.begin(), s.semitones.end()) == s.semitones.end());
        CHECK (&model::scaleInfo (s.scale) == &s);
    }
}

TEST ("key lock: each note goes to the closest one in the key; on a tie, down")
{
    const model::KeyLock cMajor { true, 0, model::Scale::Major };
    CHECK (model::snapToKey (cMajor, 60) == 60);
    CHECK (model::snapToKey (cMajor, 61) == 60);   // C#: between C and D
    CHECK (model::snapToKey (cMajor, 70) == 69);   // A#: between A and B

    const model::KeyLock dPentatonic { true, 2, model::Scale::MinorPentatonic };   // D F G A C
    CHECK (model::snapToKey (dPentatonic, 64) == 65);   // E is closer to F
    CHECK (model::snapToKey (dPentatonic, 63) == 62);

    CHECK (model::snapToKey (model::KeyLock { false, 0, model::Scale::Major }, 61) == 61);
}

TEST ("key lock: in every key, MIDI notes stay in key, in range and in order")
{
    int outside = 0, disordered = 0;
    for (const auto& s : model::allScales())
        for (int root = 0; root < 12; ++root)
        {
            const model::KeyLock key { true, root, s.scale };
            int previous = 0;
            for (int p = 0; p <= 127; ++p)
            {
                const auto snapped = model::snapToKey (key, p);
                outside += snapped < 0 || snapped > 127 || ! model::isInKey (key, snapped);
                disordered += snapped < previous;
                previous = snapped;
            }
        }
    CHECK (outside == 0);
    CHECK (disordered == 0);
}

TEST ("key lock: a chord does not repeat a note")
{
    const model::KeyLock cMajor { true, 0, model::Scale::Major };
    CHECK ((model::snapToKey (cMajor, std::vector<int> { 60, 61, 64 }) == std::vector<int> { 60, 64 }));
}

TEST ("key lock: the schedule and the MIDI file play in key and the nodes keep their notes")
{
    auto t = model::makeCarouselTrack();
    const auto before = t;
    const model::KeyLock key { true, 6, model::Scale::WholeTone };

    const auto free = engine::buildSchedule (t);
    const auto locked = engine::buildSchedule (t, key);
    REQUIRE (free.ok() && locked.ok());
    REQUIRE (free.schedule->events.size() == locked.schedule->events.size());

    bool changed = false;
    for (std::size_t i = 0; i < locked.schedule->events.size(); ++i)
    {
        CHECK_NEAR (locked.schedule->events[i].startBeat, free.schedule->events[i].startBeat);
        changed = changed || locked.schedule->events[i].pitches != free.schedule->events[i].pitches;
        for (const auto p : locked.schedule->events[i].pitches)
            CHECK (model::isInKey (key, p));
    }
    CHECK (changed);
    CHECK (t == before);

    model::Project p;
    p.tracks = { t };
    const auto open = engine::exportMidi (p, 16.0);
    p.key = key;
    CHECK (engine::exportMidi (p, 16.0) != open);
}

TEST ("key lock: random notes use the key, and the shape does not depend on it")
{
    for (std::uint32_t seed = 1; seed <= 60; ++seed)
    {
        const auto key = model::randomKey (seed);
        CHECK (key.enabled && key.root >= 0 && key.root < 12);

        model::Track free, locked;
        model::randomizeGraph (free, seed);
        model::randomizeGraph (locked, seed, key);
        CHECK (free.edges == locked.edges);

        const auto inKey = [&key] (const model::Track& t)
        {
            return std::all_of (t.nodes.begin(), t.nodes.end(), [&key] (const model::Node& n)
            {
                return std::all_of (n.pitches.begin(), n.pitches.end(), [&key] (int p) { return model::isInKey (key, p); });
            });
        };
        CHECK (inKey (locked));
        model::randomizeNotes (locked, seed + 1000, key);
        CHECK (inKey (locked));
    }
}

TEST ("key lock: it is saved, and an unknown key leaves it off")
{
    model::Project p;
    p.tracks = { model::makeDemoTrack() };
    CHECK (model::projectToJson (p).find ("\"key\"") == std::string::npos);

    for (const auto& s : model::allScales())
    {
        p.key = { true, 10, s.scale };
        CHECK (model::projectFromJson (model::projectToJson (p)).project.key == p.key);
    }
    p.key.enabled = false;   // the chosen key is remembered while it is off
    CHECK (model::projectFromJson (model::projectToJson (p)).project.key == p.key);

    for (const auto* key : { R"({ "lock": true, "root": "H", "scale": "major" })", R"({ "lock": true, "root": "C", "scale": "?" })",
                             R"({ "lock": true })", "7" })
    {
        const auto loaded = model::projectFromJson (std::string (R"({ "format": "chimedes", "key": )") + key + " }");
        CHECK (loaded.ok);
        CHECK (! loaded.project.key.enabled);
    }
}
