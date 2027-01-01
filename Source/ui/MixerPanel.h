#pragma once

#include <functional>
#include <memory>
#include <vector>

#include <juce_gui_basics/juce_gui_basics.h>

#include "model/Track.h"

namespace chimedes::ui
{

// The mixer: a floating panel with a strip per track (volume, pan, mute and solo). With
// more tracks than fit, it scrolls sideways. As the other panels, it only shows the
// project: every change goes through the callbacks.
class MixerPanel : public juce::Component
{
public:
    static constexpr int height = 226;

    MixerPanel();
    ~MixerPanel() override;

    std::function<void (std::size_t)> onSelect;
    std::function<void (std::size_t)> onToggleMute;
    std::function<void (std::size_t)> onToggleSolo;

    // A volume or pan change. Between onBeginDrag and onEndDrag it is a single
    // continuous one (one undo step); outside them, a change on its own.
    std::function<void()> onBeginDrag;
    std::function<void (std::size_t, double volumeDb, double pan)> onMix;
    std::function<void()> onEndDrag;

    void refresh (const model::Project& project, std::size_t activeIndex);

    // Width it needs to show every strip.
    int getIdealWidth() const;

    void paint (juce::Graphics& g) override;
    void resized() override;

private:
    class Strip;

    static constexpr int stripWidth = 68;
    static constexpr int padding = 10;

    juce::Component content;
    juce::Viewport viewport;
    std::vector<std::unique_ptr<Strip>> strips;
    std::size_t active = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MixerPanel)
};

} // namespace chimedes::ui
