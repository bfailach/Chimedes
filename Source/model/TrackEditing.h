#pragma once

#include <optional>
#include <vector>

#include "model/Track.h"

// Editing operations on a track. They are pure functions on the model: the UI
// calls them inside an undo action and then recomputes the schedule.
namespace chimedes::model
{

Node* findNodeMutable (Track& track, NodeId id) noexcept;

// Creates a node and returns its id. If the track has no start node, the new node
// becomes it; if it has a start but no end, it becomes the end. So a new track can
// be played as soon as it has two connected nodes.
NodeId addNode (Track& track, double x, double y,
                std::vector<int> pitches = { 60 }, double durationBeats = 1.0);

// Deletes a node and its edges. If it was the start or the end, the track loses it.
bool removeNode (Track& track, NodeId id);

bool moveNode (Track& track, NodeId id, double x, double y);

// Connects two nodes. Returns nullopt if either does not exist, if they are the same
// node or if the edge already exists (in undirected graphs, also the other way round).
std::optional<EdgeId> addEdge (Track& track, NodeId from, NodeId to);

bool removeEdge (Track& track, EdgeId id);

// A piece of a graph: some nodes and the edges between them, to copy and paste. The
// start and the end are kept when they are among the nodes.
struct GraphClip
{
    std::vector<Node> nodes;
    std::vector<Edge> edges;
    NodeId startNode = noNode;
    NodeId endNode = noNode;

    bool empty() const noexcept { return nodes.empty(); }
};

// Copies the nodes with those ids (the ones that exist) and the edges between them.
GraphClip copyNodes (const Track& track, const std::vector<NodeId>& ids);

// Adds the clip to the track, moved by (dx, dy), and returns the new nodes. Nothing ends
// up left of beat 0, nor exactly on top of a node that was there: the whole piece moves
// instead, so its shape and its rhythm stay the same. A track with no start or no end
// takes the clip's, or else its leftmost or rightmost node.
std::vector<NodeId> pasteNodes (Track& track, const GraphClip& clip, double dx, double dy);

} // namespace chimedes::model
