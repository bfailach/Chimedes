#include "TestFramework.h"
#include "TestGraphs.h"

#include <set>

#include "engine/Export.h"
#include "model/DemoProject.h"
#include "model/ProjectFile.h"

using namespace chimedes;

namespace
{
    model::Project threeTracks()
    {
        model::Project p;
        for (model::TrackId id = 1; id <= 3; ++id)
        {
            auto t = model::makeDemoTrack();
            t.id = id;
            p.tracks.push_back (t);
        }
        return p;
    }

    // Values of a controller in a MIDI file, as (channel, value). Good enough for these
    // files: no other message of theirs has this pair of bytes.
    std::set<std::pair<int, int>> controllers (const std::vector<std::uint8_t>& midi, int controller)
    {
        std::set<std::pair<int, int>> found;
        for (std::size_t i = 0; i + 2 < midi.size(); ++i)
            if ((midi[i] & 0xf0) == 0xb0 && midi[i + 1] == controller)
                found.insert ({ midi[i] & 0x0f, midi[i + 2] });
        return found;
    }
}

TEST ("mixer: solo silences the other tracks, and mute wins over solo")
{
    auto p = threeTracks();
    for (const auto& t : p.tracks)
        CHECK (model::isAudible (p, t));

    p.tracks[1].soloed = true;
    CHECK (! model::isAudible (p, p.tracks[0]) && model::isAudible (p, p.tracks[1]) && ! model::isAudible (p, p.tracks[2]));

    p.tracks[2].soloed = true;
    CHECK (! model::isAudible (p, p.tracks[0]) && model::isAudible (p, p.tracks[1]) && model::isAudible (p, p.tracks[2]));

    p.tracks[1].muted = true;
    CHECK (! model::isAudible (p, p.tracks[1]) && model::isAudible (p, p.tracks[2]));
}

TEST ("mixer: decibels to gain")
{
    CHECK_NEAR (model::volumeGain (0.0), 1.0);
    CHECK_NEAR (model::volumeGain (-20.0), 0.1);
    CHECK_NEAR (model::volumeGain (model::minVolumeDb), 0.0);
    CHECK_NEAR (model::volumeGain (100.0), model::volumeGain (model::maxVolumeDb));
}

TEST ("mixer: volume, pan and solo are saved; missing or out-of-range values are safe")
{
    auto p = threeTracks();
    p.tracks[0].volumeDb = -7.5;
    p.tracks[1].pan = -0.35;
    p.tracks[2].soloed = true;
    CHECK (model::projectFromJson (model::projectToJson (p)).project == p);

    const auto old = model::projectFromJson (R"({ "format": "chimedes", "tracks": [ {}, { "volume": 90, "pan": -4 } ] })");
    REQUIRE (old.ok && old.project.tracks.size() == 2);
    CHECK_NEAR (old.project.tracks[0].volumeDb, 0.0);
    CHECK_NEAR (old.project.tracks[0].pan, 0.0);
    CHECK (! old.project.tracks[0].soloed);
    CHECK_NEAR (old.project.tracks[1].volumeDb, model::maxVolumeDb);
    CHECK_NEAR (old.project.tracks[1].pan, -1.0);
}

TEST ("mixer: the MIDI file follows solo and carries volume and pan")
{
    auto p = threeTracks();
    const auto flat = engine::exportMidi (p, 8.0);
    CHECK (controllers (flat, 7).empty() && controllers (flat, 10).empty());
    CHECK (engine::midiChannels (p).size() == 1);   // the same sound three times

    // Another mix needs its own channel, or it would change the other tracks.
    p.tracks[1].volumeDb = -12.0;
    p.tracks[1].pan = 1.0;
    const auto channels = engine::midiChannels (p);
    CHECK (channels.size() == 2);
    const auto channel = channels.at ({ p.tracks[1].instrument, -12.0, 1.0 });
    const auto mixed = engine::exportMidi (p, 8.0);
    CHECK ((controllers (mixed, 7) == std::set<std::pair<int, int>> { { channel, 50 } }));
    CHECK ((controllers (mixed, 10) == std::set<std::pair<int, int>> { { channel, 127 } }));

    p.tracks[0].soloed = true;
    auto alone = p;
    alone.tracks.resize (1);
    CHECK (engine::exportMidi (p, 8.0) == engine::exportMidi (alone, 8.0));
}
