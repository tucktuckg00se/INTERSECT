#include "SettingsFile.h"
#include "ui/FramePacer.h"
#include <iostream>
#include <stdexcept>
#include <string>

namespace
{
void require (bool condition, const std::string& message)
{
    if (! condition)
        throw std::runtime_error (message);
}

const char* kSample =
    "uiScale: 1.50\n"
    "theme: oc\n"
    "sampleBrowserBookmarks:\n"
    "  - /home/you/samples/breaks\n"
    "  - C:\\Users\\you\\Music\n"
    "browserLastFolder: C:\\Users\\you\\Music\n"
    "auditionAutoPlay: true\n";

void parseReadsScalarsListsAndPathsWithColons()
{
    const auto values = SettingsValues::parse (kSample);
    require (values.getString ("uiScale") == "1.50", "scalar");
    require (values.getString ("browserLastFolder") == "C:\\Users\\you\\Music", "value keeps its colon");
    const auto bookmarks = values.getList ("sampleBrowserBookmarks");
    require (bookmarks.size() == 2 && bookmarks[1] == "C:\\Users\\you\\Music", "list items");
    require (values.getString ("sampleBrowserBookmarks").isEmpty(), "a list is not a scalar");
    require (values.getString ("missing", "fallback") == "fallback", "fallback");
}

void serializeRoundTrips()
{
    const auto values = SettingsValues::parse (kSample);
    require (SettingsValues::parse (values.serialize()) == values, "parse(serialize(x)) == x");
    require (values.serialize() == juce::String (kSample), "same text for a file we wrote");
}

void listFollowedByKeyEndsTheList()
{
    const auto values = SettingsValues::parse ("a:\n  - one\nb: two\n");
    require (values.getList ("a") == juce::StringArray ("one"), "list a");
    require (values.getString ("b") == "two", "key after the list");
}

void mergeKeepsOtherEditorsChanges()
{
    SettingsValues base, mine, theirs;
    base.set ("theme", "dark");     base.set ("nrpnChannel", "0");     base.set ("browserLastFolder", "/a");
    mine = base;
    theirs = base;

    mine.set ("nrpnChannel", "5");               // changed here
    theirs.set ("theme", "light");               // changed by another instance
    theirs.set ("browserLastFolder", "/b");      // another instance browsed elsewhere
    theirs.set ("newKey", "x");                  // only the other side has it

    const auto merged = SettingsValues::merge (base, mine, theirs);
    require (merged.getString ("nrpnChannel") == "5", "our change is written");
    require (merged.getString ("theme") == "light", "unchanged key takes the file's value");
    require (merged.getString ("browserLastFolder") == "/b", "their last folder survives");
    require (merged.getString ("newKey") == "x", "their extra key is kept");
}

void mergeHandlesRemovalsAndLists()
{
    SettingsValues base;
    base.set ("presetFolder", "/presets");
    base.setList ("bookmarks", { "/one" });

    auto mine = base;
    mine.remove ("presetFolder");                         // cleared here
    auto theirs = base;
    theirs.setList ("bookmarks", { "/one", "/two" });     // bookmark added elsewhere

    auto merged = SettingsValues::merge (base, mine, theirs);
    require (! merged.contains ("presetFolder"), "our removal is written");
    require (merged.getList ("bookmarks").size() == 2, "their list wins when ours is unchanged");

    // Both sides changed the same list: this editor's save wins.
    mine.setList ("bookmarks", { "/one", "/three" });
    merged = SettingsValues::merge (base, mine, theirs);
    require (merged.getList ("bookmarks") == juce::StringArray ("/one", "/three"), "our list change wins");

    // Another instance removed a key we never touched: it stays removed.
    auto theirsRemoved = base;
    theirsRemoved.remove ("presetFolder");
    merged = SettingsValues::merge (base, base, theirsRemoved);
    require (! merged.contains ("presetFolder"), "their removal is kept");
}

void twoEditorsSharingOneFile()
{
    const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory)
                         .getChildFile ("intersect-settings-test-" + juce::String (juce::Random::getSystemRandom().nextInt64()));
    require (dir.createDirectory().wasOk(), "temp dir");
    const auto path = dir.getChildFile ("settings.yaml");
    require (path.replaceWithText ("theme: dark\nsampleBrowserBookmarks:\n  - /one\nbrowserLastFolder: /start\n"), "seed");

    SettingsFile a (path), b (path);
    auto aValues = a.load();
    auto bValues = b.load();

    // A adds a bookmark and browses; B (still holding the old copy) changes the theme.
    aValues.setList ("sampleBrowserBookmarks", { "/one", "/two" });
    aValues.set ("browserLastFolder", "/a-folder");
    require (a.save (aValues), "A saves");
    bValues.set ("theme", "light");
    require (b.save (bValues), "B saves");

    auto onDisk = SettingsValues::parse (path.loadFileAsString());
    require (onDisk.getString ("theme") == "light", "B's theme");
    require (onDisk.getList ("sampleBrowserBookmarks").size() == 2, "A's bookmark survived B's save");
    require (onDisk.getString ("browserLastFolder") == "/a-folder", "A's last folder survived B's save");
    require (b.readValue ("browserLastFolder") == "/a-folder", "B can read the shared last folder");

    // B closes (saves its unchanged copy again): nothing of A's is lost.
    require (b.save (bValues), "B saves again");
    onDisk = SettingsValues::parse (path.loadFileAsString());
    require (onDisk.getString ("browserLastFolder") == "/a-folder", "closing B keeps A's folder");

    dir.deleteRecursively();
}
} // namespace

// Frames drawn in ten seconds, when the screen (or JUCE's timer on Linux) calls every `interval` seconds.
int framesPerSecond (double interval, double screenHz, int wantedHz, double drawSeconds = 0.0)
{
    FramePacer pacer;
    pacer.drawingTook (drawSeconds);
    int frames = 0;
    for (double now = 1.0; now < 11.0; now += interval)
    {
        if (pacer.isDue (now, screenHz, wantedHz))
        {
            pacer.frameDrawn (now);
            ++frames;
        }
    }
    return juce::roundToInt (frames / 10.0);
}

void refreshRateTakesEvenStepsOfTheScreen()
{
    struct Case { double screenHz; int wantedHz, shown; };
    for (const auto& c : { Case { 59.98, 30, 30 }, { 59.98, 60, 60 }, { 59.98, 90, 60 }, { 59.98, 144, 60 },
                           { 75.0, 30, 38 }, { 75.0, 60, 75 }, { 120.0, 30, 30 }, { 120.0, 60, 60 }, { 120.0, 90, 120 },
                           { 144.0, 30, 29 }, { 144.0, 60, 72 }, { 144.0, 90, 72 }, { 144.0, 120, 144 }, { 144.0, 144, 144 },
                           { 165.0, 60, 55 }, { 165.0, 120, 165 }, { 240.0, 30, 30 }, { 240.0, 90, 80 }, { 240.0, 144, 120 },
                           { 240.0, RefreshRate::kScreen, 240 } })
    {
        const int shown = framesPerSecond (1.0 / c.screenHz, c.screenHz, c.wantedHz);
        require (shown == c.shown, std::to_string (c.wantedHz) + " on a " + std::to_string (c.screenHz) + " Hz screen gives "
                                       + std::to_string (shown) + ", not " + std::to_string (c.shown));
    }
}

void refreshRateSurvivesUnevenClocks()
{
    // JUCE on Linux counts in whole milliseconds, and calls 100 times a second when it doesn't know the screen's rate.
    require (framesPerSecond (0.016, 59.98, 30) == 31, "30 on Linux");
    require (std::abs (framesPerSecond (0.016, 59.98, 60) - 62) <= 1, "60 on Linux");
    require (framesPerSecond (0.010, 0.0, 30) == 33, "30 on an unknown screen");
    require (framesPerSecond (0.010, 0.0, 60) == 50, "60 on an unknown screen");
    require (framesPerSecond (0.010, 0.0, RefreshRate::kScreen) == 100, "every refresh of an unknown screen");
}

void slowDrawingLeavesTimeForTheHost()
{
    require (framesPerSecond (1.0 / 60.0, 60.0, 60, 0.010) == 60, "10 ms fit into a refresh");
    require (framesPerSecond (1.0 / 60.0, 60.0, 60, 0.015) == 30, "15 ms take every other refresh");
    require (framesPerSecond (1.0 / 144.0, 144.0, RefreshRate::kScreen, 0.006) == 72, "6 ms at 144 Hz");
    require (framesPerSecond (1.0 / 60.0, 60.0, 60, 3600.0) >= 6, "a hold-up of an hour doesn't stop the drawing");
}

void refreshRateSettingRoundTrips()
{
    for (const int rate : RefreshRate::kChoices)
        require (RefreshRate::fromSetting (RefreshRate::toSetting (rate)) == rate, "every choice is read back");
    require (RefreshRate::toSetting (144) == "144" && RefreshRate::toSetting (RefreshRate::kScreen) == "screen", "file format");
    for (const char* other : { "", "0", "-1", "31", "fast", "1e9" })
        require (RefreshRate::fromSetting (other) == RefreshRate::kStandard, "anything else is the standard rate");
}

int main()
{
    int failed = 0;
    int passed = 0;
    const auto run = [&] (const char* name, auto test)
    {
        try
        {
            test();
            ++passed;
            std::cout << "PASS " << name << '\n';
        }
        catch (const std::exception& error)
        {
            ++failed;
            std::cerr << "FAIL " << name << ": " << error.what() << '\n';
        }
    };

    run ("parse scalars, lists, paths with colons", parseReadsScalarsListsAndPathsWithColons);
    run ("serialize round trip", serializeRoundTrips);
    run ("a key after a list ends it", listFollowedByKeyEndsTheList);
    run ("merge keeps other editors' changes", mergeKeepsOtherEditorsChanges);
    run ("merge removals and lists", mergeHandlesRemovalsAndLists);
    run ("two editors sharing one file", twoEditorsSharingOneFile);
    run ("refresh rate: even steps of the screen's rate", refreshRateTakesEvenStepsOfTheScreen);
    run ("refresh rate: uneven clocks and unknown screens", refreshRateSurvivesUnevenClocks);
    run ("refresh rate: slow drawing leaves out frames", slowDrawingLeavesTimeForTheHost);
    run ("refresh rate: settings.yaml value", refreshRateSettingRoundTrips);

    std::cout << passed << " passed, " << failed << " failed\n";
    return failed == 0 ? 0 : 1;
}
