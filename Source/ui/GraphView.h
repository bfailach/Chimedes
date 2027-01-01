#pragma once

#include <memory>
#include <optional>
#include <unordered_map>
#include <vector>

#include <juce_gui_basics/juce_gui_basics.h>

#include "engine/Schedule.h"
#include "model/Track.h"
#include "model/TrackEditing.h"
#include "ui/EditCallbacks.h"

namespace chimedes::ui
{

// Graph canvas, drawn as a star atlas: each node is a star whose size follows its
// velocity. During playback, a spark travels along the edge towards the next note
// and the star flashes in its note's colour (see theme::pitchColour), with ripples
// in neighbouring colours; the path played stays as a pastel trail until the next
// cycle starts.
//
// The window passes it a single track (graphs never overlap on screen); the code can
// still draw extra tracks dimmed underneath, each with its own animation. It is also
// the editor:
//
//   double-click on empty space .. create node
//   drag the centre .............. move node
//   drag the edge ................ connect to another node
//   click a node or edge ......... select (Delete removes it)
//   Shift + click a node ......... add it to the selection, or take it out
//   Shift + drag on empty space .. select the nodes inside the rectangle
//   drag a selected node ......... move all the selected ones
//   right-click .................. mark as start or end, cut, copy, paste, delete
//   wheel ........................ zoom
//   drag on empty space .......... pan (also with the middle button)
class GraphView : public juce::Component
{
public:
    static constexpr int rulerHeight = 28;
    static constexpr float nodeRadius = 20.0f;

    GraphView();

    // A track to draw. The pointers must stay alive until the next call to
    // setTracks (the window repeats it after every change).
    struct TrackView
    {
        const model::Track* track = nullptr;
        std::shared_ptr<const engine::Schedule> schedule;   // nullptr = silent
        std::vector<model::NodeId> unreachable;
    };

    void setTracks (std::vector<TrackView> tracks, std::size_t activeIndex);

    // With the key lock on, the labels show the notes that are played.
    void setKeyLock (const model::KeyLock& newKey);

    // Global position in beats since playback started; each track converts it to
    // its own cycle. `bpm` allows interpolating to animate at 60 fps.
    void setPlayhead (double positionBeats, bool isPlaying, double bpm);

    EditCallbacks callbacks;
    std::function<void()> onSelectionChanged;

    // The clipboard is shared by every canvas, so the window keeps it. The position is
    // where the menu was opened, in the model.
    enum class ClipboardAction { Cut, Copy, Paste, Duplicate };
    std::function<void (ClipboardAction, juce::Point<double> position)> onClipboardAction;
    std::function<bool()> canPaste;
    std::function<void (std::size_t trackIndex)> onActivateTrack;   // click on another track

    // Sets zoom and scroll so the whole graph fits in `visibleArea`
    // (in this component's coordinates), without zooming in past 100 %.
    void zoomToFit (juce::Rectangle<int> visibleArea);

    // Rounds the bottom corners (for the canvas inside a floating track window).
    void setBottomCornerRadius (float radius);

    // The selected node; noNode if there is none, or several.
    model::NodeId getSelectedNode() const noexcept;
    std::vector<model::NodeId> getSelectedNodes() const;
    void selectNode (model::NodeId node);
    void selectAll();
    void deleteSelection();

    // Adds the clip and selects it: centred on `centre` (in the model) or, without it, a
    // little away from where it was copied.
    void paste (const model::GraphClip& clip, std::optional<juce::Point<double>> centre);

    // Point of the model under the mouse, if it is over this canvas.
    std::optional<juce::Point<double>> mouseInModel() const;

    // For the keyboard: moves the selected nodes, and selects the next one (+1) or the
    // previous one (-1) from left to right.
    void nudgeSelection (double dx, double dy);
    void selectNeighbour (int direction);

    // juce::Component
    void paint (juce::Graphics& g) override;
    void mouseMove (const juce::MouseEvent& e) override;
    void mouseExit (const juce::MouseEvent& e) override;
    void mouseDown (const juce::MouseEvent& e) override;
    void mouseDrag (const juce::MouseEvent& e) override;
    void mouseUp (const juce::MouseEvent& e) override;
    void mouseDoubleClick (const juce::MouseEvent& e) override;
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override;

private:
    enum class Drag { None, MovingNodes, Connecting, Panning, Selecting };

    // Coordinates: the model uses pixels at 100 % zoom; the screen applies zoom
    // and scroll. `viewOrigin` is the model point at the top-left corner of the
    // area below the ruler.
    juce::Point<float> toScreen (double x, double y) const noexcept;
    juce::Point<float> toScreen (const model::Node& node) const noexcept;
    juce::Point<double> toModel (juce::Point<float> screen) const noexcept;

    const model::Node* nodeAt (juce::Point<float> screen) const noexcept;
    bool isOnRing (const model::Node& node, juce::Point<float> screen) const noexcept;
    model::EdgeId edgeAt (juce::Point<float> screen) const noexcept;

    void showNodeMenu (model::NodeId node);
    void showCanvasMenu();
    void runClipboardAction (ClipboardAction action);
    void setSelection (std::vector<model::NodeId> nodes, model::EdgeId edge = 0);
    void setSelection (model::NodeId node, model::EdgeId edge);
    bool isSelected (model::NodeId node) const noexcept;
    juce::Rectangle<float> selectionRectangle() const;

    // Animation state of a note that sounded.
    struct Onset
    {
        double ms = 0.0;                    // when it started sounding
        std::vector<int> pitches;
        model::NodeId from = model::noNode;
    };

    // A track on the canvas, with its own animation (each track has its own cycle).
    struct Layer
    {
        model::TrackId id = 0;
        const model::Track* track = nullptr;
        std::shared_ptr<const engine::Schedule> schedule;
        std::vector<model::NodeId> unreachable;

        double animBeat = 0.0;                                     // position in its cycle
        std::unordered_map<model::NodeId, Onset> onsets;           // current cycle
        std::unordered_map<model::NodeId, Onset> previousOnsets;   // trail fading out
        double cycleStartMs = -1.0e9;
    };

    // Playback animation: called on every screen refresh.
    void onFrame();
    void detectOnsets (Layer& layer, double fromBeat, double toBeat, double nowMs);
    void startNewCycle (Layer& layer, double nowMs);
    bool isAnimating (double nowMs) const noexcept;

    float starRadius (const model::Node& node) const noexcept;
    const Layer* activeLayer() const noexcept;
    std::optional<std::size_t> backgroundTrackAt (juce::Point<float> screen) const;

    void paintSky (juce::Graphics& g) const;
    void paintAtlasGrid (juce::Graphics& g) const;
    void paintRuler (juce::Graphics& g) const;
    void paintLayer (juce::Graphics& g, const Layer& layer, bool isActive, double nowMs) const;
    void paintEdges (juce::Graphics& g, const Layer& layer, bool isActive) const;
    void paintLitEdges (juce::Graphics& g, const Layer& layer, double nowMs) const;
    void paintSparks (juce::Graphics& g, const Layer& layer) const;
    void paintNodes (juce::Graphics& g, const Layer& layer, bool isActive, double nowMs) const;
    void paintPlayhead (juce::Graphics& g) const;
    void paintConnectionPreview (juce::Graphics& g) const;
    void paintSelectionRectangle (juce::Graphics& g) const;
    void paintEmptyHint (juce::Graphics& g) const;

    static bool isSounding (const Layer& layer, model::NodeId node) noexcept;
    static bool isUnreachable (const Layer& layer, model::NodeId node) noexcept;

    std::vector<Layer> layers;
    std::size_t active = 0;
    const model::Track* track = nullptr;   // the active track (the one being edited)

    double playheadBeat = 0.0;      // global position
    double playheadMs = 0.0;        // when `playheadBeat` arrived
    double currentBpm = 120.0;
    bool playing = false;

    float bottomCornerRadius = 0.0f;

    juce::VBlankAttachment vblank { this, [this] { onFrame(); } };

    juce::Point<double> viewOrigin { -80.0, -60.0 };
    float zoom = 1.0f;

    model::KeyLock key;

    std::vector<model::NodeId> selectedNodes;   // after an undo, some may no longer exist
    model::EdgeId selectedEdge = 0;

    // Notes and duration inherited by new nodes (those of the last selected one).
    std::vector<int> lastPitches { 60 };
    double lastDuration = 1.0;

    Drag drag = Drag::None;
    model::NodeId dragNode = model::noNode;
    juce::Point<double> dragStart;          // where the mouse went down, in the model
    std::vector<std::pair<model::NodeId, juce::Point<double>>> dragPositions;   // of the moving nodes, at that moment
    juce::Point<double> menuPosition;
    juce::Point<double> panStartOrigin;
    juce::Point<float> mousePosition;
    model::NodeId hoverTarget = model::noNode;
    model::NodeId hoverNode = model::noNode;   // under the mouse: shows its notes

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GraphView)
};

} // namespace chimedes::ui
