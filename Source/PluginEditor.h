// Onirique Punch — editor
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "License/LicenseOverlay.h"
#include "PluginProcessor.h"
#include "ui/OniriqueBar.h"
#include "ui/OniriqueFacade.h"
#include "ui/Theme.h"

namespace onirique
{

/** The transient shaper's window: the bands along the spectrum, what the chosen one does to the sound (its gain, and
    its level below), its two dials and its shape at the foot, the levels and the output on the right. Drawn in points
    on a 1160-point front and zoomed as one with the window. */
class PunchEditor final : public AudioProcessorEditor,
                          private Timer
{
public:
    explicit PunchEditor (PunchProcessor&);
    ~PunchEditor() override;

    void paint (Graphics&) override;
    void resized() override;

    static constexpr int kUnits = 1160, kBarHeight = 52, kTotalHeight = 720;

    PunchProcessor& processor;

    /** The band whose controls are shown, within the bands in use. */
    int selected() const;
    void select (int band);

    /** What the meters show, in dB: in L/R, out L/R, and their held peaks. */
    float level[4] { -100, -100, -100, -100 }, held[4] { -100, -100, -100, -100 };

private:
    void timerCallback() override;

    struct Front final : Component
    {
        std::function<void (Graphics&)> onPaint;
        void paint (Graphics& g) override { onPaint (g); }
    };

    theme::OniriqueLookAndFeel look;
    Front front;
    nuit::Bar bar;
    std::unique_ptr<Component> top, strip, graph, foot, side;
    std::vector<float> seenValues;
    int seenSelected = -1, themeSeen = -1;
    int heldFor[4] {};

    TooltipWindow tooltips { this, 1500 };
    std::unique_ptr<license::Overlay> licenseOverlay;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PunchEditor)
};

} // namespace onirique
