#include "model/TrackEditing.h"

#include <algorithm>
#include <cmath>
#include <unordered_map>

namespace chimedes::model
{

namespace
{
    template <typename Items>
    std::uint32_t nextId (const Items& items)
    {
        std::uint32_t highest = 0;
        for (const auto& item : items)
            highest = std::max (highest, item.id);
        return highest + 1;
    }
}

Node* findNodeMutable (Track& track, NodeId id) noexcept
{
    const auto it = std::find_if (track.nodes.begin(), track.nodes.end(),
                                  [id] (const Node& n) { return n.id == id; });
    return it != track.nodes.end() ? &*it : nullptr;
}

NodeId addNode (Track& track, double x, double y, std::vector<int> pitches, double durationBeats)
{
    Node node;
    node.id = nextId (track.nodes);
    node.x = x;
    node.y = y;
    node.pitches = std::move (pitches);
    node.durationBeats = durationBeats;
    track.nodes.push_back (node);

    if (track.findNode (track.startNode) == nullptr)
        track.startNode = node.id;
    else if (track.findNode (track.endNode) == nullptr)
        track.endNode = node.id;

    return node.id;
}

bool removeNode (Track& track, NodeId id)
{
    const auto before = track.nodes.size();
    std::erase_if (track.nodes, [id] (const Node& n) { return n.id == id; });

    if (track.nodes.size() == before)
        return false;

    std::erase_if (track.edges, [id] (const Edge& e) { return e.from == id || e.to == id; });

    if (track.startNode == id) track.startNode = noNode;
    if (track.endNode == id)   track.endNode = noNode;

    return true;
}

bool moveNode (Track& track, NodeId id, double x, double y)
{
    auto* node = findNodeMutable (track, id);
    if (node == nullptr)
        return false;

    node->x = x;
    node->y = y;
    return true;
}

std::optional<EdgeId> addEdge (Track& track, NodeId from, NodeId to)
{
    if (from == to || track.findNode (from) == nullptr || track.findNode (to) == nullptr)
        return std::nullopt;

    const auto exists = std::any_of (track.edges.begin(), track.edges.end(), [&] (const Edge& e)
    {
        const bool same = e.from == from && e.to == to;
        const bool reversed = e.from == to && e.to == from;
        return same || (! track.directed && reversed);
    });

    if (exists)
        return std::nullopt;

    const auto id = nextId (track.edges);
    track.edges.push_back ({ id, from, to });
    return id;
}

bool removeEdge (Track& track, EdgeId id)
{
    return std::erase_if (track.edges, [id] (const Edge& e) { return e.id == id; }) > 0;
}

GraphClip copyNodes (const Track& track, const std::vector<NodeId>& ids)
{
    const auto chosen = [&ids] (NodeId id) { return std::find (ids.begin(), ids.end(), id) != ids.end(); };

    GraphClip clip;
    for (const auto& n : track.nodes)
        if (chosen (n.id))
            clip.nodes.push_back (n);
    for (const auto& e : track.edges)
        if (chosen (e.from) && chosen (e.to))
            clip.edges.push_back (e);
    if (chosen (track.startNode)) clip.startNode = track.startNode;
    if (chosen (track.endNode))   clip.endNode = track.endNode;
    return clip;
}

std::vector<NodeId> pasteNodes (Track& track, const GraphClip& clip, double dx, double dy)
{
    if (clip.empty())
        return {};

    const auto byX = [] (const Node& a, const Node& b) { return a.x < b.x; };
    const auto [leftmost, rightmost] = std::minmax_element (clip.nodes.begin(), clip.nodes.end(), byX);
    dx = std::max (dx, -leftmost->x);

    // Pasting twice in the same place must not hide one copy under the other.
    constexpr double step = 20.0;
    const auto covered = [&]
    {
        return std::any_of (clip.nodes.begin(), clip.nodes.end(), [&] (const Node& n)
        {
            return std::any_of (track.nodes.begin(), track.nodes.end(), [&] (const Node& other)
            {
                return std::abs (other.x - (n.x + dx)) < 1.0 && std::abs (other.y - (n.y + dy)) < 1.0;
            });
        });
    };
    while (covered())
    {
        dx += step;
        dy += step;
    }

    const auto firstId = nextId (track.nodes);
    std::vector<NodeId> created;
    std::unordered_map<NodeId, NodeId> newIdOf;
    for (auto n : clip.nodes)
    {
        const auto id = firstId + static_cast<NodeId> (created.size());
        newIdOf[n.id] = id;
        created.push_back (id);
        n.id = id;
        n.x += dx;
        n.y += dy;
        track.nodes.push_back (std::move (n));
    }

    // addEdge drops the ones an undirected graph would count twice.
    for (const auto& e : clip.edges)
        addEdge (track, newIdOf.at (e.from), newIdOf.at (e.to));

    if (track.findNode (track.startNode) == nullptr)
        track.startNode = newIdOf.at (clip.startNode != noNode ? clip.startNode : leftmost->id);
    if (track.findNode (track.endNode) == nullptr)
    {
        const auto end = newIdOf.at (clip.endNode != noNode ? clip.endNode : rightmost->id);
        if (end != track.startNode)   // a single node is only the start
            track.endNode = end;
    }

    return created;
}

} // namespace chimedes::model
