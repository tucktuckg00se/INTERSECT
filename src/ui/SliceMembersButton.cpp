#include "SliceMembersButton.h"
#include "FlatCell.h"
#include "GroupCallouts.h"
#include "GroupUi.h"
#include "IntersectLookAndFeel.h"

namespace
{
constexpr int kPadX = 7;
constexpr int kLabelW = 41;
constexpr int kBadge = 11;
constexpr int kMaxBadges = 7;
constexpr int kSuffixW = 50;
}

SliceMembersButton::SliceMembersButton (IntersectProcessor& p) : processor (p)
{
    setRepaintsOnMouseActivity (true);
    setTooltip ("Which members this slice plays. Click to mute members in this slice only.");
}

bool SliceMembersButton::setSlice (int newSliceIdx)
{
    const auto& ui = processor.getUiSliceSnapshot();
    badges.clear();
    hiddenCount = 0;
    sliceIdx = newSliceIdx;
    if (sliceIdx < 0 || sliceIdx >= ui.numSlices)
        return false;

    const auto& slice = ui.slices[(size_t) sliceIdx];
    const auto* group = ui.sampleGroups.groupAnchoredBy (slice.sampleId);
    if (group == nullptr)
        return false;

    own = GroupUi::sliceHasOwnMembers (slice);
    const uint32_t played = GroupUi::membersPlayed (*group, slice);
    for (int m = 0; m < group->numMembers; ++m)
    {
        if ((played & (1u << m)) == 0)
            continue;
        if ((int) badges.size() < kMaxBadges)
            badges.push_back ({ m, GroupUi::memberNumber (m) });
        else
            ++hiddenCount;
    }
    repaint();
    return true;
}

int SliceMembersButton::getPreferredWidth() const
{
    return 2 * kPadX + kLabelW + (int) juce::jmax ((size_t) 1, badges.size()) * (kBadge + 2) + kSuffixW + (hiddenCount > 0 ? 18 : 0);
}

void SliceMembersButton::paint (juce::Graphics& g)
{
    // A flat cell with a line on each side, tinted while the slice has its own members.
    const bool hovered = isMouseOver();
    const auto textColour = [hovered] (juce::Colour colour) { return hovered ? FlatCell::hoverTextColour (colour) : colour; };
    const auto ownColour = getTheme().accent;
    auto area = getLocalBounds();
    if (own && ! hovered)
        g.fillAll (ownColour.withAlpha (0.18f));
    FlatCell::paintBackground (g, area, { false, hovered });
    FlatCell::paintDivider (g, 0, 0, getHeight());
    FlatCell::paintDivider (g, getWidth() - FlatCell::kDivider, 0, getHeight());

    area.reduce (kPadX, 0);
    g.setColour (textColour (own ? ownColour : getTheme().text0));
    g.setFont (IntersectLookAndFeel::makeFont (7.5f, true));   // like NOTE beside it
    g.drawText ("MEMBERS", area.removeFromLeft (kLabelW), juce::Justification::centredLeft, false);

    for (const auto& badge : badges)
        GroupUi::paintBadge (g, area.removeFromLeft (kBadge + 2).withSizeKeepingCentre (kBadge, kBadge).toFloat(), badge.first);
    g.setColour (textColour (own ? ownColour : getTheme().text1));
    g.setFont (IntersectLookAndFeel::makeFont (7.8f, true));
    if (hiddenCount > 0)
        g.drawText ("+" + juce::String (hiddenCount), area.removeFromLeft (18), juce::Justification::centredLeft, false);
    g.drawText (juce::String (own ? "own" : "group mix") + juce::String (juce::CharPointer_UTF8 (" \xe2\x96\xbe")),
                area.withTrimmedLeft (3), juce::Justification::centredLeft, false);
}

void SliceMembersButton::mouseDown (const juce::MouseEvent&)
{
    if (sliceIdx >= 0)
        GroupCallouts::showSliceMembers (*this, getLocalBounds(), processor, sliceIdx);
}
