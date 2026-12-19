---
title: Parameter reference
nav_order: 9
description: "Every parameter INTERSECT gives your DAW, per sample and for the whole plugin: name, ID, range, default, units."
---

# Parameter reference

Your DAW can automate two kinds of parameters:

- **Per sample:** `Sample 1` to `Sample 16`, each with the settings of its `SAMPLE` tab. See [Automate a sample]({{ site.baseurl }}{% link workflow-basics.md %}#automate-a-sample-from-your-daw) for how they behave.
- **Plugin level:** `maxVoices` and `uiScale`.

For UI-only controls (NRPN settings, theme, scale, file-browser bookmarks and audition settings), see the [Settings file]({{ site.baseurl }}{% link settings-file.md %}) page — those persist in `settings.yaml`, not the plugin state.

The sample-level tables below describe the settings on the `SAMPLE` tab. Ranges, defaults and units are the same for the per-sample parameters. The **Automation** column is the end of their ID: sample 3's pitch is `sample3_pitch`, listed as `Sample 3 Pitch`.

The `default...` IDs belong to **legacy, non-automatable** parameters: before sample settings were per sample, these held one shared set for the whole session. They stay registered so older projects load, and their values are copied into every sample of such a project. The `SLICE` tab overrides any of these per slice; slice overrides are stored in the saved session.

## Time & pitch

| ID | Automation | Label | Type | Range | Default | Units |
| --- | --- | --- | --- | --- | --- | --- |
| `defaultBpm` | `bpm` | Sample BPM | float | 20 to 999 | 120 | BPM |
| `defaultPitch` | `pitch` | Sample Pitch | float | −48 to +48 | 0 | semitones |
| `defaultCentsDetune` | `tune` | Sample Cents Detune | float | −100 to +100 | 0 | cents |
| `defaultAlgorithm` | `algorithm` | Sample Algorithm | choice | `Repitch` / `Signalsmith` / `Bungee` | `Repitch` | — |
| `defaultRepitchMode` | `repitchMode` | Sample Repitch Mode | choice | `Linear` / `Cubic` | `Linear` | — |
| `defaultStretchEnabled` | `stretch` | Sample Stretch | bool | off / on | off | — |
| `defaultTonality` | `tonality` | Sample Tonality | float | 0 to 8000 | 0 | Hz |
| `defaultFormant` | `formant` | Sample Formant | float | −24 to +24 | 0 | semitones |
| `defaultFormantComp` | `formantComp` | Sample Formant Comp | bool | off / on | off | — |
| `defaultGrainMode` | `grain` | Sample Grain Mode | choice | `Fast` / `Normal` / `Smooth` | `Normal` | — |

## Amp envelope & gain

| ID | Automation | Label | Type | Range | Default | Units |
| --- | --- | --- | --- | --- | --- | --- |
| `defaultAttack` | `attack` | Sample Attack | float | 0 to 1000 | 5 | ms |
| `defaultDecay` | `decay` | Sample Decay | float | 0 to 5000 | 100 | ms |
| `defaultSustain` | `sustain` | Sample Sustain | float | 0 to 100 | 100 | % |
| `defaultRelease` | `release` | Sample Release | float | 0 to 5000 | 20 | ms |
| `masterVolume` | `gain` | Sample gain (`GAIN`) | float | −100 to +24 | 0 | dB |

## Filter

| ID | Automation | Label | Type | Range | Default | Units |
| --- | --- | --- | --- | --- | --- | --- |
| `defaultFilterEnabled` | `filter` | Filter Enabled | bool | off / on | off | — |
| `defaultFilterType` | `filterType` | Filter Type | choice | `LP` / `HP` / `BP` / `NT` | `LP` | — |
| `defaultFilterSlope` | `filterSlope` | Filter Slope | choice | `12dB` / `24dB` | `12dB` | dB/oct |
| `defaultFilterCutoff` | `filterCutoff` | Filter Cutoff | float | 20 to 20000 (log-skewed at 1 kHz) | 8200 | Hz |
| `defaultFilterReso` | `filterReso` | Filter Resonance | float | 0 to 100 | 0 | % |
| `defaultFilterDrive` | `filterDrive` | Filter Drive | float | 0 to 100 | 0 | dB |
| `defaultFilterAsym` | `filterAsym` | Filter Drive Asymmetry | float | 0 to 100 | 0 | % |
| `defaultFilterKeyTrack` | `filterKey` | Filter Key Track | float | 0 to 100 | 0 | % |
| `defaultFilterEnvAttack` | `filterAttack` | Filter Env Attack | float | 0 to 10000 | 0 | ms |
| `defaultFilterEnvDecay` | `filterDecay` | Filter Env Decay | float | 0 to 10000 | 0 | ms |
| `defaultFilterEnvSustain` | `filterSustain` | Filter Env Sustain | float | 0 to 100 | 100 | % |
| `defaultFilterEnvRelease` | `filterRelease` | Filter Env Release | float | 0 to 10000 | 0 | ms |
| `defaultFilterEnvAmount` | `filterAmount` | Filter Env Amount | float | −96 to +96 | 0 | semitones |

## Playback & mute

| ID | Automation | Label | Type | Range | Default | Units |
| --- | --- | --- | --- | --- | --- | --- |
| `defaultReverse` | `reverse` | Sample Reverse | bool | off / on | off | — |
| `defaultLoop` | `loop` | Sample Loop Mode | choice | `Off` / `Loop` / `Ping-Pong` | `Off` | — |
| `defaultCrossfade` | `fade` | Sample Crossfade | float | 0 to 100 | 0 | % |
| `defaultOneShot` | `oneShot` | Sample One Shot | bool | off / on | off | — |
| `defaultReleaseTail` | `tail` | Sample Release Tail | bool | off / on | off | — |
| `defaultMuteGroup` | `muteGroup` | Sample Mute Group | int | 0 to 32 (0 = off) | 0 | group |

`OUT` on the `SAMPLE` tab (output 1 to 16, default 1) is newer than the legacy parameters, so it has no ID.

## Plugin level (automatable)

| ID | Label | Type | Range | Default | Units |
| --- | --- | --- | --- | --- | --- |
| `maxVoices` | Max Voices | int | 1 to 31 | 16 | voices |
| `uiScale` | UI Scale | float | 0.5 to 3.0 (step 0.25) | 1.0 | × |

## Notes

- **Slice settings and `OUT` aren't automatable.** They're stored in the session state.
- **`maxVoices` tops out at 31.** The 32nd voice is reserved for the preview voice used by sample auditioning and lazy chop.
- **Cutoff, gain and the envelope times aren't spread evenly** over the parameter's travel: half way is 1 kHz for the cutoff, −12 dB for the gain, 100 ms for the amp attack, 500 ms for its decay and release, and 1 s for the filter envelope's times.
- **`defaultFilterEnvAmount` is in semitones**, not Hz, so `+12` means the envelope can push cutoff up by one octave regardless of the base cutoff.
- **The Signalsmith algorithm** was historically called "Stretch" internally. The UI and APVTS choice list use `Signalsmith`.
