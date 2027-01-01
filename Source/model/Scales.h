#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include "model/Track.h"

// Scales and the project's key lock.
namespace chimedes::model
{

struct ScaleInfo
{
    Scale scale;
    const char* id;                 // in the project file
    const char* name;               // in the UI
    std::vector<int> semitones;     // from the tonic, in order, starting with 0
};

// Every scale, in menu order.
const std::vector<ScaleInfo>& allScales();
const ScaleInfo& scaleInfo (Scale scale);

// "C", "C#", ... for 0..11.
std::string rootName (int root);

// "D natural minor"
std::string keyName (const KeyLock& key);

bool isInKey (const KeyLock& key, int pitch);   // always true with the lock off

// The closest note of the key; halfway between two, the lower one. With the lock
// off, the same note. The result is always a MIDI note (0..127).
int snapToKey (const KeyLock& key, int pitch);

// The notes of a chord in the key, from low to high and without repeats (two notes
// can land on the same one). With the lock off, the chord as it is.
std::vector<int> snapToKey (const KeyLock& key, const std::vector<int>& pitches);

} // namespace chimedes::model
