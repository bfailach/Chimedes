#include "engine/Adjacency.h"

#include <algorithm>
#include <cmath>
#include <unordered_map>

namespace chimedes::engine
{

Adjacency buildAdjacency (const model::Track& track)
{
    Adjacency adjacency;

    // Looked up by id: searching the list for every edge made this quadratic.
    std::unordered_map<model::NodeId, const model::Node*> nodes;
    nodes.reserve (track.nodes.size());

    for (const auto& node : track.nodes)
    {
        adjacency[node.id];  // every node gets an entry, even without neighbours
        nodes.emplace (node.id, &node);
    }

    for (const auto& edge : track.edges)
    {
        const auto from = nodes.find (edge.from);
        const auto to = nodes.find (edge.to);
        if (from == nodes.end() || to == nodes.end())
            continue;

        const auto length = std::hypot (to->second->x - from->second->x, to->second->y - from->second->y);
        adjacency[edge.from].push_back ({ edge.to, length });

        if (! track.directed)
            adjacency[edge.to].push_back ({ edge.from, length });
    }

    for (auto& [id, neighbors] : adjacency)
    {
        std::sort (neighbors.begin(), neighbors.end(), [] (const Neighbor& a, const Neighbor& b)
        {
            return a.length != b.length ? a.length < b.length : a.node < b.node;
        });
    }

    return adjacency;
}

} // namespace chimedes::engine
