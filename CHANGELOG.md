# Changelog

All notable changes to Intersect will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/).

## Planned

Being worked on for upcoming releases; not in a release yet.

### Fixed
- GPU stem separation with Mini-BS-RoFormer and BS-RoFormer SW on AMD cards on Linux (MIGraphX), which need updated models (#67).

## [Unreleased]

## [0.22.0] - 2026-12-31

### Added
- **Refresh rate** in **SET > General** sets how smoothly the waveform scrolls, zooms and plays: **Standard**, **60**, **90**, **120**, **144** or **Same as screen**. The line below it shows what your screen really gets.
- One more theme: **light-classic**, the default light theme until now. The [themes page](https://github.com/tucktuckg00se/INTERSECT/tree/main/themes) shows all thirteen.

### Changed
- The default **light** theme is new: the counterpart of **dark**, in black on white, with slices from blue through violet to red. If you already use Intersect, your `light` stays the way it is. To switch, delete `light.intersectstyle` from your themes folder and restart Intersect.
- Slices that aren't selected fade into the background in every theme. They used to be darkened, which made them dark blocks in light themes.
- The waveform moves more smoothly: the playhead glides instead of jumping from pixel to pixel, and playing and dragging no longer slow down to about half speed in large windows.
- Intersect's window uses far less of your processor while it's open, most of all when nothing is playing.
- When you open the bottom bar to see both rows, **SLICE 1** and **GROUP** or **SAMPLE** now stand at the left edge of their row, in the colour of the tabs. The settings no longer move down to make room for them, and the open bar is a little shorter.
- MP3s you add are read the same way on Windows, Mac and Linux, without the short silence most MP3s have at the start and end, so a loop keeps its real length. MP3s in your existing projects start where they always did, so no slices move. In an older version of Intersect, slices on newly added MP3s are up to 40 ms off.
- Intersect is built with JUCE 9, the new version of the framework it's based on. It includes security fixes for opening damaged audio files.

### Fixed
- Typing works in Cubase on Windows when many other plugins are loaded. Before, every key could go to Cubase instead of Intersect's text fields (#71).
- Updating a Mac GPU model also deletes the version it replaces, about 720 MB for MVSep Mega 53. The new Mega 53 model fixes the very slow separation on a Mac's GPU, and works in earlier versions too: open **STEMS** and click `UPDATE` (#68).
- Undo after removing a sample puts its slices back where they were. Before, they ended up on another sample.
- Undoing a relink to a shorter file no longer leaves slices cut short.
- Slices on MP3s stay in place when you move a project between Windows, Mac and Linux. Before, they could be up to 40 ms off.
- On Linux, some drum hits in MP3s lost part of their highs, and some old MP3s with a low bitrate sounded wrong.
- On Linux, MP3s load at their real length. Files below 32 kHz were twice as long, with silence at the end, and some with a variable bitrate were cut short.
- Missing samples in a project from another system keep their saved location when you change the kit or the sample rate. Before, saving the project afterwards could lose it.
- Saving a project while its samples were still loading could keep only the first one. Now they're all saved.
- When you removed a kit's last sample and saved the project, the sample came back the next time you opened it.
- Relinking a missing sample in a Windows project on Linux or a Mac now finds the other missing samples next to it too.
- In light themes, muted samples in a group turned into dark blocks, and selected text in text fields and the warning when grouping samples were hard to read.
- Some slice numbers were nearly invisible in the **studio98** and **koda** themes.
- The text cursor was the same blue in every theme. It now has the theme's accent colour.
- Changes you made to `light.intersectstyle` were overwritten the next time Intersect opened.
- **SLICES**, **ROOT** and **VOICES** in the bottom bar line up with the note beside them, in the same text size.
- The bottom bar said "1 overrides" when a slice had one value of its own. It says "1 override" now.

## [0.21.1] - 2026-12-29

### Added
- Four more themes: **cool**, **clean**, **modus** and **dark-classic**, the default dark theme until now. The new [themes page](https://github.com/tucktuckg00se/INTERSECT/tree/main/themes) shows all twelve themes with a screenshot and a download link.

### Changed
- The default **dark** theme is new: black and white, with slices from blue through violet to red. If you already use Intersect, your `dark` stays the way it is. To switch, delete `dark.intersectstyle` from your themes folder and restart Intersect.
- One flat look for the whole plugin. The top bar, **FILES**, **STEMS**, **SET**, the **AUTO** and **RESEQ** strips, the popups and the menus now use the same buttons as the **ADD** / **LAZY** row: split by thin lines, with a background that changes when you hover. The top bar and the bottom bars of FILES, STEMS and SET are also shorter, which leaves more room for everything else.
- **STEMS** lists a model's stems in an even grid with tick boxes, so long lists are easier to scan.
- The icons in the sample lane are redrawn as solid shapes and react when you hover. A short line sets the exports, **STEMS** or **MIX**, and remove apart. With many samples loaded you see more of each name.
- In **FILES**, **PLAY**, **AUTO** and **VOL** sit right under the preview's waveform.
- Drag a slice's block in the slice lane to move the slice. To get its WAV into your DAW, hold **Shift** while you drag, which used to work without a key.
- The selected slice is easier to see: its block in the slice lane, its edges and its handles are in solid colour. The "Slice" label over the waveform is gone, since the slice lane shows the number.
- The sample lane has the same background as the other bars instead of a colour for each sample. A line down through the waveform shows where one sample ends and the next begins.
- **MEMBERS** on a slice with its own choice of samples, the marked corner in the slice lane and the lit **M** buttons follow the theme's accent colour. They used to be orange and yellow in every theme.
- The top bar shows Intersect's new logo instead of its name. Messages still appear in the same place.
- The name is now written **Intersect**, also in your DAW's plugin list. File names and folders stay the same, and your projects open as before.
- The **AUTO** and **RESEQ** strips open right above the action row, with the time ruler on top. The waveform gets a little shorter instead of being covered, and opening one strip closes the other.
- When grouping samples, **GROUP** and **ADD** are greyed out until you tick a sample.
- The support button in **SET > General** opens Intersect's [Gumroad page](https://tuckyes.gumroad.com/l/INTERSECT) instead of Buy Me a Coffee.

### Fixed
- After dragging a slice or its edges for more than half a second, the first undo did nothing.
- Pressing a selected slice in the slice lane jumped to the slice overlapping it right away. That now happens only when you click without dragging.
- Text under the mouse was hard to read in some themes, most of all the light one.
- The dB values in a group's **MIX** were white on white in the light theme, and sample names and icons in the sample lane were hard to read in some themes.
- The knobs in a group's **MIX** were teal in every theme. They now have the colour of their sample.
- The **M** buttons on a group's samples sat slightly higher than the number next to them, and in narrow slices they were drawn over the slice's name.

## [0.21.0] - 2026-12-29

### Added
- **TAIL** has a third setting, **END**: a note starts at its slice and plays on to the end of the sample, as you'd want with breakbeats (#38, #49). Set it on the SAMPLE tab for every slice, or on the SLICE tab for one. With **REV** it plays back to the sample's start, and with **LOOP** it loops to the sample's end. Slice edges stay where they are. A project saved with END opens in v0.20.2 with TAIL on ON.
- **OUT** on the SAMPLE tab sends all of a sample's slices to one output (#58). A slice with its own OUT keeps it.
- **Slice whole sample** makes one slice of a whole sample, for a one-shot or a stem you want to play across a note range (#58). Right-click the sample in the sample lane, or turn on **ADD** and double-click the waveform. Your other slices stay.
- **Automation for each sample** (#66). Your DAW lists **Sample 1** to **Sample 16**, each with its **TIME/PITCH**, **FILTER**, **AMP** and **PLAYBACK** settings, and turning a knob on the SAMPLE tab can be recorded. A sample keeps its number when you reorder the kit or reopen the project; the SAMPLE tab shows it. Slices with their own value ignore automation.

### Changed
- On the SAMPLE tab, **GAIN**, **PITCH**, **TUNE**, **CUT**, **RESO**, **DRIVE**, **ASYM** and **AMT** now move notes that are already playing. Before, you only heard the change on the next note.
- Starting notes with Signalsmith or Bungee takes far less CPU, so big chords are less likely to cause a dropout. Their working memory is now set up before you play instead of at every note.

### Fixed
- With Signalsmith, a note without **FORMANT** could keep the formant shift of an earlier note.
- In a kit with several samples, a slice's **TAIL** or loop **FADE** could run into the sample next to it.
- With **TAIL** on, a note with a long release that reached the end of the sample jumped back to the end of its slice and played that part again.
- Undoing an added file broke up the kit's groups.
- An edit while notes were playing could make the audio wait for the DAW for a moment.
- GPU stem separation on AMD cards on Linux (MIGraphX) couldn't start any model (#67). This still needs confirming on a real AMD card, and Mini-BS-RoFormer and BS-RoFormer SW need updated models first. A model file that the AMD runtime doesn't support now stops with a message; before, it would have run on the CPU without telling you.

## [0.20.2] - 2026-11-30

### Added
- **SLICES** exports every slice as its own WAV, for loading them into another sampler or a drum rack (#65). It's a new button on each sample in the sample lane: drag it into your DAW or sampler, or click it to save the files into a new folder. Each file is the slice's raw audio, without Intersect's pitch, stretch, envelope or filter, numbered like the slice lane (`break_01.wav`, `break_02.wav`...). On a group, each slice gives one file per sample it plays (`song_Drums_03.wav`, `song_Bass_03.wav`).
- Drag a slice's block out of the slice lane to get just that slice's WAV (on a group, one per sample it plays).

### Changed
- The sample lane's buttons are icons instead of words: **AUDIO** is a waveform, **SLICES** two slice edges with a bar on top, **MIDI** note bars, **STEMS** two stacked waveforms and **MIX** three faders. Hover one to see what it does.
- **AUDIO** on a group gives you each sample's own file instead of one mix, leaving out muted ones. Drag it into your DAW for a track per stem, or click it to save the files into a new folder. Before, a stems group exported its mix named after the first stem, so it looked like just one stem came out.

### Fixed
- A stems group's MIDI file was named after its first stem (`song_Drums.mid`) instead of the song.

## [0.20.1] - 2026-11-24

### Added
- **Stem separation on a Mac's GPU now runs through Apple's Core ML** for all four models (#63). Before, `DEVICE` GPU went through ONNX Runtime's CoreML provider, which split the models into hundreds of small pieces: slower than the CPU, and MVSep Mega 53 didn't finish at all. The Core ML version downloads with the model; a model you already have shows **UPDATE** to fetch it. The first separation with each model takes longer while macOS prepares it, up to a few minutes for MVSep Mega 53.
- Your computer no longer goes to sleep during a stem separation (macOS and Windows).

### Changed
- **SET BPM** measures the length you pick as **BAR** (a time signature and a number of bars, such as 1 bar of 7/8, or 2/3) or **NOTE** (any 1/N note, such as 1/6 for a quarter-note triplet) instead of choosing from a fixed list (#64). Type a number and press Return. Tab moves between the numbers, Up/Down or the mouse wheel step them, and SET BPM opens on the last length you used.

### Fixed
- Stem separation on Apple silicon Macs ran only on the slower efficiency cores, which made it many times slower than it should be (#63).
- Messages in the top bar, such as "MIDI saved to...", stayed until something replaced them. They now clear after a few seconds; a message for work still running, like a download, stays until it finishes.
- Middle-clicking a mute (**M**) button in a sample group toggled it.
- When Intersect couldn't get the newest model list from GitHub (for example on a busy shared network), it replaced the list it had with an old one: updated models showed as not installed, and Macs lost the Core ML versions until the next check. It now keeps the list it already has.

## [0.20.0] - 2026-11-15

### Added
- **Sample groups**: group samples of the same length, like the stems of one song, and they share one set of slices. Each slice plays every sample in the group together on one key, so you cut the song once and can still rebalance or isolate its parts per slice. Right-click a sample → **Group with...**, or point at a sample in the waveform and press **+ GROUP**. Groups are saved with your project; an older Intersect opens it with the samples separate and the group's slices playing only the first one.
- A group shows in the waveform as one stretch with a lane per sample. Each lane has a mute (**M**) and, when you point at it, its name, a level slider, **×** to take it out of the group, and a menu. **+ ADD SAMPLE** under the lanes adds more, up to 16.
- **MIX** on a group in the sample lane sets each sample's mute, level and output, so stems can go to separate tracks in your DAW. **AUDIO** on a group exports its mix as a WAV, and AUTO, zero-crossing snap, LAZY and Shift+click preview listen to the mix.
- A slice can play just some of the group: use the **M**s inside the selected slice, or **MEMBERS** on the SLICE tab's bottom row. Slices with their own choice get an orange corner, and **Group mix** puts them back.
- STEMS has a third **MODE**, **Group**: the new stems become a group that starts with a copy of the source sample's slices (up to 16 stems). Click MODE to choose Combine, Separate or Group.
- **Duplicate sample** (right-click a sample) adds a copy with the same settings and a copy of its slices on new keys, so a stem can be in a group and on its own too.
- **Import from URL** can save FLAC as well as WAV. In SET → URL Import → **Output**, choose WAV 32-bit float (the default), WAV 24-bit or 16-bit, or FLAC 24-bit or 16-bit (lossless, about half the size of WAV), and a sample rate: the original, 44.1, 48 or 96 kHz, or any rate you type from 8000 to 192000 Hz.
- An **AUDIO** button on each sample in the sample lane, next to MIDI: drag it into your DAW or a folder to drop the sample's audio file, or click it to save a copy. REX2 loops come out as a WAV.
- **REPORT AN ISSUE** in SET → General opens a bug report on GitHub with your Intersect version, OS, plugin format and DAW already filled in. Nothing is sent until you submit it.
- Every download now includes Intersect's license and THIRD_PARTY_NOTICES.md, which lists the libraries and fonts Intersect is built with and their licenses.

### Changed
- **SET BPM** opens a small box like the remove prompt: pick the length from a dropdown, see the BPM it gives, then press **SET** (or Return). **CANCEL**, Esc or a click outside leaves everything as it was.
- Much of Intersect's inside was reorganised to make it more dependable while audio plays. Loading, undo, removing samples and saving no longer hold up audio processing (the cause of the clicks, dropouts and crash fixed below). Automated tests now check this on every change; they also play notes, save and reopen projects (including ones saved by earlier versions), and every release build is checked with pluginval on Windows, macOS and Linux before it's published.

### Fixed
- Two slices on the same key (or with overlapping note ranges) in the same mute group cut each other off, so only one of them played.
- Ctrl+Z (undo), Ctrl+V (paste a link) and Ctrl+F (search the file browser) did nothing on Linux.
- Slice loop points were lost when you saved a project whose sample was missing and opened it again; relinking the sample didn't bring them back.
- Loading a preset (or your DAW reloading a project) while audio was playing could crash Intersect.
- Loading or adding samples, undo/redo, or a stem separation finishing could cause a click or dropout while audio was playing.
- Removing a sample while audio was playing could cause a dropout, longer the bigger the kit.
- A project or preset with damaged Intersect data could half-load (resetting the root note and slices) without saying why. It now leaves your kit as it was and says the data is damaged.
- Saving (or a DAW autosave) at the moment of an edit could store a half-applied change.

## [0.19.1] - 2026-11-09

### Added
- **Import from URL**: paste a link from YouTube, SoundCloud, Bandcamp or another site yt-dlp supports, and Intersect downloads the audio, saves it as a WAV and adds it to your kit (one undo step). Use **Import from URL...** in the file browser's open menu, type or paste the link into the browser's path bar, or press Ctrl/Cmd+V anywhere in Intersect with a link copied.
- The first import downloads the tools it needs: yt-dlp from its official releases, plus ffmpeg and QuickJS from Intersect's tools repository. yt-dlp keeps itself up to date (checked at most every 6 hours, when you import), and every download is checked against its published checksum before it is used.
- **SET → URL Import**: save imports to a folder (Music/INTERSECT Downloads by default) or choose where each time, follow yt-dlp's stable or nightly builds, see what's installed, and update or remove the tools.
- Imports longer than an hour ask before downloading, live streams are refused, and a failed import says what happened (a sign-in or bot check, not available in your country, a site that changed) with **COPY DETAILS** for asking for help.

### Changed
- Searching in the file browser is much faster. On a large library the first search in a folder takes well under a second instead of many seconds, and typing more narrows the results instantly. Opening big folders is faster too.
- Search now works as a filter while you browse: each folder shows its matching sounds plus the subfolders that lead to them, with a count, so you click down to what you need. Going up searches from the higher folder, and × or Esc turns the search off.
- Search matches every word in any order, so `808 kick` finds "Kick 808 Hard.wav". Put words in quotes to match an exact phrase.
- Sounds inside a folder whose name matches are found too, so searching "kick" also finds "BD 01.wav" in a "Kicks" folder. Folders that hold no matching sounds are hidden, and linked folders (shortcuts / symlinks) are searched as well.
- The README now opens with what Intersect does best and lists its features in collapsible sections, each linking to the matching page in the documentation.

### Fixed
- Search no longer lists the hidden "._" files macOS leaves on NTFS and exFAT drives.

## [0.19.0] - 2026-11-07

### Added
- Settings now open in their own full window (**SET**), like the file browser and STEMS, with General, MIDI, Files, Presets and Stems pages. Changes apply and are saved straight away. Stem models and ONNX Runtime bundles can be downloaded and activated there with live progress, even with no sample loaded.
- Settings → General shows when a newer Intersect is out, with a button that opens its release page. It asks GitHub only when you open settings, at most every 6 hours.
- Choose where the **FILES** button opens the browser: the last folder you browsed (the default) or a folder you pick. Set it in SET → Files, or right-click any folder in the browser and choose **Set as Default Folder**.
- The file browser has a bottom bar with **CLOSE** and a status line showing how many items are listed and selected, and search progress.
- **OPEN SETTINGS FOLDER** in the settings window opens the folder holding settings.yaml, themes and presets.

### Changed
- Removing a sample now asks first. Hold Shift (on the **X**, the Delete key or **DEL**) to remove it without asking.
- The last folder you browsed is shared by every open Intersect and remembered for your next session.

### Fixed
- With several Intersect instances open, closing one no longer undoes settings changed in another (bookmarks, recent folders, theme, the last folder and others).

## [0.18.2] - 2026-11-04

### Added
- When a stem model gets a fixed version, STEMS shows a bright **UPDATE** button and "Update available" in the model list. The old version keeps working until you click **UPDATE**; updating replaces it and deletes the old file.
- Stem separation keeps a log (`INTERSECT/logs/stem-separation.log` in your user data folder). Clicking a stem error in the status bar now also copies the details needed to help: Intersect and runtime versions, your GPU and driver, the model, and where it stopped.

### Fixed
- BS-RoFormer SW and Mini-BS-RoFormer V2.5 now run on older NVIDIA GPUs on Windows (GTX 600/700/900 series), where they stopped with error 887A0006 because Windows reset the graphics driver. BS-RoFormer SW's stems on Windows GPUs are also correct now; before, a DirectML bug made them wrong on every GPU. Both fixes come as updated model files: click **UPDATE** in STEMS.
- When Windows resets the graphics driver during a GPU separation (error 887A0006, common on older NVIDIA cards such as the GTX 900 series), the message now says so instead of showing a generic GPU error. Other GPU errors also name their cause, such as running out of graphics memory.
- If the GPU hands back silence after such a reset, separation now stops with that message instead of writing silent stems.
- In the standalone app with no audio output device, loading a sample now says why it can't finish instead of doing nothing.

## [0.18.1] - 2026-11-02

### Added
- Join the Discord link in the SET menu

### Fixed
- SCNet and Mini-BS-RoFormer V2.5 now work on Windows GPUs (DirectML). Before, they stopped with "The parameter is incorrect". If you already downloaded either model, STEMS now offers the fixed version: click **DOWNLOAD** once to replace it.
- When the GPU can't load or run a stem model, the message now says why, for example that the GPU ran out of memory, and tells you to switch **DEVICE** to CPU. Intersect no longer switches to the CPU on its own: before, if the GPU runtime couldn't start for a separation, it quietly used the CPU instead.

### Changed
- Fixes to stem models now reach Intersect without an update. STEMS checks for an updated model list when it opens.

## [0.18.0] - 2026-10-29

### Added
- Three new stem separation models, each downloadable from the stem view. All are MIT-licensed.
  - **SCNet**: small and fast, and runs well on the CPU.
  - **Mini-BS-RoFormer V2.5**: much faster than full-size models, with slightly lower quality.
  - **MVSep Mega 53**: finds 53 individual instruments, such as kick, snare, hi-hat, lead and backing vocals, piano, strings and brass. Its stems overlap, so they don't add up to the mix.
- Each model now shows what it needs to run: how much RAM (in red when your computer has less), roughly how long a 3-minute song takes on the CPU, and whether a GPU is recommended.

### Changed
- **STEMS** now opens a full-size stem view, like the file browser.
  - On the left, pick a model. Each one shows its description, license, credits and download progress.
  - On the right, tick the stems you want. Stems are grouped, with search and all/none buttons.
  - Along the bottom, choose the device, mode and output folder.
  - The view remembers the last model you used and which stems you picked for each model.
- Model downloads are checked before they're installed, so a damaged download is caught right away instead of failing later.
- Generated stems keep their names (such as "lead-vocal" or "kick") when you save and reopen a project.

### Fixed
- Reopening a project no longer turns piano stems and combined stems into guitar stems.

## [0.17.2] - 2026-10-27

### Fixed
- Clicking an error message in the top bar now copies the whole message. Before, long errors (such as GPU stem separation errors) were cut off after 255 characters, which hid the part that explains what went wrong (#56).
- Projects made with versions before 0.13 open with their slices again (#57). Before, the sample loaded but every slice was squashed into the first instant, so nothing could be seen or heard.
- Missing samples can be relinked again (#57). A sample whose file was moved or deleted now shows as an empty slot in the waveform with a **RELINK** button. Click it, the sample's red tab, or the MISSING message in the top bar to pick the file in the browser. The sample keeps its slices and settings, and other missing files with the same name in the chosen folder are relinked too.
- Saving while some samples are missing no longer loses them or their settings, and adding a file while samples are missing no longer deletes all slices.
- Presets whose sample files can't be found now load them as missing samples you can relink, instead of leaving them out.

## [0.17.1] - 2026-10-20

### Fixed
- Lazy chop works again with stretch turned on, or with the Signalsmith or Bungee algorithm (#50, #55, contributed by [@Thijs226](https://github.com/Thijs226)). Before, pressing keys after the first one created no slices.
- With Signalsmith or Bungee, lazy chop now cuts where you hear the sample, and the playback cursor matches the sound. Before, chops landed up to about 20 ms late, which could cut off the start of a hit.
- Signalsmith loops and ping-pong no longer stutter at the loop point. Before, each pass skipped the end of the loop and repeated a short piece of its start.
- Slices made with lazy chop now follow the settings of the sample they were cut from. Before, in a session with several samples, they could take another sample's settings, so changes like turning 1SHOT back on had no effect.
- The standalone app no longer shrinks back to 100% size, cutting off the UI, when you move its window at a larger UI scale (#54).

## [0.17.0] - 2026-10-06

### Added
- REX2 (`.rx2`) loop support (#52, contributed by [@cadecomposer](https://github.com/cadecomposer)): drop a `.rx2` file and Intersect loads the loop with every slice from the file already created, and the loop's tempo becomes that sample's BPM (stretch stays off). Slices keep their REX tails, so they ring out naturally at slower tempos. `.rx2` files also preview in the file browser and work in multi-sample sessions and presets. Decoding uses the [VelociLoops](https://github.com/kunitoki/VelociLoops) library.
- MIDI export (#52, contributed by [@cadecomposer](https://github.com/cadecomposer)): each sample in the sample lane has a new **MIDI** button, next to **STEMS**. Drag it into your DAW to drop a MIDI clip that plays that sample's slices in order, or click it to save a `.mid` file. REX2 loops export with their original groove.

### Changed
- Every sample in a session now keeps its own settings. Changing BPM, pitch, algorithm, envelope, filter, gain or playback on the `SAMPLE` tab only affects the selected sample; before, those settings were shared by all samples in the session. Projects and presets saved with earlier versions load and sound exactly as before. New samples start at the default settings, and stems start with the settings of the sample they were split from.
- `VOICES` moved to the bottom row of the signal chain, next to `SLICES` and `ROOT`, since it applies to the whole plugin.
- Sample settings can no longer be automated from your DAW (`VOICES` and UI scale still can). Automation for each sample's settings is planned.
- The file browser's search status bar ("Searching…", "Showing the first … matches") is now accent-coloured so it stands out from the file list.

## [0.16.0] - 2026-09-21

### Added
- Built-in presets (#47): the new `SAVE` button in the header saves the whole kit (samples, slices and all settings) straight into your preset library and opens it in the browser with the name ready to type. Load a preset by double-clicking it or dropping it on the sample lane; loading can be undone. Right-click a preset to rename it or to export a copy, optionally with the audio embedded so a single file can be shared. Presets live in a `presets` folder next to your themes, and you can add your own presets folder in **SET → Presets**.
- Previewing in the file browser: selecting a file shows its waveform, length and format and plays it (turn `AUTO` off to only play on demand). `Space` plays or pauses, `→` restarts from the top, and the preview has its own volume.
- The file browser remembers the folder you were in and lists your recent folders, plus Home, Desktop, Documents, Music and Downloads.
- The folder button next to the browser's path opens files or a folder with your system's file dialog.
- Windows ARM64 and Linux ARM64 (aarch64) builds. Stem separation works on both with a CPU runtime, downloaded from **SET → Stem Separation → ONNX Runtime** like on other platforms.

### Changed
- The FILES browser is now a full view that takes over the editing area instead of a narrow side panel, so file names fit and the whole plugin can render larger on small screens. Files show their length and sample rate, and columns can be sorted.
- Double-clicking a file in the browser adds it to the kit; `Shift` + double-click (or `Shift` + `Return`) replaces the kit instead. Both can be undone.
- On Wayland, the notice under the waveform now says drag-and-drop *may* be unavailable, since it works in some setups.
- The Home icon in the file browser is now solid, like the folder icons.

### Fixed
- Right-click menus in the file browser (such as **Add Bookmark**) now open at the mouse pointer instead of off to the side.

## [0.15.4] - 2026-07-25

### Added
- The FILES browser has a search mode: click the magnifier in the path bar and type to find matching files and folders across the current folder and all of its subfolders. Matching is case-insensitive and partial, each result shows its file name (hover to see the full path), and clearing the search or switching the magnifier off returns to normal browsing.

### Changed
- The signal chain bar's sample-wide parameter scope is now labelled `SAMPLE` instead of `GLOBAL` (in both the collapsed tab and the expanded strip).

## [0.15.3] - 2026-07-23

### Added
- Keyboard shortcuts Ctrl/Cmd + = and Ctrl/Cmd + - step the UI scale up and down.

### Fixed
- The SET settings menu and SET BPM menu now open reliably in Windows hosts such as REAPER at UI scales other than 1.0, and opening a menu no longer slowly grows the plugin window (#41).
- The interface now renders at the largest scale that fully fits the current display, so the right side is no longer cut off at high UI scales or with the FILES browser open; the SET menu shows the fitted scale when it differs from the chosen one.
- Toggling the FILES browser no longer changes the window height by a small amount.
- The right side of the interface is no longer cut off in Ableton Live with "Auto-Scale Plugin Window" disabled on high-DPI displays (JUCE 8.0.14).

## [0.15.2] - 2026-07-13

### Changed
- Documented Flatpak DAW library-path settings for CUDA ONNX Runtime bundles when hosted plugins cannot load CUDA provider libraries.
- Replaced the single-page README with a slim landing page plus a full documentation site at <https://tucktuckg00se.github.io/INTERSECT/> covering installation, workflow, interface, controls reference, NRPN routing, themes, and building from source.
- Expanded the documentation site with a Getting Started walkthrough, a Stem Separation walkthrough, a Troubleshooting / FAQ page, a complete parameter reference, a settings-file reference, and a changelog page. Rewrote the Themes page with the full `.intersectstyle` colour-key reference and a sample template. Filled in missing parameter ranges in the Controls reference and added a master/global controls section.
- Restyled the documentation site with a custom colour scheme that matches the `oc.intersectstyle` plugin theme (Open Color palette), and switched the body typeface to Inter to match the plugin.
- Fixed cross-page links in the documentation site that were missing the `/INTERSECT/` base URL.

### Fixed
- Sample browser path text now follows the active theme immediately on plugin open and when switching themes.
- Slices triggered via MIDI now start at their exact requested time. Previously every trigger was rounded to the start of the host's audio buffer, so repeated triggers drifted by several milliseconds each — most noticeable at larger buffer sizes and with 1SHOT playback ([#40](https://github.com/tucktuckg00se/INTERSECT/issues/40)).
- Short MIDI notes that start and end within a single audio buffer now play; previously they were silent.
- Lazy chop boundaries are now placed at the exact moment the key is pressed instead of snapping to the start of the audio buffer.

## [0.15.1] - 2026-06-10

### Changed
- Updated the JUCE submodule from the previous 8.0.12-based pin to the stable 8.0.13 release.

### Fixed
- Restored plugin UI rendering under Wine via the upstream JUCE 8.0.13 Wine functionality fix.

## [0.15.0] - 2026-05-12

### Added
- Built-in sample browser side panel: toggle with the new FILES button in the header to navigate your file system, bookmark folders, browse with back/forward/up/refresh, and drag or double-click audio files into the waveform. Browser visibility and bookmarks are saved with your user settings.

### Changed
- Replaced the LOAD and APPEND buttons in the header with a single FILES toggle that opens the new browser panel
- Sample name and status text in the header is now centered, and warning text follows the active theme's warning color instead of a hard-coded orange

### Fixed
- Wayland drag-and-drop fallback hint on the empty waveform now auto-hides after a few seconds instead of staying on screen indefinitely
- Dropping non-audio files onto the waveform no longer attempts to load them
- Browser bookmark right-click menu now appears under the cursor at every UI scale

## [0.14.0] - 2026-05-01

### Added
- GPU-accelerated stem separation via downloadable ONNX Runtime bundles. Open SET > Stem Separation > ONNX Runtime and pick NVIDIA CUDA 12 or 13 / AMD MIGraphX on Linux, DirectML on Windows, or CoreML on macOS. Bundles download into your user data folder; restart Intersect after install to use the new runtime.

### Changed
- Updated the ONNX Runtime this build targets to 1.24.2 on Windows and Linux; macOS stays on 1.23.2 for x64 support.
- On Intel macs, the stem separation panel now clearly shows that stem separation is not available instead of failing on START.

### Fixed
- GPU stem separation errors now display in the header status bar instead of silently doing nothing.
- ONNX Runtime and stem model downloads no longer do completion work on the audio thread, removing a potential source of audio dropouts during downloads.

## [0.13.0] - 2026-04-15

### Added
- Multi-sample sessions with APPEND loading, a dedicated sample lane, sample reordering, and sample deletion
- Stem separation powered by BS-RoFormer: split any sample into vocals and instrumental via the STEM panel

### Changed
- Sample lane colors now run opposite the slice palette, labels truncate cleanly, and slice/sample lane blocks use a simpler filled style
- Stem export now shows a `CANCEL` button while separation is running, and header status text copies warning/error messages instead of opening sample load dialogs

### Fixed
- Restoring multi-sample projects and undoing back to an empty session no longer leaves stale sample data loaded
- Stem export now opens reliably from the sample lane, warning banners clear automatically, and copied release builds bundle the ONNX Runtime files they need
- Hosted VST3 stem separation is now more stable in Ableton Live and REAPER on Windows by forcing Intersect to use its bundled ONNX Runtime instead of incompatible DAW-loaded versions

## [0.12.4] - 2026-04-12

### Added
- Middle C octave convention setting in the SET menu: choose C3, C4, or C5 to match your DAW's note naming (saved globally, does not affect stored MIDI data)

### Fixed
- RESEQ no longer collapses note-range slices to single notes; ranges and root note offsets are preserved, and slices are packed without overlaps
- Warning now appears when creating or resequencing slices past the MIDI note limit, showing which slices are affected
- Auto chop no longer freezes the UI on large samples; transient analysis now runs in the background with responsive slider controls

## [0.12.3] - 2026-04-11

### Changed
- Standalone builds now let you set the transport BPM from the Audio/MIDI settings dialog

## [0.12.2] - 2026-04-04

### Changed
- Improved internal stability and maintenance in the waveform, slice, and signal-chain editor code

### Fixed
- Reopened projects now keep sample speed and pitch consistent when the project sample rate differs from the sample file

## [0.12.1] - 2026-04-01

### Changed
- Empty sample states now use clearer loading instructions, and Linux Wayland/XWayland sessions no longer suggest drag-and-drop when it is unavailable

### Fixed
- Linux builds now load MP3 files through Intersect's sample browser

## [0.12.0] - 2026-04-01

### Added
- Loop crossfade (FADE) parameter — smooths loop and ping-pong seams with equal-power crossfading, adjustable from 0–100% of the slice length
- Fade region overlay and crossfade source cursor in the waveform view
- Repitch MODE parameter with Linear and Cubic options for higher-quality Repitch playback
- Slice note ranges with `NOTE`/`RANGE` switching plus per-slice `LOW`, `HIGH`, and `ROOT` note controls for chromatic trigger zones and transposition

### Changed
- Gain control moved from the Playback module to the Amp module in the signal chain
- Renamed internal code to match UI labels: "Time/Pitch" and "Playback" modules, "Settings" button
- Loop points now use dedicated waveform handles

### Fixed
- Header action buttons now use theme-coloured outlines, and OFF states in light themes are easier to read
- Bungee algorithm no longer produces loud static when Grain is set to Smooth
- Fade overlay now updates immediately when changing global crossfade, loop mode, or reverse settings
- Loop fade cursors now appear on the first loop or ping-pong seam, and saved projects once again restore their linked sample path correctly
- Context-bar note editing no longer flips single-note slices into range mode while dragging, and note names now stay read-only beside the numeric controls

## [0.11.0] - 2026-03-31
### Added
- Filter drive asymmetry (ASYM) parameter — biases the drive waveshaper to add even-harmonic saturation for more tonal variety
- "Buy Me a Coffee" sponsor link in the Settings menu

### Changed
- Stretch algorithm renamed to "Signalsmith" in the algorithm selector
- Signal chain modules use consistent cell sizing and alignment across all rows
- Auto Chop controls (SENS, MIN, DIV) now use drag-to-edit cells with double-click text entry
- Transient detection uses spectral flux analysis — SENS controls detection threshold (0–100), MIN controls minimum slice length in ms
- Action tooltips are shorter, and RESEQ now has a Shift+R shortcut

### Fixed
- Crash when quitting certain DAWs on macOS (e.g. Cubase, Live) caused by typeface cleanup during static destruction
- Filter row 2 cells no longer drift out of alignment with row 1
- Filter key tracking now scales musically across the keyboard (previously over-tracked upward and under-tracked downward)
- Filter resonance response is more evenly distributed across the knob range
- Filter cutoff automation in the DAW now follows a logarithmic curve matching how we hear pitch
- Slice numbers no longer drift outside their region when zoomed out with many slices
- Signal chain background color is now consistent between global and slice tabs
- Auto Chop transient markers now land at the true onset instead of slightly after
- Undo now restores the pre-drag value in one step instead of stepping through intermediate values
- Global parameter changes (BPM, pitch, filter, etc.) are now undoable
- Root note changes are now undoable
- Undo no longer couples unrelated slice and global parameter changes

### Removed
- Removed unused SliceControlBar and SettingsPanel source files

## [0.10.0] - 2026-03-20
### Added
- Multimode filter with per-voice processing (type, slope, cutoff, resonance, drive, key tracking, filter ADSR envelope)
- New bundled colour themes
- RESEQ action to re-sequence MIDI notes across slices (v0.10.9)

### Changed
- Tightened envelope timing controls (attack/decay/release ranges)
- Renamed signal chain modules; moved MUTE to row 2 (v0.10.5)
- Refined popup menus and parameter editing (v0.10.2)
- Simplified signal chain UI and adjusted theme colours (v0.10.2)
- Switched voice mixing to block render paths (v0.10.7)

### Fixed
- AU cold open failure on older macOS (v0.10.10, issue #13)
- Bungee loop buzzing with unbounded phase model (v0.10.8)
- Ping-pong direction tracking for stretch engines (v0.10.8)
- Stretch engine seam resets replaced with exact virtual loop feeding (v0.10.8)
- Sample restore timeline drift (v0.10.6)
- Global SET BPM now uses selected slice range (v0.10.4)
- Text editor Enter-key crash — async teardown regression (v0.10.3)
- Text-entry crash fix restored after GUI rewrite (v0.10.1)
- Duplicate MIDI notes on slice creation (v0.10.9)
- Clang/GCC build compatibility for juce::File assignment (v0.10.7)
- State restore and real-time safety hardening (v0.10.7)

## [0.9.0] - 2026-02-28
### Added
- NRPN MIDI controller routing
- SET popup for BPM/pitch assignment
- .aif file extension support (v0.9.1)
- Auto-detect plugin version from git tag (v0.9.2)

### Fixed
- Text editor use-after-free crash (v0.9.3)
- FontOptions constructor compatibility (v0.9.2)
- Windows CI version string parsing (bash shell fix)

## [0.8.0] - 2026-02-18
### Added
- Filled waveform rendering with peak mipmaps
- Theme-aware slice UI and colour palette
- One-shot (1SHOT) playback mode (v0.8.7)
- Output safety clamp and NaN/Inf guard (v0.8.5)
- macOS Intel x64 build (v0.8.4)
- Button tooltips and keyboard shortcuts (v0.8.3)
- Async sample loading with tune controls (v0.8.8)
- Live slice drag preview and smart repaint scheduling (v0.8.10)
- Shift+key shortcuts and overlay hint system (v0.8.14)
- Lazy chop real-time slice placement (v0.8.11)
- Pitch range extended from ±24 to ±48 semitones (v0.8.12)

### Changed
- Merged pingPong + loop into 3-way loop mode (v0.8.1)
- Removed WSOLA algorithm; renamed DAW parameters (v0.8.6)
- Follow MIDI now works during lazy chop (v0.8.6)
- STRETCH control moved to row 1 (v0.8.7)
- HeaderBar always visible (v0.8.11)

### Fixed
- Null pointer crash on sample load (v0.8.2)
- macOS release build failures (v0.8.9)
- MIDI note collision on slice split (v0.8.13)
- Redo functionality (v0.8.3)
- MIDI All Notes Off / All Sound Off handling (v0.8.7)
- Click-to-cycle parameter choices (v0.8.2)

## [0.7.0] - 2026-02-17
### Added
- Theme-aware slice colour palette (v0.7.1)
- `.intersectstyle` theme file extension (v0.7.1)

### Changed
- Repository flattened to single-project structure
- Theme colour naming standardized
- Release zip naming updated

### Fixed
- Undo state restoration
- Button theming (v0.7.1)

## [0.6.0] - 2026-02-17
### Added
- Auto-chop with transient detection
- Undo/redo system

### Changed
- Auto-chop panel redesigned with sensitivity slider (v0.6.1)

### Fixed
- Transient detection accuracy (v0.6.1)

## [0.5.0] - 2026-02-17
### Added
- Multi-output bus routing
- Reverse (REV) playback mode
- Multi-slice simultaneous triggering
- Voice count display
- Sub-sample zoom waveform rendering (v0.5.2)

### Changed
- Wider plugin window

### Fixed
- Bungee ping-pong playback (v0.5.1)
- Lazy chop preview in multi-output mode (v0.5.2)
- Sample replace crash (v0.5.1)

## [0.4.0] - 2026-02-16
### Added
- Gain parameter
- Release tail control
- Ping-pong mode for all stretch algorithms

### Fixed
- Blank-space drag behaviour (v0.4.1)
- Button overflow in narrow layouts (v0.4.1)
- Bungee ping-pong audio pop (v0.4.1)
- Sample relink after file move

## [0.3.0] - 2026-02-15
### Changed
- Improved font rendering sharpness
- Enlarged UI fonts and controls
- SliceLane visually separated from waveform
- SliceControlBar layout reorganized

## [0.2.0] - 2026-02-15
### Added
- Lazy chop with time-stretch preview
- Path-based sample state restoration
- Missing sample relink dialog

### Fixed
- Button ordering in action panel

## [0.1.0] - 2026-02-15
### Added
- VST3, AU, and Standalone audio sampler plugin
- Sample loading via drag-and-drop (WAV, OGG, AIFF, FLAC, MP3)
- Manual slice creation with per-slice MIDI note assignment
- Per-slice parameter control with lock/inherit system
- Signalsmith Stretch and Bungee time/pitch processing
- WSOLA stretch algorithm
- ADSR envelope per voice
- Mute groups
- Waveform display with scroll, zoom, and cursor-anchored zoom
- Lazy chop with preview highlight
- YAML theme support with IBM Plex Sans font
- LOAD button and draw preview mode
- Root note control and UI scale persistence
- Cross-platform CI/CD release workflow (Windows, macOS, Linux)
