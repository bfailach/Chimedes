#include "model/Track.h"

#include <algorithm>
#include <cmath>

namespace chimedes::model
{

const Node* Track::findNode (NodeId nodeId) const noexcept
{
    const auto it = std::find_if (nodes.begin(), nodes.end(),
                                  [nodeId] (const Node& n) { return n.id == nodeId; });
    return it != nodes.end() ? &*it : nullptr;
}

double Track::edgeLength (const Edge& edge) const noexcept
{
    const auto* a = findNode (edge.from);
    const auto* b = findNode (edge.to);

    if (a == nullptr || b == nullptr)
        return 0.0;

    return std::hypot (b->x - a->x, b->y - a->y);
}

bool isAudible (const Project& project, const Track& track) noexcept
{
    const auto anySolo = std::any_of (project.tracks.begin(), project.tracks.end(), [] (const Track& t) { return t.soloed; });
    return ! track.muted && (track.soloed || ! anySolo);
}

double volumeGain (double volumeDb) noexcept
{
    return volumeDb <= minVolumeDb ? 0.0 : std::pow (10.0, std::min (volumeDb, maxVolumeDb) / 20.0);
}

} // namespace chimedes::model
