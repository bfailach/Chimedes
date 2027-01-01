#include "TestFramework.h"
#include "TestGraphs.h"

#include "model/NoteNames.h"
#include "model/TrackEditing.h"

using namespace chimedes;

// ---------------------------------------------------------------------------
// Track editing
// ---------------------------------------------------------------------------

TEST ("editing: the first two nodes are the start and the end")
{
    model::Track t;
    const auto a = model::addNode (t, 0, 0);
    const auto b = model::addNode (t, 100, 0);
    const auto c = model::addNode (t, 200, 0);

    CHECK (t.startNode == a);
    CHECK (t.endNode == b);
    CHECK (a != b && b != c && a != c);
}

TEST ("editing: deleting a node deletes its edges and its start role")
{
    model::Track t;
    const auto a = model::addNode (t, 0, 0);
    const auto b = model::addNode (t, 100, 0);
    const auto c = model::addNode (t, 200, 0);
    model::addEdge (t, a, b);
    model::addEdge (t, b, c);

    CHECK (model::removeNode (t, a));
    CHECK (t.nodes.size() == 2);
    CHECK (t.edges.size() == 1);
    CHECK (t.startNode == model::noNode);
    CHECK (t.endNode == b);

    CHECK (! model::removeNode (t, a));  // no longer exists
}

TEST ("editing: a new node takes the start slot left free")
{
    model::Track t;
    const auto a = model::addNode (t, 0, 0);
    model::addNode (t, 100, 0);
    model::removeNode (t, a);

    const auto c = model::addNode (t, 50, 0);
    CHECK (t.startNode == c);
}

TEST ("editing: no duplicate edges and no node connected to itself")
{
    model::Track t;
    t.directed = true;
    const auto a = model::addNode (t, 0, 0);
    const auto b = model::addNode (t, 100, 0);

    CHECK (model::addEdge (t, a, b).has_value());
    CHECK (! model::addEdge (t, a, b).has_value());   // duplicate
    CHECK (! model::addEdge (t, a, a).has_value());   // loop
    CHECK (! model::addEdge (t, a, 99).has_value());  // missing node
    CHECK (model::addEdge (t, b, a).has_value());     // when directed, the reverse is a different edge

    model::Track u;
    u.directed = false;
    const auto c = model::addNode (u, 0, 0);
    const auto d = model::addNode (u, 100, 0);
    CHECK (model::addEdge (u, c, d).has_value());
    CHECK (! model::addEdge (u, d, c).has_value());   // when undirected it is the same one
}

TEST ("editing: moving and deleting edges")
{
    model::Track t;
    const auto a = model::addNode (t, 0, 0);
    const auto b = model::addNode (t, 100, 0);
    const auto e = model::addEdge (t, a, b);
    REQUIRE (e.has_value());

    CHECK (model::moveNode (t, b, 300, 40));
    CHECK_NEAR (t.findNode (b)->x, 300.0);
    CHECK_NEAR (t.findNode (b)->y, 40.0);

    CHECK (model::removeEdge (t, *e));
    CHECK (t.edges.empty());
    CHECK (! model::removeEdge (t, *e));
}

// ---------------------------------------------------------------------------
// Note names
// ---------------------------------------------------------------------------

TEST ("notes: names with octave, accidentals and MIDI numbers")
{
    CHECK (model::parsePitch ("C4") == 60);
    CHECK (model::parsePitch ("c4") == 60);
    CHECK (model::parsePitch ("A4") == 69);
    CHECK (model::parsePitch ("F#3") == 54);
    CHECK (model::parsePitch ("Bb2") == 46);
    CHECK (model::parsePitch ("C-1") == 0);
    CHECK (model::parsePitch ("E") == 64);   // octave 4 by default
    CHECK (model::parsePitch ("72") == 72);
}

TEST ("notes: invalid text is rejected")
{
    CHECK (! model::parsePitch ("").has_value());
    CHECK (! model::parsePitch ("H4").has_value());
    CHECK (! model::parsePitch ("C4x").has_value());
    CHECK (! model::parsePitch ("200").has_value());
    CHECK (! model::parsePitch ("G9#").has_value());
}

TEST ("notes: chords separated by spaces or commas")
{
    const auto chord = model::parsePitches ("C4 E4, G4");
    REQUIRE (chord.has_value());
    CHECK ((*chord == std::vector<int> { 60, 64, 67 }));

    CHECK (! model::parsePitches ("").has_value());
    CHECK (! model::parsePitches ("C4 X9").has_value());
}

TEST ("notes: from number to name and back")
{
    CHECK (model::pitchName (60) == "C4");
    CHECK (model::pitchName (61) == "C#4");
    CHECK (model::pitchName (57) == "A3");
    CHECK (model::pitchNames ({ 60, 64, 67 }) == "C4 E4 G4");

    for (int p = 0; p <= 127; ++p)
        CHECK (model::parsePitch (model::pitchName (p)) == p);
}

// ---------------------------------------------------------------------------
// Copy and paste
// ---------------------------------------------------------------------------

TEST ("paste: the nodes and the edges between them, moved, with new ids")
{
    model::Track t;
    const auto a = model::addNode (t, 0, 0, { 60, 64 }, 0.5);
    const auto b = model::addNode (t, 100, 50);
    const auto c = model::addNode (t, 200, 0);
    model::addEdge (t, a, b);
    model::addEdge (t, b, c);

    const auto clip = model::copyNodes (t, { a, b, 99 });   // 99 does not exist
    CHECK (clip.nodes.size() == 2);
    CHECK (clip.edges.size() == 1);   // the one to c stays out

    const auto before = t;
    const auto created = model::pasteNodes (t, clip, 300, 20);
    REQUIRE (created.size() == 2);
    REQUIRE (t.nodes.size() == 5 && t.edges.size() == 3);

    const auto* copyOfA = t.findNode (created[0]);
    REQUIRE (copyOfA != nullptr);
    CHECK_NEAR (copyOfA->x, 300);
    CHECK_NEAR (copyOfA->y, 20);
    CHECK_NEAR (copyOfA->durationBeats, 0.5);
    CHECK ((copyOfA->pitches == std::vector<int> { 60, 64 }));
    CHECK (t.edges.back().from == created[0] && t.edges.back().to == created[1]);

    // What was there does not change.
    CHECK (std::equal (before.nodes.begin(), before.nodes.end(), t.nodes.begin()));
    CHECK (t.startNode == a && t.endNode == b);
}

TEST ("paste: never before beat 0 nor exactly on top of another node, and the shape is kept")
{
    model::Track t;
    const auto a = model::addNode (t, 50, 0);
    const auto b = model::addNode (t, 150, 30);
    const auto clip = model::copyNodes (t, { a, b });

    const auto early = model::pasteNodes (t, clip, -400, 200);
    CHECK_NEAR (t.findNode (early[0])->x, 0);
    CHECK_NEAR (t.findNode (early[1])->x, 100);

    for (int i = 0; i < 3; ++i)
    {
        const auto copy = model::pasteNodes (t, clip, 0, 0);
        CHECK_NEAR (t.findNode (copy[1])->x - t.findNode (copy[0])->x, 100);
    }
    for (std::size_t i = 0; i < t.nodes.size(); ++i)
        for (std::size_t j = i + 1; j < t.nodes.size(); ++j)
            CHECK (t.nodes[i].x != t.nodes[j].x || t.nodes[i].y != t.nodes[j].y);
}

TEST ("paste: an empty track gets a start and an end")
{
    model::Track t;
    const auto a = model::addNode (t, 300, 0);
    const auto b = model::addNode (t, 100, 0);
    const auto c = model::addNode (t, 200, 0);
    model::addEdge (t, a, b);

    model::Track whole;   // with the original ones
    const auto all = model::pasteNodes (whole, model::copyNodes (t, { a, b, c }), 0, 0);
    CHECK (whole.startNode == all[0] && whole.endNode == all[1]);

    t.startNode = t.endNode = c;
    model::Track part;    // without them: from left to right
    const auto some = model::pasteNodes (part, model::copyNodes (t, { a, b }), 0, 0);
    CHECK (part.startNode == some[1] && part.endNode == some[0]);

    model::Track single;
    model::pasteNodes (single, model::copyNodes (t, { a }), 0, 0);
    CHECK (single.startNode != model::noNode && single.endNode == model::noNode);

    CHECK (model::pasteNodes (single, {}, 0, 0).empty());
}

TEST ("paste: from a directed graph to an undirected one, one edge per pair")
{
    model::Track directed, undirected;
    undirected.directed = false;
    const auto a = model::addNode (directed, 0, 0);
    const auto b = model::addNode (directed, 100, 0);
    model::addEdge (directed, a, b);
    model::addEdge (directed, b, a);

    model::pasteNodes (undirected, model::copyNodes (directed, { a, b }), 0, 0);
    CHECK (undirected.edges.size() == 1);
}
