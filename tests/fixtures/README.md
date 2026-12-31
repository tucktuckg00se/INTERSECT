# Saved-state fixtures

`IntersectProcessorTests state` loads every `*.bin` here: it checks that the state is accepted, that its
slices and samples come back (the samples are missing, so they load as placeholders), and that a re-save
loads back to the same bytes. Each `.json` sidecar holds what the test expects; `extract_state.py` writes both.

| Fixture | Layout | Saved with |
|---|---|---|
| `state-v24-ext3.bin` | state v24, extension 3 | v0.12-era build, REAPER project |
| `state-v24-ext6.bin` | state v24, extension 6 (legacy APVTS sample params) | v0.16.0, preset |
| `state-v24-ext7.bin` | state v24, extension 7 | v0.17-era build, REAPER project |
| `state-v24-ext8.bin` | state v24, extension 8 | v0.18-era build, REAPER project |
| `state-v24-ext9.bin` | state v24, extension 9 | v0.21.1 on Windows, with two MP3s and a group |

Not covered yet: extension 5 (v0.13.x) and states before v24 (v0.9 to v0.11).

Adding one:

```bash
python3 tests/fixtures/extract_state.py <file.intersectpreset | project.rpp> tests/fixtures/state-v<N>-ext<M>.bin
```

- Use a file saved by a build whose layout was released. A dev build from before the layout was
  committed may have written a different one.
- The script replaces sample paths and names with `/fixtures/sample-N.*` (`C:\fixtures\` for paths from Windows). Check the `.bin` has no
  other personal text (`strings <file>`) before committing it.
- Every state or extension version bump adds a fixture saved by the previous release.

`audio/` holds half-second MP3s (made with ffmpeg) for `IntersectAudioTests`: 24 and 44.1 kHz, with and
without an Info header, and with a variable bitrate (a short noise, then a sine).

`audio/pulse-*.mp3` are for `Mp3Tests.cpp`: short clicks at known times, so a test can tell to the sample where
a reader starts the sound. One file per kind of MP3: with and without an Info header, variable bitrate, 24 kHz,
an iTunes comment or a VBRI header instead, a big tag (cover art), two tags, two MP3s joined, and one cut off.

`audio/pulse.wav`, `.aiff`, `.flac` and `.ogg` have the same clicks, made with ffmpeg.

`audio/drum-hits.mp3` and `audio/intensity-stereo*.mp3` are for the corrections in `cmake/FixJuceMp3Reader.cmake`.
The WAVs of the same name are what mpg123 makes of them (1.34.1; versions before 1.33.8 get the 24 kHz one wrong).
LAME has no intensity stereo, so `intensity-stereo.mp3` is an ordinary MP3 with that mode switched on in its frame
headers, and `intensity-stereo-24khz.mp3` has a random position written for every band of its right channel.
