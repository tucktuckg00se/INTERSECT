---
title: Themes
nav_order: 11
description: "Author custom .intersectstyle theme files for Intersect — full reference of every colour key, bundled themes, and the file format."
---

# Themes

Intersect loads custom `.intersectstyle` theme files from a per-user themes folder. On first launch it writes default `dark.intersectstyle` and `light.intersectstyle` files there so you always have a working example to copy. Files that are already there are never replaced.

## Where themes live

| OS | Themes folder |
| --- | --- |
| Windows | `%APPDATA%\INTERSECT\themes\` |
| macOS | `~/Library/INTERSECT/themes/` |
| Linux | `~/.config/INTERSECT/themes/` |

Intersect creates this folder automatically on first launch. Themes you save here appear under **Theme** on the **General** page of **SET** in the header bar.

## Quick start

1. Open the themes folder for your OS.
2. Copy `dark.intersectstyle` (or any other file in the folder) and rename it, for example `mytheme.intersectstyle`.
3. Open it in a text editor, change the `name:` value, and edit the colour values.
4. **Restart the plugin.** Themes are read once at startup.
5. Pick your theme in **SET → General → Theme**.

## File format

The theme file is a plain-text, line-oriented format. Each line is either blank, a comment, or a `key: value` pair.

```text
# This is a comment line
name: mytheme
surface0: 060608     # inline comment after two spaces + '#'
```

Rules:
- One setting per line: `key: value`.
- Colours are written as **6-digit hexadecimal RGB**: `RRGGBB`. No leading `#`, no alpha channel.
- Lines starting with `#` are ignored.
- Inline comments must be preceded by a space + `#` (`  # like this`).
- Empty lines are ignored.
- Values may optionally be quoted; quotes are stripped.

If a key is missing, Intersect uses the value from `dark-classic`. You only need to define the keys you want to override — but the bundled themes always include every key so you can see the full picture.

## Colour key reference

The theme file exposes 32 colour keys plus the `name:` field, grouped into five categories.

### Surfaces (6)

Surfaces form the background hierarchy. In dark themes they progress from darkest to lightest; reverse the direction for light themes.

| Key | Where you see it |
| --- | --- |
| `surface0` | Waveform pit (the area behind the rendered waveform) |
| `surface1` | Base application background |
| `surface2` | Buttons and the bars they sit in, popups, menus, dropdowns |
| `surface3` | Lines between buttons |
| `surface4` | Buttons that are on; outlines of boxes and popups |
| `surface5` | Whatever is under the mouse: buttons, menu items |

### Text (3)

Text colours form a contrast ladder from muted to primary.

| Key | Where you see it |
| --- | --- |
| `text0` | Muted/inactive text: disabled buttons, hints, dim labels |
| `text1` | Body text: parameter values, secondary labels |
| `text2` | Primary text: main labels, active text |

### Waveform & accent (2)

| Key | Where you see it |
| --- | --- |
| `waveform` | Audio peak rendering colour |
| `accent` | Text of buttons that are on and of main actions (`START`, `SET`), active tabs, tick boxes, tint of selected rows, draw-slice preview |

### Module colours (5)

Each signal-chain module gets its own header tint. `color5` doubles as the unified alert/lock colour.

| Key | Where you see it |
| --- | --- |
| `color1` | Time/Pitch module header |
| `color2` | Filter module header |
| `color3` | Amp module header |
| `color4` | Playback module header |
| `color5` | Alert/warning state, lock indicator, override marker, preview cursor |

### Slice palette (16)

`slice1` through `slice16` colour individual slice regions in the waveform and slice lane. Slices cycle through the palette in creation order. Pick 16 visually distinct values so adjacent slices don't blur together.

## Sample template

A fully-commented starting file:

```text
# Intersect Custom Theme — minimal template
#
# Themes folder:
#   Windows:  %APPDATA%\INTERSECT\themes\
#   macOS:    ~/Library/INTERSECT/themes/
#   Linux:    ~/.config/INTERSECT/themes/
#
# Colours are 6-digit hex (RRGGBB). Restart the plugin to apply changes.

name: mytheme

# Surface hierarchy (6 levels, darkest → lightest in dark themes)
surface0: 000000      # waveform pit
surface1: 000000      # base background
surface2: 0c0c0c      # buttons and bars, popups
surface3: 303030      # lines between buttons
surface4: 303030      # buttons that are on, outlines
surface5: 535353      # hover

# Text hierarchy (3 levels, muted → primary)
text0: 989898
text1: c4c4c4
text2: ffffff

# Waveform + accent
waveform: ffffff
accent:   9499fa

# Module headers (color5 also drives alert/lock indicators)
color1: 989898        # time/pitch
color2: 989898        # filter
color3: 989898        # amp
color4: 989898        # playback
color5: f75d59        # alert / warning / lock

# Slice palette (16 values, cycled per slice)
slice1:  69c1fc
slice2:  79a0ec
slice3:  b4b0fe
slice4:  b78cda
slice5:  e89ddd
slice6:  df84a8
slice7:  fe9a9d
slice8:  df84a8
slice9:  e89ddd
slice10: b78cda
slice11: b4b0fe
slice12: 79a0ec
slice13: 6ec4ff
slice14: 79a0ec
slice15: c4c4c4
slice16: 808080
```

## Bundled themes

There are thirteen themes in [`themes/`](https://github.com/tucktuckg00se/INTERSECT/tree/main/themes), each with a screenshot and a download link. `dark` and `light` come with Intersect. Copy any of them as a starting point.

New default themes don't replace the ones you know. If you used Intersect v0.21.0 or older, your `dark` is the one that is now called `dark-classic`. If you used v0.21.1 or older, your `light` is the one that is now called `light-classic`. To switch to a new one, delete `dark.intersectstyle` or `light.intersectstyle` from your themes folder and restart Intersect, which then writes the new file.

![The same kit shown in four bundled themes: dark, light, rose-pine and studio98]({{ site.baseurl }}/assets/images/themes-bundled.png)
*Four of the thirteen themes. The screenshots elsewhere in these docs use the new `dark`.*

| File | Style |
| --- | --- |
| `dark.intersectstyle` | The default. Black and white, with slices from blue through violet to red |
| `light.intersectstyle` | Like `dark`, in black on white |
| `dark-classic.intersectstyle` | The default dark theme up to v0.21.0 |
| `light-classic.intersectstyle` | The default light theme up to v0.21.1 |
| `cool.intersectstyle` | Like `dark`, with slices in blue and teal |
| `clean.intersectstyle` | Like `dark`, with neighbouring slices in clearly different colours |
| `modus.intersectstyle` | Black and white with soft slice colours, based on [Modus Vivendi](https://github.com/protesilaos/modus-themes) |
| `oc.intersectstyle` | Bright and high-contrast, based on [Open Color](https://github.com/yeun/open-color) |
| `koda.intersectstyle` | Vivid dark, based on [koda.nvim](https://github.com/oskarnurm/koda.nvim) |
| `bitwig-default.intersectstyle` | Bitwig Studio's track and clip colours |
| `callisto.intersectstyle` | Dark, with a teal waveform and grey slices |
| `rose-pine.intersectstyle` | Muted purples and golds in the Rose Pine spirit |
| `studio98.intersectstyle` | Retro light theme with a Windows 98 flavour |

## Legacy keys

Earlier versions of Intersect used a longer list of purpose-named keys (`background:`, `foreground:`, `lockActive:`, `module_name_filter:`, etc.). Those keys still load — themes written for older builds continue to work — but new themes should use the modern keys above.

If both the modern and legacy form appear in the same file, the modern key wins.

<details markdown="block">
<summary>Legacy → modern key mapping</summary>

| Legacy key(s) | Modern key |
| --- | --- |
| `waveformBg` | `surface0` |
| `background`, `context_bar_bg`, `signal_chain_bg` | `surface1` |
| `darkBar`, `header` | `surface2` |
| `module_border`, `param_value_off`, `set_bpm_border` | `surface3` |
| `gridLine`, `button` | `surface4` |
| `separator`, `buttonHover` | `surface5` |
| `lockInactive`, `param_label`, `context_text`, `context_dim_text`, `tab_inactive` | `text0` |
| `param_value`, `override_value` | `text1` |
| `foreground` | `text2` |
| `selectionOverlay`, `set_bpm_text`, `param_value_on`, `tab_global_active`, `tab_slice_active` | `accent` |
| `module_name_playback` | `color1` |
| `module_name_filter`, `filter_toggle_on` | `color2` |
| `module_name_amp` | `color3` |
| `module_name_output` | `color4` |
| `lockActive`, `override_bar`, `override_bar_hover`, `override_label`, `override_count`, `lazy_chop_overlay`, `preview_cursor` | `color5` |

</details>

## Authoring tips

- **Restart to apply.** Theme files are parsed at plugin startup. After editing, close and reopen the plugin (or restart the standalone) to see your changes.
- **Test against a busy session.** Load a sample with 10+ slices so you exercise the full slice palette, then exercise menus, hover states, and an active filter so you cover every surface and module colour.
- **Watch contrast.** `text0` and `accent` should be readable against `surface2`, and `text2` against `surface1` and `surface2`. Keep `surface2`, `surface4` and `surface5` apart, or you won't see which button is on or under the mouse. The bundled themes are calibrated, so use them as a reference if your custom theme feels muddy.
- **Share a theme.** Open a [pull request](https://github.com/tucktuckg00se/INTERSECT/pulls) adding your file to `themes/`, or attach it to a [GitHub issue](https://github.com/tucktuckg00se/INTERSECT/issues).

## Related

- [Settings file]({{ site.baseurl }}{% link settings-file.md %}) — where the active theme name is persisted alongside other user preferences.
- [Troubleshooting → Themes]({{ site.baseurl }}{% link troubleshooting.md %}#themes) — common theme-loading issues.
