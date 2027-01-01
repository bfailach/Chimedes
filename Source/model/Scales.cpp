#include "model/Scales.h"

#include <algorithm>
#include <array>

namespace chimedes::model
{

const std::vector<ScaleInfo>& allScales()
{
    static const std::vector<ScaleInfo> scales {
        { Scale::Major,           "major",            "major",            { 0, 2, 4, 5, 7, 9, 11 } },
        { Scale::NaturalMinor,    "natural-minor",    "natural minor",    { 0, 2, 3, 5, 7, 8, 10 } },
        { Scale::HarmonicMinor,   "harmonic-minor",   "harmonic minor",   { 0, 2, 3, 5, 7, 8, 11 } },
        { Scale::MelodicMinor,    "melodic-minor",    "melodic minor",    { 0, 2, 3, 5, 7, 9, 11 } },
        { Scale::Dorian,          "dorian",           "dorian",           { 0, 2, 3, 5, 7, 9, 10 } },
        { Scale::Phrygian,        "phrygian",         "phrygian",         { 0, 1, 3, 5, 7, 8, 10 } },
        { Scale::Lydian,          "lydian",           "lydian",           { 0, 2, 4, 6, 7, 9, 11 } },
        { Scale::Mixolydian,      "mixolydian",       "mixolydian",       { 0, 2, 4, 5, 7, 9, 10 } },
        { Scale::Locrian,         "locrian",          "locrian",          { 0, 1, 3, 5, 6, 8, 10 } },
        { Scale::MajorPentatonic, "major-pentatonic", "major pentatonic", { 0, 2, 4, 7, 9 } },
        { Scale::MinorPentatonic, "minor-pentatonic", "minor pentatonic", { 0, 3, 5, 7, 10 } },
        { Scale::Blues,           "blues",            "blues",            { 0, 3, 5, 6, 7, 10 } },
        { Scale::WholeTone,       "whole-tone",       "whole tone",       { 0, 2, 4, 6, 8, 10 } },
    };
    return scales;
}

const ScaleInfo& scaleInfo (Scale scale)
{
    for (const auto& s : allScales())
        if (s.scale == scale)
            return s;
    return allScales().front();
}

std::string rootName (int root)
{
    static constexpr std::array<const char*, 12> names { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    return names[static_cast<std::size_t> (((root % 12) + 12) % 12)];
}

std::string keyName (const KeyLock& key)
{
    return rootName (key.root) + " " + scaleInfo (key.scale).name;
}

bool isInKey (const KeyLock& key, int pitch)
{
    if (! key.enabled)
        return true;

    const auto step = (((pitch - key.root) % 12) + 12) % 12;
    const auto& notes = scaleInfo (key.scale).semitones;
    return std::find (notes.begin(), notes.end(), step) != notes.end();
}

int snapToKey (const KeyLock& key, int pitch)
{
    // No scale leaves more than three semitones between notes, but at the ends of
    // the MIDI range the closest note can only be on one side.
    for (int distance = 0; distance < 12; ++distance)
        for (const auto candidate : { pitch - distance, pitch + distance })
            if (candidate >= 0 && candidate <= 127 && isInKey (key, candidate))
                return candidate;

    return pitch;
}

std::vector<int> snapToKey (const KeyLock& key, const std::vector<int>& pitches)
{
    if (! key.enabled)
        return pitches;

    std::vector<int> out;
    for (const auto p : pitches)
        out.push_back (snapToKey (key, p));
    std::sort (out.begin(), out.end());
    out.erase (std::unique (out.begin(), out.end()), out.end());
    return out;
}

} // namespace chimedes::model
