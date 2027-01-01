#include "TrackList.h"

#include "model/Instruments.h"
#include "ui/Text.h"
#include "ui/Theme.h"
#include "ui/TrackButtons.h"

namespace chimedes::ui
{

// One row: track name, instrument, solo and mute buttons.
class TrackList::Row : public juce::Component
{
public:
    explicit Row (TrackList& ownerToUse) : owner (ownerToUse)
    {
        name.setInterceptsMouseClicks (false, false);
        name.setFont (theme::sans (13.0f));
        name.setColour (juce::Label::textColourId, theme::textPrimary);
        name.setColour (juce::Label::textWhenEditingColourId, theme::textPrimary);
        name.setColour (juce::Label::backgroundWhenEditingColourId, theme::control);
        name.setColour (juce::Label::outlineWhenEditingColourId, theme::focus);
        name.onTextChange = [this]
        {
            if (owner.onRename)
                owner.onRename (index, name.getText().trim());
        };

        detail.setInterceptsMouseClicks (false, false);
        detail.setFont (theme::sans (11.0f));
        detail.setColour (juce::Label::textColourId, theme::textSecondary);
        detail.setJustificationType (juce::Justification::centredRight);

        mute.onClick = [this]
        {
            if (owner.onToggleMute)
                owner.onToggleMute (index);
        };

        solo.onClick = [this]
        {
            if (owner.onToggleSolo)
                owner.onToggleSolo (index);
        };
        solo.setTooltip ("Solo: only the soloed tracks play");

        addAndMakeVisible (name);
        addAndMakeVisible (detail);
        addAndMakeVisible (solo);
        addAndMakeVisible (mute);
    }

    void update (std::size_t newIndex, const model::Track& track, const juce::String& instrumentName, bool isActive, bool isAudible)
    {
        index = newIndex;
        active = isActive;

        const auto title = track.name.empty() ? "Track " + juce::String (static_cast<int> (index) + 1)
                                              : juce::String::fromUTF8 (track.name.c_str());
        name.setText (title, juce::dontSendNotification);
        name.setColour (juce::Label::textColourId, ! isAudible ? theme::textDisabled
                                                   : isActive  ? theme::textPrimary
                                                               : theme::textSecondary);

        // The track's instrument, so tracks can be told apart at a glance.
        detail.setText (instrumentName, juce::dontSendNotification);

        solo.setToggleState (track.soloed, juce::dontSendNotification);
        mute.setToggleState (track.muted, juce::dontSendNotification);
        mute.setTooltip (track.muted ? "Unmute" : "Mute");
        repaint();
    }

    void startRename() { name.showEditor(); }

    void paint (juce::Graphics& g) override
    {
        if (active || isMouseOver())
        {
            g.setColour (active ? theme::control : theme::control.withAlpha (0.5f));
            g.fillRoundedRectangle (getLocalBounds().toFloat(), theme::controlRadius);
        }

        // Starlight-white dot on the active track.
        if (active)
        {
            g.setColour (theme::accent);
            g.fillEllipse (juce::Rectangle<float> (5.0f, 5.0f).withCentre ({ 10.0f, getHeight() * 0.5f }));
        }
    }

    void resized() override
    {
        auto area = getLocalBounds().withTrimmedLeft (18);
        mute.setBounds (area.removeFromRight (28));
        solo.setBounds (area.removeFromRight (24));
        detail.setBounds (area.removeFromRight (76));
        name.setBounds (area);
    }

    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override  { repaint(); }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu())
            owner.showRowMenu (index);
        else if (owner.onSelect)
            owner.onSelect (index);
    }

    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        if (! e.mods.isPopupMenu())
            startRename();
    }

private:
    TrackList& owner;
    std::size_t index = 0;
    bool active = false;
    juce::Label name, detail;
    SoloButton solo;
    MuteButton mute;
};

TrackList::TrackList()
{
    header.setText ("Tracks", juce::dontSendNotification);
    header.setFont (theme::sans (13.0f));
    header.setColour (juce::Label::textColourId, theme::textSecondary);
    addAndMakeVisible (header);

    addButton.onClick = [this]
    {
        if (onAdd)
            onAdd();
    };
    addAndMakeVisible (addButton);
}

TrackList::~TrackList() = default;

void TrackList::refresh (const model::Project& project, std::size_t activeIndex)
{
    active = activeIndex;

    while (rows.size() < project.tracks.size())
    {
        rows.push_back (std::make_unique<Row> (*this));
        addAndMakeVisible (*rows.back());
    }
    while (rows.size() > project.tracks.size())
        rows.pop_back();

    for (std::size_t i = 0; i < rows.size(); ++i)
        rows[i]->update (i, project.tracks[i],
                         juce::String::fromUTF8 (model::instrumentDisplayName (project, project.tracks[i].instrument).c_str()),
                         i == activeIndex, model::isAudible (project, project.tracks[i]));

    addButton.setEnabled (project.tracks.size() < maxTracks);
    addButton.setTooltip (project.tracks.size() < maxTracks ? "New track"
                                                            : "16 tracks max");
    resized();
}

int TrackList::getIdealHeight() const
{
    return padding + headerHeight + static_cast<int> (rows.size()) * rowHeight + padding;
}

void TrackList::paint (juce::Graphics& g)
{
    g.setColour (theme::panel);
    g.fillRoundedRectangle (getLocalBounds().toFloat(), theme::cornerRadius);
    g.setColour (theme::panelOutline);
    g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.5f), theme::cornerRadius, 1.0f);
}

void TrackList::resized()
{
    auto area = getLocalBounds().reduced (padding);
    auto top = area.removeFromTop (headerHeight);
    addButton.setBounds (top.removeFromRight (34).withSizeKeepingCentre (34, 30));
    header.setBounds (top.withTrimmedLeft (4));

    for (auto& row : rows)
        row->setBounds (area.removeFromTop (rowHeight));
}

void TrackList::showRowMenu (std::size_t index)
{
    enum { rename = 1, duplicate, remove };

    juce::PopupMenu menu;
    menu.addItem (rename, "Rename");
    menu.addItem (duplicate, "Duplicate", rows.size() < maxTracks);
    menu.addItem (remove, "Delete", rows.size() > 1);

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (rows[index].get()),
                        [safe = juce::Component::SafePointer<TrackList> (this), index] (int result)
    {
        if (safe == nullptr || index >= safe->rows.size())
            return;

        if (result == rename)
            safe->rows[index]->startRename();
        else if (result == duplicate && safe->onDuplicate)
            safe->onDuplicate (index);
        else if (result == remove && safe->onDelete)
            safe->onDelete (index);
    });
}

} // namespace chimedes::ui
