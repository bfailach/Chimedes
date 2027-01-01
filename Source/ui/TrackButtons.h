#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include "ui/Theme.h"

namespace chimedes::ui
{

// Speaker: with waves when the track sounds; crossed out when it is muted (toggle
// state on).
class MuteButton : public juce::Button
{
public:
    MuteButton() : juce::Button ("Mute")
    {
        setClickingTogglesState (false);
    }

    void paintButton (juce::Graphics& g, bool isMouseOver, bool isDown) override
    {
        const auto bounds = getLocalBounds().toFloat();
        if (isMouseOver || isDown)
        {
            g.setColour (isDown ? theme::controlPressed : theme::controlHover);
            g.fillRoundedRectangle (bounds.reduced (2.0f), theme::controlRadius);
        }

        const bool muted = getToggleState();
        const auto box = juce::Rectangle<float> (16.0f, 16.0f).withCentre (bounds.getCentre());
        const auto x = box.getX();
        const auto y = box.getY();

        juce::Path speaker;
        speaker.startNewSubPath (x + 1.5f, y + 6.0f);
        speaker.lineTo (x + 4.5f, y + 6.0f);
        speaker.lineTo (x + 8.5f, y + 2.5f);
        speaker.lineTo (x + 8.5f, y + 13.5f);
        speaker.lineTo (x + 4.5f, y + 10.0f);
        speaker.lineTo (x + 1.5f, y + 10.0f);
        speaker.closeSubPath();

        juce::Path extra;
        if (muted)
        {
            extra.startNewSubPath (x + 11.0f, y + 5.5f);
            extra.lineTo (x + 15.5f, y + 10.5f);
            extra.startNewSubPath (x + 15.5f, y + 5.5f);
            extra.lineTo (x + 11.0f, y + 10.5f);
        }
        else
        {
            extra.addCentredArc (x + 9.0f, y + 8.0f, 3.5f, 3.5f, 0.0f, 0.6f, 2.55f, true);
            extra.addCentredArc (x + 9.0f, y + 8.0f, 6.5f, 6.5f, 0.0f, 0.6f, 2.55f, true);
        }

        const juce::PathStrokeType stroke (1.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
        g.setColour (muted ? theme::textDisabled : theme::textSecondary);
        g.strokePath (speaker, stroke);
        g.strokePath (extra, stroke);
    }
};

// Solo: an S, filled with starlight white while it is on (toggle state on).
class SoloButton : public juce::Button
{
public:
    SoloButton() : juce::Button ("Solo")
    {
        setClickingTogglesState (false);
    }

    void paintButton (juce::Graphics& g, bool isMouseOver, bool isDown) override
    {
        const auto bounds = getLocalBounds().toFloat();
        const bool on = getToggleState();
        const auto box = juce::Rectangle<float> (20.0f, 20.0f).withCentre (bounds.getCentre());

        if (on || isMouseOver || isDown)
        {
            g.setColour (on ? theme::accent : isDown ? theme::controlPressed : theme::controlHover);
            g.fillRoundedRectangle (box, 5.0f);
        }

        g.setColour (on ? theme::panel : theme::textSecondary);
        g.setFont (theme::sans (12.5f).boldened());
        g.drawText ("S", box, juce::Justification::centred);
    }
};

} // namespace chimedes::ui
