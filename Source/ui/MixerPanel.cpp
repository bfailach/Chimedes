#include "MixerPanel.h"

#include <cmath>

#include "ui/Text.h"
#include "ui/Theme.h"
#include "ui/TrackButtons.h"

namespace chimedes::ui
{

class MixerPanel::Strip : public juce::Component
{
public:
    explicit Strip (MixerPanel& ownerToUse) : owner (ownerToUse)
    {
        name.setFont (theme::sans (12.0f));
        name.setJustificationType (juce::Justification::centred);
        name.setMinimumHorizontalScale (1.0f);
        name.setInterceptsMouseClicks (false, false);

        value.setFont (theme::mono (11.0f));
        value.setJustificationType (juce::Justification::centred);
        value.setColour (juce::Label::textColourId, theme::textSecondary);
        value.setInterceptsMouseClicks (false, false);

        // More travel for the volumes in use than for the ones close to silence.
        volume.setRange (model::minVolumeDb, model::maxVolumeDb, 0.5);
        volume.setSkewFactorFromMidPoint (-12.0);
        volume.setDoubleClickReturnValue (true, 0.0);
        volume.setTooltip ("Volume (double-click: 0 dB)");

        pan.setRange (-1.0, 1.0, 0.05);
        pan.setDoubleClickReturnValue (true, 0.0);
        pan.setTooltip ("Pan (double-click: centre)");
        pan.getProperties().set ("fromCentre", true);   // see ChimedesLookAndFeel

        for (auto* slider : { &volume, &pan })
        {
            slider->setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
            slider->onDragStart = [this] { owner.onBeginDrag(); };
            slider->onDragEnd = [this] { owner.onEndDrag(); };
            slider->onValueChange = [this]
            {
                showValue();
                owner.onMix (index, volume.getValue(), pan.getValue());
            };
        }

        mute.onClick = [this] { owner.onToggleMute (index); };
        solo.onClick = [this] { owner.onToggleSolo (index); };
        solo.setTooltip ("Solo: only the soloed tracks play");

        for (auto* c : std::initializer_list<juce::Component*> { &name, &volume, &value, &pan, &mute, &solo })
            addAndMakeVisible (c);
    }

    void update (std::size_t newIndex, const model::Project& project, bool isActive)
    {
        index = newIndex;
        active = isActive;

        const auto& track = project.tracks[index];
        const auto title = track.name.empty() ? "Track " + juce::String (static_cast<int> (index) + 1)
                                              : juce::String::fromUTF8 (track.name.c_str());
        name.setText (title, juce::dontSendNotification);
        name.setColour (juce::Label::textColourId, ! model::isAudible (project, track) ? theme::textDisabled
                                                 : isActive                            ? theme::textPrimary
                                                                                       : theme::textSecondary);
        volume.setValue (track.volumeDb, juce::dontSendNotification);
        pan.setValue (track.pan, juce::dontSendNotification);
        mute.setToggleState (track.muted, juce::dontSendNotification);
        mute.setTooltip (track.muted ? "Unmute" : "Mute");
        solo.setToggleState (track.soloed, juce::dontSendNotification);
        showValue();
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        if (active)
        {
            g.setColour (theme::control);
            g.fillRoundedRectangle (getLocalBounds().toFloat().reduced (2.0f, 0.0f), theme::controlRadius);
        }
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced (4, 4);
        name.setBounds (area.removeFromTop (18));
        auto buttons = area.removeFromBottom (26).withSizeKeepingCentre (52, 26);
        mute.setBounds (buttons.removeFromLeft (26));
        solo.setBounds (buttons);
        pan.setBounds (area.removeFromBottom (22).reduced (2, 0));
        value.setBounds (area.removeFromBottom (16));
        volume.setBounds (area);
    }

    void mouseDown (const juce::MouseEvent&) override { owner.onSelect (index); }

private:
    void showValue()
    {
        const auto db = volume.getValue();
        value.setText (db <= model::minVolumeDb ? text ("-∞ dB") : juce::String (db, 1) + " dB", juce::dontSendNotification);
    }

    MixerPanel& owner;
    std::size_t index = 0;
    bool active = false;
    juce::Label name, value;
    juce::Slider volume { juce::Slider::LinearVertical, juce::Slider::NoTextBox };
    juce::Slider pan { juce::Slider::LinearHorizontal, juce::Slider::NoTextBox };
    MuteButton mute;
    SoloButton solo;
};

MixerPanel::MixerPanel()
{
    viewport.setViewedComponent (&content, false);
    viewport.setScrollBarsShown (false, true);
    viewport.setScrollBarThickness (6);
    viewport.getHorizontalScrollBar().setColour (juce::ScrollBar::thumbColourId, theme::controlPressed);
    addAndMakeVisible (viewport);
}

MixerPanel::~MixerPanel() = default;

void MixerPanel::refresh (const model::Project& project, std::size_t activeIndex)
{
    while (strips.size() < project.tracks.size())
    {
        strips.push_back (std::make_unique<Strip> (*this));
        content.addAndMakeVisible (*strips.back());
    }
    while (strips.size() > project.tracks.size())
        strips.pop_back();

    for (std::size_t i = 0; i < strips.size(); ++i)
        strips[i]->update (i, project, i == activeIndex);

    resized();

    // Another track: its strip comes into view.
    if (activeIndex != active && activeIndex < strips.size())
    {
        active = activeIndex;
        const auto left = strips[active]->getX(), right = strips[active]->getRight();
        const auto start = viewport.getViewPositionX(), shown = viewport.getViewWidth();
        if (left < start || right > start + shown)
            viewport.setViewPosition (left < start ? left : right - shown, 0);
    }
}

int MixerPanel::getIdealWidth() const
{
    return 2 * padding + static_cast<int> (strips.size()) * stripWidth;
}

void MixerPanel::paint (juce::Graphics& g)
{
    g.setColour (theme::panel);
    g.fillRoundedRectangle (getLocalBounds().toFloat(), theme::cornerRadius);
    g.setColour (theme::panelOutline);
    g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.5f), theme::cornerRadius, 1.0f);
}

void MixerPanel::resized()
{
    viewport.setBounds (getLocalBounds().reduced (padding));
    content.setSize (static_cast<int> (strips.size()) * stripWidth, viewport.getHeight() - 8);   // 8: scroll bar
    for (std::size_t i = 0; i < strips.size(); ++i)
        strips[i]->setBounds (static_cast<int> (i) * stripWidth, 0, stripWidth, content.getHeight());
}

} // namespace chimedes::ui
