---
title: Controls and shortcuts
nav_order: 5
description: "Every button, parameter, gesture, and keyboard shortcut in the Intersect editor."
---

# Controls and shortcuts reference

## Header bar

| Control | Function | Notes |
| --- | --- | --- |
| Status text | Copy warning/error message | Only active when a warning or error is being shown |
| `UNDO / REDO` | History navigation | Buttons in the header |
| `PANIC` | Kill active voices immediately | Also stops lazy chop |
| `FILES` | Open or close the file browser | See [File browser]({{ site.baseurl }}{% link interface.md %}#file-browser) |
| `SAVE` | Save the kit to your preset library | See [Presets]({{ site.baseurl }}{% link presets.md %}) |
| `SET` | Opens the settings view: General (scale, theme, middle C, version and support links), MIDI (NRPN), Files (default folder), Presets, Stems (models, ONNX Runtime) | See [NRPN MIDI routing]({{ site.baseurl }}{% link nrpn-midi.md %}#set-button--nrpn-settings) and the [Settings file]({{ site.baseurl }}{% link settings-file.md %}) reference for what gets persisted |

## Signal chain bar

### Context bar

| Control | Function | Notes |
| --- | --- | --- |
| `SLICES` | Slice count | Always visible on the right side of the context bar |
| Sample `ROOT` | Root note for new slices | Always visible on the right side of the context bar; editable only before any slices exist |
| `VOICES` | Max playable voices for the whole plugin | Always visible on the right side of the context bar. `1` to `31` (voice 32 is reserved for the preview voice) |

### Time/Pitch module

| Control | Function | Notes |
| --- | --- | --- |
| `BPM` | Tempo reference | `20` to `999` |
| `SET BPM` | Calculate BPM from a duration: enter the length, check the BPM it gives, then `SET` | `BAR`: bars of any time signature; `NOTE`: any 1/N note (1/6 = quarter-note triplet) |
| `PITCH` | Semitone shift | `-48` to `+48 st` |
| `TUNE` | Fine detune | `-100` to `+100 ct` |
| `ALGO` | Playback algorithm | `Repitch`, `Signalsmith`, `Bungee` |
| `MODE` | Repitch interpolation mode | `Repitch` only: `Linear` or `Cubic` |
| `TONAL` | Tonality limit | Signalsmith only |
| `FMNT` | Formant shift | Signalsmith only |
| `FMNT C` | Formant compensation | Signalsmith only |
| `GRAIN` | Grain mode | Bungee only: `Fast`, `Normal`, `Smooth` |
| `STRETCH` | Tempo-sync stretch toggle | Works with the selected algorithm |

Time/Pitch notes:
- When `ALGO=Repitch` and `STRETCH=ON`, `PITCH` and `TUNE` become BPM-derived read-only displays.
- In `SLICE` mode, the context row also exposes the selected slice's `NOTE`/`RANGE` mapping.

### Slice context row

| Control | Function | Notes |
| --- | --- | --- |
| `NOTE / RANGE` | Switch between single-note and note-range triggering | Slice-only, shown in the context bar |
| `NOTE` | Single trigger note | Shown only in note mode; drag to edit |
| `LOW` | Lowest note in the trigger range | Shown only in range mode |
| `HIGH` | Highest note in the trigger range | Shown only in range mode |
| `ROOT` | Transposition and filter key-track reference note for the slice | Shown only in range mode |
| Note name text | Read-only pitch name display | Appears after the numeric field(s) and is not draggable |
| `MEMBERS` | Which group members the slice plays | Group slices only. Shows the members' numbers, then `group mix` or `own` (lit). Click for the list: untick `Group mix` to give the slice its own members (tick it to go back), `UNMUTE ALL`, and an `M` per member that mutes it in this slice only |

### Filter module

| Control | Function | Notes |
| --- | --- | --- |
| `ON` | Enable/disable the filter | Per-voice filter toggle |
| `TYPE` | Filter mode | `LP`, `HP`, `BP`, `NT` |
| `SLOPE` | Filter steepness | `12 dB` or `24 dB` |
| `CUT` | Base cutoff frequency | `20 Hz – 20 kHz`, log-skewed at 1 kHz |
| `RESO` | Resonance amount | `0–100%`. Higher values emphasize the cutoff region |
| `DRIVE` | Pre-filter saturation | `0–100 dB`. Adds harmonics before filtering |
| `ASYM` | Drive asymmetry | `0–100%`. Biases waveshaper toward even harmonics for a warmer tone |
| `KEY` | Key tracking amount | `0–100%`, relative to the slice/root note mapping |
| `ATK / DEC / SUS / REL` | Filter envelope shape | A/D/R `0–10000 ms`, S `0–100%`. Separate from the amp envelope |
| `AMT` | Filter envelope depth | `−96 to +96 st`. Bipolar semitone offset applied to cutoff |

Filter notes:
- Start with `ON`, `TYPE=LP`, modest `RESO`, and a lower `CUT` to hear the filter clearly.
- Raise `DRIVE` if you want a dirtier or more aggressive tone before the filter stage. Add `ASYM` to bias the saturation toward even harmonics for a warmer, tube-like character.
- Use `KEY` when you want higher MIDI notes to sound brighter and lower notes darker. In slice range mode, the filter tracks from that slice's `ROOT` note.
- Use positive `AMT` for a classic opening filter envelope and negative `AMT` for an inverted sweep.
- `AMT` is in semitones because it controls octave-style movement of cutoff. `+12 st` doubles the cutoff, `-12 st` halves it.
- On the `SAMPLE` tab, `CUT`, `RESO`, `DRIVE`, `ASYM` and `AMT` move notes that are already playing, and so do `PITCH`, `TUNE` and `GAIN`. Everything else applies from the next note.

### Amp module

| Control | Function | Notes |
| --- | --- | --- |
| `ATK / DEC / SUS / REL` | Amp envelope | ATK `0–1000 ms`, DEC/REL `0–5000 ms`, SUS `0–100%` |
| `TAIL` | What happens at the end of the slice | `OFF` stops there. `ON` lets a released note ring on past it. `END` [plays on to the end of the sample]({{ site.baseurl }}{% link workflow-basics.md %}#play-on-to-the-end-of-the-sample) |
| `GAIN` | Volume of the sample (or slice) | `−100` to `+24 dB` |

### Playback module

| Control | Function | Notes |
| --- | --- | --- |
| `REV` | Reverse playback | Toggle |
| `LOOP` | Loop mode | `OFF`, `LOOP`, `PP` |
| `FADE` | Loop crossfade amount | Active when `LOOP` is `LOOP` or `PP` |
| `MUTE` | Mute group | `0–32`, `0` = off. Voices in the same group choke each other |
| `1SHOT` | One-shot playback | Ignores note-off until the slice ends (with `TAIL` on `END`, until the sample ends) |
| `OUT` | Output bus | `1` to `16`. On the `SAMPLE` tab it covers every slice that doesn't have its own |

## Plugin-level controls

These apply to the whole plugin, not to one sample. Your DAW can automate them, and [each sample's settings]({{ site.baseurl }}{% link workflow-basics.md %}#automate-a-sample-from-your-daw) too. See the [Parameter reference]({{ site.baseurl }}{% link parameter-reference.md %}) for the full list.

| Parameter | Function | Range / values |
| --- | --- | --- |
| `maxVoices` | Active voice limit (same as `VOICES` above) | `1` to `31` |
| `uiScale` | Editor scaling factor | `0.5` to `3.0`, step `0.25`. Edit via **SET → General → UI scale** (`−` / `+`). |

## Action bar

![The action bar: ADD, LAZY, AUTO, COPY, DEL, ZX, FM and RESEQ]({{ site.baseurl }}/assets/images/controls-action-bar.png)
*The action bar.*

| Button | Function |
| --- | --- |
| `ADD` | Toggle draw-slice mode: drag on the waveform to create a slice, or double-click a sample to make one slice of all of it |
| `LAZY` / `STOP` | Start/stop real-time lazy chopping |
| `AUTO` | Open Auto Chop panel for the selected slice (prompts you to select a slice first if none is selected) |
| `COPY` | Duplicate selected slice |
| `DEL` | Delete the selected slice, or the selected sample when the sample lane was the last thing clicked (asks first; `Shift`-click skips the question) |
| `ZX` | Snap edits to nearest zero crossing |
| `FM` | Follow MIDI (auto-select played slice) |
| `RESEQ` | Resequence MIDI note assignments (opens a strip right above the action bar with `BY POSITION` and `AS CREATED`) |

## Auto chop panel

Requires a selected slice before opening.

All three parameter cells support drag-to-edit (drag up/down) and double-click text entry.

| Control | Function |
| --- | --- |
| `SENS` | Transient detection threshold (`0–100%`) with live marker preview |
| `MIN` | Minimum slice length (`20–500 ms`) — suppresses transients too close together |
| `SPLIT TRANSIENTS` | Split selected slice at detected transients |
| `DIV` | Equal split count (`2–128`) |
| `SPLIT EQUAL` | Split selected slice into equal divisions |
| `CANCEL` | Close panel without applying |

## Waveform and mouse gestures

| Gesture | Result |
| --- | --- |
| Drag-and-drop file | Load sample session |
| Drag-and-drop file onto loaded session | Append to current session |
| Click sample in sample lane | Select sample |
| Drag sample in sample lane | Reorder session samples |
| Drag a sample's `MIDI` button | Drop a MIDI clip of that sample's slices into your DAW |
| Click a sample's `MIDI` button | Save that sample's slices as a `.mid` file |
| Drag a sample's `AUDIO` button | Drop the sample's audio file into your DAW or a folder (a group: each unmuted member's own file) |
| Click a sample's `AUDIO` button | Save a copy of the sample's audio (a group: its members' files, into a new folder) |
| Drag a sample's `SLICES` button | Drop one WAV per slice into your DAW or sampler (a group: one per member each slice plays) |
| Click a sample's `SLICES` button | Save one WAV per slice into a new folder (a group: one per member each slice plays) |
| Right-click a sample or group in the sample lane | Menu: `Slice whole sample`, `Group with...`, `Add to group`, `Duplicate sample`, `Remove...`; for a group `Slice whole group`, `Add sample...`, `Mix...`, `Remove from group`, `Duplicate as separate sample`, `Ungroup`, `Remove group...` |
| Click a slice's block in the slice lane | Select slice |
| Drag a slice's block in the slice lane | Move that slice |
| `Shift` + drag a slice's block out of the slice lane | Drop that slice as a WAV into your DAW or sampler (a group's slice: one per member it plays) |
| Click empty waveform in `ADD` mode | Begin draw-slice gesture |
| Drag `S` / `E` edge handles | Resize selected slice |
| Drag inside selected slice | Move slice |
| `Ctrl` + drag selected slice | Duplicate slice to new position |
| `Alt` + drag waveform | Temporary draw-slice gesture |
| Press `ADD` / `Shift + A` | Enters draw mode and shows an on-waveform hint |
| `Shift` + click waveform | Preview from clicked sample position (in a group: the group's mix, stopping at the group's end) |
| `+ GROUP` (point at a sample in the waveform) | Group this sample with others of the same length |
| `+ ADD SAMPLE` (under a group's lanes) | Add samples of the same length to the group |
| Click a lane header's `M` | Mute that sample in the whole group |
| Point at a lane header | Open it: name, level, `x` (remove from the group), `...` (menu) |
| Drag a lane header's level / double-click it | Set the sample's level in the group / reset it to 0 dB |
| Right-click a lane header, or click its `...` | Menu: `Mute`, `Mix...`, `Output`, `Duplicate as separate sample`, `Remove from group` |
| Click an `M` inside the selected group slice | Mute that sample in this slice only (the slice gets its own members) |
| Mouse wheel | Cursor-anchored zoom |
| `Shift` + mouse wheel | Horizontal scroll |
| Middle-button drag | Combined horizontal scroll + vertical zoom |
| Drag in time / zoom bar | Horizontal drag scrolls, vertical drag zooms |

## Keyboard shortcuts

| Shortcut | Action |
| --- | --- |
| `Ctrl/Cmd + Z` | Undo |
| `Ctrl/Cmd + Shift + Z` | Redo |
| `Ctrl/Cmd + =` | UI scale up (0.25 steps) |
| `Ctrl/Cmd + -` | UI scale down (0.25 steps) |
| `Shift + A` | Toggle `ADD` mode |
| `Shift + Z` | Toggle `LAZY` / `STOP` |
| `Shift + C` | Toggle Auto Chop panel |
| `Shift + D` | Duplicate selected slice |
| `Delete` / `Backspace` | Delete selected slice, or selected sample when the sample lane was the last thing clicked (asks first; add `Shift` to skip the question) |
| `Shift + X` | Toggle `ZX` |
| `Shift + F` | Toggle `FM` |
| `Right Arrow` or `Tab` | Select next slice |
| `Left Arrow` or `Shift + Tab` | Select previous slice |
| `Esc` | Close Auto Chop panel |
| `Ctrl/Cmd + V` | Import the link on the clipboard (see [Import from URL]({{ site.baseurl }}{% link interface.md %}#import-from-url)) |

In a right-click menu (and the STEMS `MODE` menu):

| Key | Action |
| --- | --- |
| `Up` / `Down` | Move through the items |
| `Return` | Choose the highlighted item |
| `Right` | Open the highlighted item's list (items with `›`) |
| `Left` / `Backspace` | Back to the previous list |
| `Esc` | Close the menu |

![A sample's right-click menu: Slice whole sample, Group with (greyed), Add to group, Duplicate sample, and Remove]({{ site.baseurl }}/assets/images/controls-sample-menu.png)
*Right-click a sample in the sample lane for its menu.*

While the file browser is open, the editing shortcuts above are paused and these apply instead:

| Key | Action |
| --- | --- |
| `Up` / `Down` | Move through files (previews them when `AUTO` is on) |
| `Space` | Play / pause the selected file's preview |
| `Right` | Restart the preview from the top (never pauses); on a folder, open it |
| `F2` | Rename the selected preset |
| `Left` / `Backspace` | Up one folder |
| `Return` | Add the selected file(s) to the kit |
| `Shift + Return` | Load the selected file(s), replacing the kit |
| `/` or `Ctrl/Cmd + F` | Search |
| `Esc` | Clear the search, then close the browser |

Single-letter action shortcuts are intentionally unbound so DAW keyboard-MIDI note entry remains available.
