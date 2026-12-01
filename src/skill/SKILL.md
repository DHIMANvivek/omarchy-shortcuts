---
name: tweaks
description: Change Omarchy/Hyprland desktop settings, keyboard shortcuts and trackpad gestures with the `tweaks` command. Use when asked to rebind a key, add a gesture, change trackpad, window, dock, bar or keyboard settings, or make an app or command run from a shortcut or swipe.
---

# Tweaks

`tweaks` keeps desktop settings in `~/.config/tweaks/tweaks.json` and writes
them to `~/.config/hypr/tweaks.lua`, which `hyprland.lua` loads. Every change
is checked by the running Hyprland before it's saved; a rejected change leaves
the desktop as it was. Don't edit `tweaks.lua` by hand: Tweaks replaces it.

## Commands

All take `--json` and exit 0 or 1, with the reason on stderr.

```sh
tweaks list                      # every setting id and its current value
tweaks get decoration:rounding
tweaks set decoration:rounding 10
tweaks set input:touchpad:natural_scroll true
tweaks set dock.position left    # Omarchy and GNOME settings work the same way
tweaks set misc:vfr false        # any Hyprland option, not only listed ones
tweaks reset decoration:rounding
tweaks bind "SUPER + SHIFT + S" omarchy-capture-screenshot region --name "Screenshot of an area"
tweaks gesture 4 down omarchy-capture-screenshot --name "Screenshot"
tweaks lua                       # print the file it writes
tweaks apply                     # write and load it again
```

Gesture directions: `left right up down pinchin pinchout`. Keys are written
like `SUPER + SHIFT + S`; `omarchy menu keybindings --print` lists the ones in
use. Moving an existing Omarchy shortcut to a new key is done in the window
(`tweaks`, Controls page), which shows clashes before saving.
