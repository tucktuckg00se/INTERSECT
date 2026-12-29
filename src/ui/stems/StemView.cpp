#include "StemView.h"
#include "../CalloutMenu.h"
#include "../IntersectLookAndFeel.h"
#include "../FullViewBar.h"
#include "../../PluginProcessor.h"
#include <algorithm>
#include <cmath>
#include <utility>

namespace
{
constexpr int kModelsW = 210;
constexpr int kSectionLabelH = 18;
constexpr int kModelRowH = 34;
constexpr int kDetailH = 142;
constexpr int kActionRowH = 21;       // 20 px of cells and the line above them
constexpr int kBottomBarH = FullViewBar::kHeight;   // shared with FILES and SET
constexpr int kCellH = 20;            // one stem
constexpr int kMinNameW = 60;
constexpr int kTickW = 24;            // a stem's tick box, in front of its name
constexpr int kGroupHeaderH = 18;
constexpr int kPadX = 10;
constexpr int kStartHintW = 226;      // fits the longest reason next to a disabled START

juce::String separatorDot()
{
    return juce::String (juce::CharPointer_UTF8 ("  \xc2\xb7  "));
}

float measureTextWidth (const juce::Font& font, const juce::String& text)
{
    juce::GlyphArrangement glyphs;
    glyphs.addLineOfText (font, text, 0.0f, 0.0f);
    return glyphs.getBoundingBox (0, -1, true).getWidth();
}

juce::String formatBytes (juce::int64 bytes)
{
    if (bytes <= 0)
        return {};
    if (bytes >= 1000 * 1000 * 1000)
        return juce::String ((double) bytes / 1.0e9, 1) + " GB";
    return juce::String (juce::roundToInt ((double) bytes / 1.0e6)) + " MB";
}

// "~11 min per 3-min song": a song-length figure reads better than a real-time factor.
juce::String formatCpuTime (float realtimeFactor)
{
    const float minutes = 3.0f * realtimeFactor;
    if (minutes < 1.0f)
        return "under 1 min per 3-min song";
    return "~" + juce::String ((int) std::ceil (minutes)) + " min per 3-min song";
}

juce::String formatGpuAdvice (const StemModelCatalogEntry& entry)
{
   #if JUCE_MAC
    // A model with a native Core ML version runs whole on the GPU. ONNX Runtime's CoreML provider splits the
    // others into hundreds of small CoreML/CPU pieces, so on a Mac they finish sooner on the CPU. Only a
    // hint: DEVICE stays the user's choice.
    return entry.coreml.isValid() ? "native Core ML" : "CPU is faster on a Mac";
   #else
    switch (entry.requirements.gpu)
    {
        case StemGpuAdvice::notNeeded:   return "not needed";
        case StemGpuAdvice::optional:    return "optional, faster";
        case StemGpuAdvice::recommended: return "recommended";
        case StemGpuAdvice::unknown:     break;
    }
    return {};
   #endif
}

int getSystemRamGb()
{
    static const int ramGb = juce::roundToInt (juce::SystemStats::getMemorySizeInMegabytes() / 1024.0);
    return ramGb;
}

juce::String deviceDisplayValue (StemComputeDevice device)
{
    if (device != StemComputeDevice::gpu)
        return stemComputeDeviceToString (device);

    const auto providerName = getAvailableGpuProviderName();
    return providerName.isNotEmpty() ? "GPU (" + providerName + ")" : "GPU";
}

bool isStemJobActive (StemJobState state)
{
    return state == StemJobState::preparing || state == StemJobState::separating
        || state == StemJobState::writing || state == StemJobState::importing;
}

} // namespace

// ── Model list ──────────────────────────────────────────────────────────

class StemView::ModelList : public juce::Component
{
public:
    explicit ModelList (StemView& o) : owner (o) {}

    void updateSize (int width)
    {
        setSize (width, juce::jmax (1, (int) owner.catalog.size() * kModelRowH));
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        const auto downloadProgress = owner.processor.getUiSliceSnapshot().stemDownloadProgress;

        for (int i = 0; i < (int) owner.catalog.size(); ++i)
        {
            const auto& entry = owner.catalog[(size_t) i];
            const auto row = juce::Rectangle<int> (0, i * kModelRowH, getWidth(), kModelRowH);
            const bool selected = i == owner.selectedModelIndex;
            FlatCell::paintRow (g, row, selected, i == hoveredIndex);

            auto content = row.reduced (12, 5);
            const bool installed = owner.isInstalled (entry.id);
            const bool update = owner.hasUpdate (entry.id);

            juce::String subtitle;
            subtitle << entry.getNumOutputs() << (entry.getNumOutputs() == 1 ? " stem" : " stems");
            if (owner.isDownloading (entry.id))
                subtitle << separatorDot() << "Downloading " << juce::roundToInt (downloadProgress * 100.0f) << "%";
            else if (update)
                subtitle << separatorDot() << "Update available";
            else if (installed)
                subtitle << separatorDot() << "Installed";
            else if (const auto size = formatBytes (entry.downloadBytes); size.isNotEmpty())
                subtitle << separatorDot() << size;
            else
                subtitle << separatorDot() << "Not installed";

            g.setColour (selected ? getTheme().text2 : getTheme().text2.withAlpha (installed ? 0.82f : 0.6f));
            g.setFont (IntersectLookAndFeel::makeFont (9.5f, selected));
            g.drawText (entry.menuLabel, content.removeFromTop (13), juce::Justification::centredLeft, true);

            g.setColour (update ? getTheme().accent : installed ? getTheme().accent.withAlpha (0.8f) : getTheme().text0);
            g.setFont (IntersectLookAndFeel::makeFont (8.0f));
            g.drawText (subtitle, content, juce::Justification::centredLeft, true);
        }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (const int index = indexAt (e.getPosition()); index >= 0)
            owner.selectModel (index);
    }

    void mouseMove (const juce::MouseEvent& e) override { setHoveredIndex (indexAt (e.getPosition())); }
    void mouseExit (const juce::MouseEvent&) override   { setHoveredIndex (-1); }

private:
    int indexAt (juce::Point<int> position) const
    {
        const int index = position.y / kModelRowH;
        return getLocalBounds().contains (position) && index < (int) owner.catalog.size() ? index : -1;
    }

    void setHoveredIndex (int index)
    {
        if (std::exchange (hoveredIndex, index) != index)
            repaint();
    }

    StemView& owner;
    int hoveredIndex = -1;
};

// ── Grouped stem checklist ──────────────────────────────────────────────
// A heading per group, then its stems in a grid of cells. The columns line up across groups.

class StemView::StemChecklist : public juce::Component
{
public:
    explicit StemChecklist (StemView& o) : owner (o) {}

    void setFilter (const juce::String& text)
    {
        filter = text.trim();
        rebuild();
    }

    void rebuild()
    {
        groups.clear();
        longestName = kMinNameW;
        longestGroup = 1;
        if (const auto* entry = owner.getSelectedModel())
        {
            const auto font = IntersectLookAndFeel::makeFont (9.0f, true);
            std::map<juce::String, int> groupSizes;
            for (int i = 0; i < entry->getNumOutputs(); ++i)
            {
                // The columns come from every stem, so the grid keeps its shape while searching.
                const auto& output = entry->outputs[(size_t) i];
                longestName = juce::jmax (longestName, juce::roundToInt (measureTextWidth (font, output.label)));
                longestGroup = juce::jmax (longestGroup, ++groupSizes[output.group]);
                if (! matchesFilter (output))
                    continue;

                const auto groupName = output.group.isNotEmpty() ? output.group : juce::String ("Stems");
                auto group = std::find_if (groups.begin(), groups.end(),
                                           [&groupName] (const Group& g) { return g.name == groupName; });
                if (group == groups.end())
                {
                    groups.push_back ({ groupName, {}, {}, {}, {}, {} });
                    group = std::prev (groups.end());
                }
                group->items.push_back ({ i, {} });
            }

            // The manifest's group order first, then the rest in output order.
            const auto rank = [entry] (const Group& g)
            {
                const int index = entry->groupOrder.indexOf (g.name);
                return index >= 0 ? index : entry->groupOrder.size();
            };
            std::stable_sort (groups.begin(), groups.end(),
                              [&rank] (const Group& a, const Group& b) { return rank (a) < rank (b); });
        }

        layout (getWidth());
    }

    /** Visible output indices (those matching the search). */
    std::vector<int> getVisibleOutputs() const
    {
        std::vector<int> visible;
        for (const auto& group : groups)
            for (const auto& item : group.items)
                visible.push_back (item.outputIndex);
        return visible;
    }

    void layout (int width)
    {
        // As many columns as fit the longest name, but no more than the longest group fills.
        const int columns = juce::jlimit (1, longestGroup, width / (kTickW + juce::jmin (longestName, 130) + 10));

        int y = 0;
        for (auto& group : groups)
        {
            group.header = { kPadX, y, width - kPadX, kGroupHeaderH };
            const int headingW = juce::roundToInt (measureTextWidth (IntersectLookAndFeel::makeFont (8.0f, true),
                                                                     group.name.toUpperCase()));
            group.allHit = { kPadX + headingW + 10, y, 26, kGroupHeaderH };
            group.noneHit = { group.allHit.getRight() + FlatCell::kDivider, y, 34, kGroupHeaderH };
            y += kGroupHeaderH;

            // Neighbours overlap by the line they share; the outer lines fall outside, so the grid is flush.
            const int rows = ((int) group.items.size() + columns - 1) / columns;
            group.grid = { -FlatCell::kDivider, y, width + 2 * FlatCell::kDivider, rows * (kCellH + FlatCell::kDivider) + FlatCell::kDivider };
            const int span = group.grid.getWidth() - FlatCell::kDivider;
            for (int i = 0; i < (int) group.items.size(); ++i)
            {
                const int column = i % columns;
                const int left = group.grid.getX() + span * column / columns;
                const int right = group.grid.getX() + span * (column + 1) / columns;
                group.items[(size_t) i].bounds = { left, y + (i / columns) * (kCellH + FlatCell::kDivider),
                                                   right - left + FlatCell::kDivider, kCellH + 2 * FlatCell::kDivider };
            }
            y = group.grid.getBottom() + 4;
        }

        hovered = {};
        setSize (width, juce::jmax (1, y));
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        const auto* entry = owner.getSelectedModel();
        if (entry == nullptr)
            return;

        if (groups.empty())
        {
            g.setColour (getTheme().text0);
            g.setFont (IntersectLookAndFeel::makeFont (9.5f));
            g.drawText ("No stems match \"" + filter + "\"", getLocalBounds().withHeight (30).reduced (kPadX, 0),
                        juce::Justification::centredLeft, true);
            return;
        }

        const auto& chosen = owner.selectionForSelectedModel();
        for (const auto& group : groups)
        {
            FullViewBar::paintHeading (g, group.name, group.header);
            g.setFont (IntersectLookAndFeel::makeFont (8.0f));
            for (const auto& [area, text] : { std::pair (group.allHit, "all"), std::pair (group.noneHit, "none") })
            {
                const FlatCell::State state { false, area == hovered };
                FlatCell::paintBackground (g, area, state);
                g.setColour (state.hovered ? FlatCell::textColour (state) : getTheme().text1);
                g.drawText (text, area, juce::Justification::centred);
            }
            g.setColour (getTheme().surface4);
            for (const int x : { group.allHit.getX() - FlatCell::kDivider, group.allHit.getRight(), group.noneHit.getRight() })
                g.fillRect (x, group.header.getY(), FlatCell::kDivider, group.header.getHeight());

            // Dark lines inside, so they also show between two ticked stems.
            FlatCell::paintBox (g, group.grid);
            g.setColour (getTheme().surface3);
            for (const auto& item : group.items)
                g.drawRect (item.bounds, FlatCell::kDivider);
            g.setColour (getTheme().surface4);
            g.drawRect (group.grid, FlatCell::kDivider);
            for (const auto& item : group.items)
            {
                const auto& output = entry->outputs[(size_t) item.outputIndex];
                const FlatCell::State state { chosen.count (output.name) > 0, item.bounds == hovered };
                FlatCell::paintBackground (g, item.bounds.reduced (FlatCell::kDivider), state);

                auto content = item.bounds.reduced (FlatCell::kDivider);
                FlatCell::paintTickBox (g, content.removeFromLeft (kTickW).withSizeKeepingCentre (11, 11), state.on, state.hovered);
                g.setFont (IntersectLookAndFeel::makeFont (9.0f, state.on));
                g.setColour (state.on        ? getTheme().text2
                             : state.hovered ? FlatCell::hoverTextColour (getTheme().text2)
                                             : getTheme().text1);
                g.drawText (output.label, content.withTrimmedRight (4), juce::Justification::centredLeft, true);
            }
        }
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        const auto pos = e.getPosition();
        juce::Rectangle<int> under;
        for (const auto& group : groups)
        {
            for (const auto& area : { group.allHit, group.noneHit })
                if (area.contains (pos))
                    under = area;
            for (const auto& item : group.items)
                if (item.bounds.contains (pos))
                    under = item.bounds;
        }
        if (std::exchange (hovered, under) != under)
            repaint();
    }

    void mouseExit (const juce::MouseEvent&) override
    {
        hovered = {};
        repaint();
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        const auto* entry = owner.getSelectedModel();
        if (entry == nullptr)
            return;

        auto& chosen = owner.selectionForSelectedModel();
        const auto pos = e.getPosition();
        for (const auto& group : groups)
        {
            const bool all = group.allHit.contains (pos);
            if (all || group.noneHit.contains (pos))
            {
                for (const auto& item : group.items)
                {
                    const auto& name = entry->outputs[(size_t) item.outputIndex].name;
                    if (all)
                        chosen.insert (name);
                    else
                        chosen.erase (name);
                }
                owner.selectionChanged();
                return;
            }

            for (const auto& item : group.items)
            {
                if (! item.bounds.contains (pos))
                    continue;

                const auto& name = entry->outputs[(size_t) item.outputIndex].name;
                if (chosen.count (name) > 0)
                    chosen.erase (name);
                else
                    chosen.insert (name);
                owner.selectionChanged();
                return;
            }
        }
    }

private:
    struct Item
    {
        int outputIndex = 0;
        juce::Rectangle<int> bounds;
    };

    struct Group
    {
        juce::String name;
        juce::Rectangle<int> header, allHit, noneHit, grid;
        std::vector<Item> items;
    };

    bool matchesFilter (const StemOutputDesc& output) const
    {
        return filter.isEmpty()
            || output.label.containsIgnoreCase (filter)
            || output.name.containsIgnoreCase (filter)
            || output.group.containsIgnoreCase (filter);
    }

    StemView& owner;
    juce::String filter;
    std::vector<Group> groups;
    int longestName = kMinNameW;   // over all of the model's stems, not only those the search shows
    int longestGroup = 1;
    juce::Rectangle<int> hovered;   // the stem, "all" or "none" under the mouse
};

// ── StemView ────────────────────────────────────────────────────────────

StemView::StemView (IntersectProcessor& p)
    : processor (p)
{
    setWantsKeyboardFocus (true);

    modelList = std::make_unique<ModelList> (*this);
    checklist = std::make_unique<StemChecklist> (*this);

    modelViewport.setViewedComponent (modelList.get(), false);
    modelViewport.setScrollBarsShown (true, false);
    modelViewport.setScrollBarThickness (6);
    addAndMakeVisible (modelViewport);

    stemViewport.setViewedComponent (checklist.get(), false);
    stemViewport.setScrollBarsShown (true, false);
    stemViewport.setScrollBarThickness (6);
    addAndMakeVisible (stemViewport);

    searchEditor.setJustification (juce::Justification::centredLeft);
    searchEditor.setIndents (6, 0);
    searchEditor.setMultiLine (false);
    searchEditor.setReturnKeyStartsNewLine (false);
    searchEditor.setScrollbarsShown (false);
    searchEditor.setFont (IntersectLookAndFeel::makeFont (9.0f));
    searchEditor.onTextChange = [this] { checklist->setFilter (searchEditor.getText()); };
    searchEditor.onEscapeKey = [this]
    {
        // Only clears text; the editor itself stays alive (see CLAUDE.md TextEditor lifecycle).
        if (searchEditor.getText().isNotEmpty())
            searchEditor.clear();
        else
            grabKeyboardFocus();
        checklist->setFilter ({});
    };
    addAndMakeVisible (searchEditor);

    for (auto* button : { &allButton, &noneButton, &downloadButton, &browseButton, &startButton, &closeButton })
    {
        button->setWantsKeyboardFocus (false);
        addAndMakeVisible (*button);
    }

    FlatCell::style (startButton, FlatCell::Tone::primary);
    allButton.setTooltip ("Select every stem shown");
    noneButton.setTooltip ("Clear the stems shown");
    browseButton.setTooltip ("Choose an output folder");
    closeButton.setTooltip ("Close (Esc)");

    auto setVisibleSelection = [this] (bool select)
    {
        const auto* entry = getSelectedModel();
        if (entry == nullptr)
            return;

        auto& chosen = selectionForSelectedModel();
        for (int index : checklist->getVisibleOutputs())
        {
            const auto& name = entry->outputs[(size_t) index].name;
            if (select)
                chosen.insert (name);
            else
                chosen.erase (name);
        }
        selectionChanged();
    };
    allButton.onClick = [setVisibleSelection] { setVisibleSelection (true); };
    noneButton.onClick = [setVisibleSelection] { setVisibleSelection (false); };

    downloadButton.onClick = [this]
    {
        const auto* entry = getSelectedModel();
        if (entry == nullptr)
            return;

        if (isDownloading (entry->id))
            processor.cancelStemModelDownload();
        else
            processor.startStemModelDownload ({ entry->id });
        updateControls();
    };

    browseButton.onClick = [this] { chooseOutputFolder(); };
    startButton.onClick = [this] { startSeparation(); };
    closeButton.onClick = [this]
    {
        if (onCloseRequested != nullptr)
            onCloseRequested();
    };

    deviceCell.label = "DEVICE";
    modeCell.label = "MODE";
    outputCell.label = "OUTPUT";
    outputCell.value = "Beside sample";

    refreshThemeColours();
}

StemView::~StemView() = default;

void StemView::openForSample (int sampleId)
{
    targetSampleId = sampleId;
    ortSupported = INTERSECT_HAS_ONNX_RUNTIME;
    ortInstalled = ortSupported && processor.getActiveOrtBundleDirectoryName().isNotEmpty();

    device = getAvailableGpuProviderName().isNotEmpty() ? processor.getStemComputeDevice()
                                                        : StemComputeDevice::cpu;
    updateDeviceCell();
    modeCell.value = stemExportModeToString (exportMode);

    reloadCatalog();
    updateControls();
    repaint();
}

void StemView::reloadCatalog()
{
    const auto previousId = getSelectedModel() != nullptr ? getSelectedModel()->id : lastModelId;

    const auto modelFolder = processor.getResolvedStemModelFolder();
    catalog = getEffectiveStemModelCatalog (modelFolder);
    installedModels = scanInstalledStemModels (modelFolder);
    updateModels = scanStemModelUpdates (modelFolder);

    // Keep the previous choice; otherwise prefer an installed model.
    int index = -1;
    for (int i = 0; i < (int) catalog.size() && index < 0; ++i)
        if (catalog[(size_t) i].id == previousId)
            index = i;
    for (int i = 0; i < (int) catalog.size() && index < 0; ++i)
        if (isInstalled (catalog[(size_t) i].id))
            index = i;
    if (index < 0 && ! catalog.empty())
        index = 0;

    selectedModelIndex = -1;   // force selectModel to rebuild
    modelList->updateSize (modelViewport.getMaximumVisibleWidth());
    selectModel (index);
}

void StemView::selectModel (int index)
{
    if (index == selectedModelIndex)
        return;

    selectedModelIndex = index;
    if (const auto* entry = getSelectedModel())
        lastModelId = entry->id;

    checklist->rebuild();
    stemViewport.setViewPosition (0, 0);
    updateControls();
    modelList->repaint();
    repaint();
}

const StemModelCatalogEntry* StemView::getSelectedModel() const
{
    return selectedModelIndex >= 0 && selectedModelIndex < (int) catalog.size()
               ? &catalog[(size_t) selectedModelIndex]
               : nullptr;
}

bool StemView::isInstalled (const StemModelId& modelId) const
{
    return std::find (installedModels.begin(), installedModels.end(), modelId) != installedModels.end();
}

bool StemView::hasUpdate (const StemModelId& modelId) const
{
    return std::find (updateModels.begin(), updateModels.end(), modelId) != updateModels.end();
}

bool StemView::isDownloading (const StemModelId& modelId) const
{
    return processor.getUiSliceSnapshot().stemDownloadState == StemModelDownloadState::downloading
        && processor.getStemModelDownloadJob().getCurrentModelId() == modelId;
}

std::set<juce::String>& StemView::selectionForSelectedModel()
{
    static std::set<juce::String> none;
    if (const auto* entry = getSelectedModel())
        return selections[entry->id];
    none.clear();
    return none;
}

void StemView::selectionChanged()
{
    checklist->repaint();
    updateControls();
    repaint (headerArea);
}

juce::String StemView::getLastModelId() const
{
    if (const auto* entry = getSelectedModel())
        return entry->id;
    return lastModelId;
}

juce::StringArray StemView::getRememberedSelections() const
{
    juce::StringArray entries;
    for (const auto& [modelId, names] : selections)
    {
        if (names.empty())
            continue;

        juce::StringArray list;
        for (const auto& name : names)
            list.add (name);
        entries.add (modelId + "=" + list.joinIntoString (","));
    }
    return entries;
}

void StemView::setRememberedSelections (const juce::StringArray& entries)
{
    selections.clear();
    for (const auto& entry : entries)
    {
        const auto modelId = normaliseStemModelId (entry.upToFirstOccurrenceOf ("=", false, false));
        if (modelId.isEmpty())
            continue;

        auto& names = selections[modelId];
        for (const auto& name : juce::StringArray::fromTokens (entry.fromFirstOccurrenceOf ("=", false, false), ",", {}))
            if (name.trim().isNotEmpty())
                names.insert (name.trim());
    }
}

juce::String StemView::getTargetSampleName() const
{
    const auto& ui = processor.getUiSliceSnapshot();
    for (int i = 0; i < ui.numSessionSamples; ++i)
        if (ui.sessionSamples[(size_t) i].sampleId == targetSampleId)
            return ui.sessionSamples[(size_t) i].fileName.toString();
    return {};
}

juce::String StemView::getStartBlockReason() const
{
    if (! ortSupported)
        return "Stem separation is not available on this platform";
    if (! ortInstalled)
        return "Download an ONNX Runtime bundle in SET > Stems > ONNX Runtime";

    const auto* entry = getSelectedModel();
    if (entry == nullptr)
        return "No stem models available";
    if (! isInstalled (entry->id))
        return "Download this model to use it";
    if (isStemJobActive (processor.getUiSliceSnapshot().stemJobState))
        return "A separation is already running";

    const auto it = selections.find (entry->id);
    const bool anySelected = it != selections.end()
                          && std::any_of (entry->outputs.begin(), entry->outputs.end(),
                                          [&it] (const StemOutputDesc& o) { return it->second.count (o.name) > 0; });
    if (! anySelected)
        return "Select at least one stem";

    const auto numChosen = (int) std::count_if (entry->outputs.begin(), entry->outputs.end(),
                                                [&it] (const StemOutputDesc& o) { return it->second.count (o.name) > 0; });
    if (exportMode == StemExportMode::group && numChosen > SampleGroup::kMaxMembers)
        return "A group holds up to 16 samples: " + juce::String (numChosen) + " stems are ticked";

    return {};
}

void StemView::updateDeviceCell()
{
    deviceCell.enabled = getAvailableGpuProviderName().isNotEmpty();
    deviceCell.value = deviceDisplayValue (device);
}

void StemView::updateControls()
{
    const auto* entry = getSelectedModel();
    const bool installed = entry != nullptr && isInstalled (entry->id);
    const bool downloadingThis = entry != nullptr && isDownloading (entry->id);
    const bool anyDownload = processor.getUiSliceSnapshot().stemDownloadState == StemModelDownloadState::downloading;

    const bool updateAvailable = entry != nullptr && hasUpdate (entry->id);

    // A newer version of an installed model: an accent UPDATE in place of DOWNLOAD. The earlier version
    // keeps working until the user clicks; the download then replaces it.
    downloadButton.setVisible (entry != nullptr && (! installed || updateAvailable) && entry->downloadUrl.isNotEmpty());
    downloadButton.setButtonText (downloadingThis ? "CANCEL" : updateAvailable ? "UPDATE" : "DOWNLOAD");
    downloadButton.setEnabled (downloadingThis || ! anyDownload);
    const bool showsUpdate = updateAvailable && ! downloadingThis;
    FlatCell::style (downloadButton, showsUpdate ? FlatCell::Tone::primary : FlatCell::Tone::normal);
    downloadButton.setTooltip (showsUpdate ? getStemModelUpdateNote (*entry, processor.getResolvedStemModelFolder())
                                           : juce::String());

    const bool checklistUsable = ortSupported && ortInstalled && entry != nullptr;
    stemViewport.setVisible (checklistUsable);
    for (auto* c : std::initializer_list<juce::Component*> { &searchEditor, &allButton, &noneButton })
        c->setEnabled (checklistUsable);

    startButton.setEnabled (getStartBlockReason().isEmpty());
    startButton.setTooltip (getStartBlockReason());
    repaint();
}

void StemView::startSeparation()
{
    const auto* entry = getSelectedModel();
    if (entry == nullptr || getStartBlockReason().isNotEmpty())
        return;

    const auto& chosen = selections[entry->id];
    StemSelection selection;
    for (int i = 0; i < entry->getNumOutputs(); ++i)
        if (chosen.count (entry->outputs[(size_t) i].name) > 0)
            selection.push_back (i);

    processor.setStemComputeDevice (device);
    if (customOutputFolder.isDirectory())
        processor.startStemSeparation (targetSampleId, entry->id, selection, exportMode, customOutputFolder);
    else
        processor.startStemSeparation (targetSampleId, entry->id, selection, exportMode);

    if (onCloseRequested != nullptr)
        onCloseRequested();
}

void StemView::chooseOutputFolder()
{
    auto initial = customOutputFolder.isDirectory() ? customOutputFolder : juce::File();
    folderChooser = std::make_unique<juce::FileChooser> ("Choose Stem Export Folder", initial, "*");
    folderChooser->launchAsync (
        juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
        [safeThis = juce::Component::SafePointer<StemView> (this)] (const juce::FileChooser& fc)
        {
            if (safeThis == nullptr)
                return;

            const auto folder = fc.getResult();
            if (folder.isDirectory())
            {
                safeThis->customOutputFolder = folder;
                safeThis->outputCell.value = folder.getFileName();
                safeThis->repaint();
            }
        });
}

void StemView::refreshThemeColours()
{
    FullViewBar::colourField (searchEditor);
    searchEditor.setTextToShowWhenEmpty ("Search stems", getTheme().text0.withAlpha (0.7f));

    for (auto* viewport : { &modelViewport, &stemViewport })
        viewport->getVerticalScrollBar().setColour (juce::ScrollBar::thumbColourId, getTheme().accent.withAlpha (0.6f));

    searchEditor.repaint();
    repaint();
}

void StemView::paint (juce::Graphics& g)
{
    g.fillAll (getTheme().surface0);

    FullViewBar::paintColumnLine (g, kModelsW, 0, getHeight() - kBottomBarH);
    FullViewBar::paintBar (g, getLocalBounds().removeFromBottom (kBottomBarH));
    FullViewBar::paintToolbar (g, toolbarArea);
    for (const auto* button : { &allButton, &noneButton, &browseButton, &startButton })
        FlatCell::paintDividersAround (g, button->getBounds());
    FlatCell::paintDivider (g, searchEditor.getX() - FlatCell::kDivider, searchEditor.getY(), searchEditor.getHeight());
    if (downloadButton.isVisible())
        FlatCell::paintStrip (g, downloadButton.getBounds().withTop (downloadButton.getY() - FlatCell::kDivider));

    FullViewBar::paintHeading (g, "Models", { 12, 4, kModelsW - 16, kSectionLabelH });

    // ---- Selected model details ----
    if (const auto* entry = getSelectedModel())
    {
        auto area = detailArea;
        g.setColour (getTheme().text2);
        g.setFont (IntersectLookAndFeel::makeFont (10.0f, true));
        g.drawText (entry->menuLabel, area.removeFromTop (14), juce::Justification::centredLeft, true);

        juce::StringArray facts;
        facts.add (juce::String (entry->getNumOutputs()) + " stems");
        if (entry->license.isNotEmpty())
            facts.add (entry->license);
        if (entry->attribution.isNotEmpty())
            facts.add (entry->attribution);
        g.setColour (getTheme().text1);
        g.setFont (IntersectLookAndFeel::makeFont (8.5f));
        g.drawText (facts.joinIntoString (separatorDot()), area.removeFromTop (13),
                    juce::Justification::centredLeft, true);

        if (entry->notes.isNotEmpty())
        {
            g.setColour (getTheme().text0);
            g.drawFittedText (entry->notes, area.removeFromTop (26), juce::Justification::topLeft, 2, 1.0f);
        }

        // ---- Requirements: label column + value, one line each ----
        const auto& req = entry->requirements;
        area.removeFromTop (4);
        const auto drawRequirement = [&] (const juce::String& label, const juce::String& value, juce::Colour colour)
        {
            if (value.isEmpty())
                return;
            auto line = area.removeFromTop (12);
            g.setColour (getTheme().text0);
            g.setFont (IntersectLookAndFeel::makeFont (7.5f, true));
            g.drawText (label, line.removeFromLeft (28), juce::Justification::centredLeft, false);
            g.setColour (colour);
            g.setFont (IntersectLookAndFeel::makeFont (8.5f));
            g.drawText (value, line, juce::Justification::centredLeft, true);
        };

        if (req.ramGb > 0.0f)
        {
            // Compared against total memory: if the whole machine has less, it won't run well.
            const int systemGb = getSystemRamGb();
            const bool notEnough = systemGb > 0 && (float) systemGb < req.ramGb;
            juce::String value = juce::String ((int) std::ceil (req.ramGb)) + " GB";
            if (systemGb > 0)
                value << separatorDot() << "this computer " << systemGb << " GB";
            drawRequirement ("RAM", value, notEnough ? getTheme().color5 : getTheme().text1);
        }
        if (req.cpuRealtimeFactor > 0.0f)
            drawRequirement ("CPU", formatCpuTime (req.cpuRealtimeFactor), getTheme().text1);
        drawRequirement ("GPU", formatGpuAdvice (*entry), getTheme().text1);

        if (isDownloading (entry->id))
        {
            const auto progress = processor.getUiSliceSnapshot().stemDownloadProgress;
            g.setColour (getTheme().surface3);
            g.fillRect (progressArea);
            g.setColour (getTheme().accent.withAlpha (0.8f));
            g.fillRect (progressArea.withWidth (juce::roundToInt ((float) progressArea.getWidth() * progress)));
        }
    }

    // ---- Stems header ----
    {
        auto area = headerArea;
        juce::String title = "Stems";
        if (const auto sampleName = getTargetSampleName(); sampleName.isNotEmpty())
            title << separatorDot() << sampleName;
        FullViewBar::paintHeading (g, title, area.removeFromLeft (area.getWidth() / 2));

        if (const auto* entry = getSelectedModel(); entry != nullptr && stemViewport.isVisible())
        {
            const auto it = selections.find (entry->id);
            int count = 0;
            if (it != selections.end())
                for (const auto& output : entry->outputs)
                    count += it->second.count (output.name) > 0 ? 1 : 0;

            g.setColour (getTheme().text1);
            g.setFont (IntersectLookAndFeel::makeFont (8.5f));
            g.drawText (juce::String (count) + " / " + juce::String (entry->getNumOutputs()),
                        area.removeFromRight (52), juce::Justification::centredRight, true);
        }
    }

    // ---- Unavailable message ----
    if (! stemViewport.isVisible())
    {
        g.setColour (getTheme().text1);
        g.setFont (IntersectLookAndFeel::makeFont (10.0f));
        g.drawFittedText (getStartBlockReason(), messageArea, juce::Justification::centred, 3);
    }

    // ---- Bottom bar cells: the label, then its value ----
    for (const auto* cell : { &deviceCell, &modeCell, &outputCell })
    {
        const FlatCell::State state { false, cell == hoveredCell && cell->enabled };
        FlatCell::paintBackground (g, cell->bounds, state);
        FlatCell::paintDividersAround (g, cell->bounds);

        auto content = cell->bounds.reduced (8, 0);
        const auto labelFont = IntersectLookAndFeel::makeFont (8.0f, true);
        g.setFont (labelFont);
        g.setColour (state.hovered ? FlatCell::hoverTextColour (getTheme().text0) : getTheme().text0);
        g.drawText (cell->label, content.removeFromLeft (juce::roundToInt (measureTextWidth (labelFont, cell->label)) + 7),
                    juce::Justification::centredLeft, false);

        const auto valueColour = cell->enabled ? getTheme().text2 : getTheme().text0;
        g.setFont (IntersectLookAndFeel::makeFont (9.5f));
        g.setColour (state.hovered ? FlatCell::hoverTextColour (valueColour) : valueColour);
        g.drawText (cell->value, content, juce::Justification::centredLeft, true);
    }

    // Why START is disabled, next to it.
    if (stemViewport.isVisible() && ! startButton.isEnabled())
    {
        g.setColour (getTheme().text0);
        g.setFont (IntersectLookAndFeel::makeFont (8.5f));
        g.drawText (getStartBlockReason(), startButton.getBounds().withX (startButton.getX() - kStartHintW)
                                               .withWidth (kStartHintW - 8),
                    juce::Justification::centredRight, true);
    }
}

void StemView::resized()
{
    auto area = getLocalBounds();

    // Bottom bar. OUTPUT gets what's left, minus room for the START hint.
    auto bar = FullViewBar::content (area.removeFromBottom (kBottomBarH));
    closeButton.setBounds (FullViewBar::cellFromRight (bar, FullViewBar::kCloseWidth));
    startButton.setBounds (FullViewBar::cellFromRight (bar, 70));
    bar.removeFromRight (kStartHintW);
    deviceCell.bounds = FullViewBar::cellFromLeft (bar, 128);
    modeCell.bounds = FullViewBar::cellFromLeft (bar, 92);
    browseButton.setBounds (bar.removeFromRight (24));
    outputCell.bounds = bar.withTrimmedRight (FlatCell::kDivider);

    // Left: models, then the chosen one's details with DOWNLOAD / UPDATE below them
    auto left = area.removeFromLeft (kModelsW);
    area.removeFromLeft (FlatCell::kDivider);
    left.removeFromTop (kSectionLabelH + 4);
    auto details = left.removeFromBottom (kDetailH);
    modelViewport.setBounds (left.withTrimmedTop (2));
    modelList->updateSize (modelViewport.getMaximumVisibleWidth());

    downloadButton.setBounds (details.removeFromBottom (kActionRowH).withTrimmedTop (FlatCell::kDivider));
    progressArea = details.removeFromBottom (4);
    detailArea = details.reduced (12, 6);

    // Right: toolbar + checklist
    toolbarArea = area.removeFromTop (FullViewBar::kToolbarHeight);
    auto toolbar = FullViewBar::toolbarContent (toolbarArea);
    noneButton.setBounds (FullViewBar::cellFromRight (toolbar, 44));
    allButton.setBounds (FullViewBar::cellFromRight (toolbar, 36));
    searchEditor.setBounds (FullViewBar::cellFromRight (toolbar, 160));
    headerArea = toolbar.reduced (kPadX, 0);

    stemViewport.setBounds (area);
    messageArea = area.reduced (30);
    checklist->layout (stemViewport.getMaximumVisibleWidth());
}

bool StemView::keyPressed (const juce::KeyPress& key)
{
    if (key == juce::KeyPress::escapeKey)
    {
        if (onCloseRequested != nullptr)
            onCloseRequested();
        return true;
    }
    return false;
}

void StemView::mouseDown (const juce::MouseEvent& e)
{
    const auto pos = e.getPosition();

    if (deviceCell.bounds.contains (pos) && deviceCell.enabled)
    {
        device = device == StemComputeDevice::cpu ? StemComputeDevice::gpu : StemComputeDevice::cpu;
        updateDeviceCell();
        repaint (deviceCell.bounds);
    }
    else if (modeCell.bounds.contains (pos))
    {
        juce::Component::SafePointer<StemView> safe (this);
        const auto choose = [safe] (StemExportMode mode)
        {
            return [safe, mode]
            {
                if (safe == nullptr)
                    return;
                safe->exportMode = mode;
                safe->modeCell.value = stemExportModeToString (mode);
                safe->updateControls();
                safe->repaint();
            };
        };
        std::vector<CalloutMenu::Item> items;
        const std::pair<StemExportMode, const char*> modes[] {
            { StemExportMode::combine, "Combine: the chosen stems mixed into one file" },
            { StemExportMode::separate, "Separate: one sample per stem" },
            { StemExportMode::group, "Group: one sample per stem, as a group with the source's slices" },
        };
        for (const auto& [mode, text] : modes)
        {
            CalloutMenu::Item item { text, choose (mode) };
            item.ticked = exportMode == mode;
            items.push_back (std::move (item));
        }
        CalloutMenu::show (*this, modeCell.bounds, "MODE", std::move (items));
    }
    else if (outputCell.bounds.contains (pos))
    {
        // Click resets to "beside sample"; "..." picks a folder.
        if (customOutputFolder != juce::File())
        {
            customOutputFolder = juce::File();
            outputCell.value = "Beside sample";
            repaint (outputCell.bounds);
        }
        else
        {
            chooseOutputFolder();
        }
    }
}

void StemView::mouseMove (const juce::MouseEvent& e)
{
    const OptionCell* under = nullptr;
    for (const auto* cell : { &deviceCell, &modeCell, &outputCell })
        if (cell->bounds.contains (e.getPosition()))
            under = cell;
    if (std::exchange (hoveredCell, under) != under)
        repaint (getLocalBounds().removeFromBottom (kBottomBarH));
}

void StemView::mouseExit (const juce::MouseEvent&)
{
    hoveredCell = nullptr;
    repaint (getLocalBounds().removeFromBottom (kBottomBarH));
}

void StemView::visibilityChanged()
{
    if (isVisible())
    {
        // Model fixes are published as new manifests; pick them up while the view is open.
        processor.refreshStemModelManifestIfStale();
        startTimerHz (10);
    }
    else
    {
        stopTimer();
    }
}

void StemView::timerCallback()
{
    const auto& ui = processor.getUiSliceSnapshot();

    // The sample went away (deleted / kit replaced).
    if (targetSampleId >= 0 && getTargetSampleName().isEmpty())
    {
        if (onCloseRequested != nullptr)
            onCloseRequested();
        return;
    }

    const bool downloading = ui.stemDownloadState == StemModelDownloadState::downloading;
    const bool jobRunning = isStemJobActive (ui.stemJobState);
    if (downloading != wasDownloading)
    {
        wasDownloading = downloading;
        if (! downloading)
            reloadCatalog();   // a finished download can add a model or a newer manifest
        updateControls();
    }
    if (jobRunning != wasJobRunning)
    {
        wasJobRunning = jobRunning;
        updateControls();
    }

    // A background refresh installed a different manifest (e.g. a fixed model under a new file name).
    if (const auto generation = processor.getStemManifestGeneration(); generation != seenManifestGeneration && ! downloading)
    {
        seenManifestGeneration = generation;
        reloadCatalog();
        updateControls();
        repaint();
    }

    if (downloading)
    {
        modelList->repaint();
        repaint (progressArea.expanded (2));
    }
}
