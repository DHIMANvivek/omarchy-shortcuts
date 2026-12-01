# Tweaks

Set up your Linux desktop the way a game sets up its controls. Every shortcut,
trackpad gesture and desktop setting for [Omarchy](https://omarchy.org) and
Hyprland is in one window: find the action, click its slot, press the keys or
pick a swipe, save.

![The Controls page: every action with two shortcut slots and a gesture slot](docs/controls.png)

- **Controls.** Every action on the desktop, including ones with no shortcut
  yet (minimize, maximize, pin a window, screenshot an area, lock, sleep, move
  to workspace 1–10…). Each gets two shortcuts and a trackpad gesture. Make
  your own actions to open an app, a website or any command.
- **Press to record.** While you record a shortcut, Hyprland's own shortcuts
  pause, so even a combination that's already taken reaches Tweaks instead of
  firing. If another action uses it, Tweaks says so before taking it over.
- **Gestures by picture.** Three, four or five fingers; swipe left, right, up
  or down, pinch in or spread out. Hyprland's own gestures that follow your
  fingers are there too: swipe between workspaces, move or resize a window.
- **Trackpad & mouse, keyboard, windows, effects, dock & menu bar,
  appearance, startup apps,** and any other Hyprland option on the Advanced
  page.
- **Safe to try.** Nothing changes until you save. Every save runs in the live
  Hyprland first, so a mistake is reported and nothing is written; if Hyprland
  reports a problem after reloading, the previous file goes back. Undo and redo
  work across everything.

| | |
|---|---|
| ![Recording a shortcut](docs/shortcut.png) | ![Picking a gesture](docs/gesture.png) |

## Install

On Omarchy or any Arch system with Hyprland 0.56 or newer (its Lua config):

```sh
curl -fsSL https://raw.githubusercontent.com/DHIMANvivek/omarchy-shortcuts/main/install.sh | bash
```

Then open **Tweaks** from the app launcher (Super + Space), or run `tweaks`.

The script installs from the AUR with `yay` or `paru` if you have one, and
with `makepkg` if you don't. Or pick a package yourself:

| Package | What you get | |
|---|---|---|
| `omarchy-tweaks-bin` | The latest release, prebuilt. Installs in seconds. | `yay -S omarchy-tweaks-bin` |
| `omarchy-tweaks` | The latest release, built on your machine. | `yay -S omarchy-tweaks` |
| `omarchy-tweaks-git` | The newest commit on `main`. | `yay -S omarchy-tweaks-git` |
| from this repository | Your checkout, changes included. | `bin/install` |

The script takes the same choices: `| bash -s -- --release`, `--git` or
`--source`. Any of them replaces whichever one you had; updates come with
`yay -Syu` like everything else.

To uninstall: `yay -R omarchy-tweaks-bin` (or whichever you have), or
`curl … | bash -s -- --uninstall`. Your settings stay in
`~/.config/hypr/tweaks.lua` and keep working. Add `--purge` to remove them too:
it takes the Tweaks line out of `hyprland.lua` (keeping a copy) and deletes
what Tweaks wrote.

## What it changes

Tweaks keeps your choices in `~/.config/tweaks/tweaks.json` and writes them to
`~/.config/hypr/tweaks.lua`. The first save adds one line to
`~/.config/hypr/hyprland.lua` so Hyprland loads that file, after your own
overrides and before Omarchy's toggles:

```lua
require("hypr.tweaks") -- Settings from the Tweaks app.
```

Nothing else you wrote is touched: shortcuts move by unbinding a key and binding
it again in `tweaks.lua`. Every earlier version of `tweaks.lua` and
`hyprland.lua` is kept in `~/.local/state/tweaks/backups`. The dock, menu bar
and new-workspace layout go through Omarchy's own `omarchy` commands; window
buttons, dark mode, fonts and icons for GTK apps go through `gsettings`.

To take it all back: **Advanced → Restore defaults**, then save. To remove
Tweaks entirely, uninstall with `--purge` (above), or delete that one line from
`hyprland.lua` and `~/.config/hypr/tweaks.lua` yourself.

## Shortcuts

| Key | |
|---|---|
| Ctrl + S | Save and apply |
| Ctrl + Z / Ctrl + Shift + Z | Undo / redo |
| Ctrl + F | Search all settings |
| Ctrl + N | New action |
| Ctrl + R | Read the desktop again |
| ? | Show the shortcuts |
| Q | Quit (asks first if anything isn't saved) |

While recording a shortcut: Esc cancels, Backspace removes it, Enter confirms.

## From the command line

Everything works without the window too, for scripts and coding agents. Each
command takes `--json` and exits 0 or 1.

```sh
tweaks list
tweaks set decoration:rounding 10
tweaks set input:touchpad:natural_scroll true
tweaks set dock.position left
tweaks bind "SUPER + SHIFT + S" omarchy-capture-screenshot region --name "Screenshot of an area"
tweaks gesture 4 down omarchy-capture-screenshot --name "Screenshot"
tweaks reset decoration:rounding
tweaks lua               # print the file Tweaks writes
tweaks skill install     # teach Claude Code and other agents these commands
```

## Build and test

Qt 6 (base, declarative, wayland) and libxkbcommon, which Omarchy already has.

```sh
bin/build      # build/tweaks
bin/test       # unit tests, offscreen; a few also check the running Hyprland
bin/install    # this checkout as the omarchy-tweaks-local package, in the launcher
bin/dist       # dist/omarchy-tweaks-<version>-<arch>.tar.gz, the prebuilt release
```

Other distributions: `qmake6 PREFIX=/usr && make && make install` puts the
binary, launcher entry and icon in place.

## Releasing

```sh
bin/release 0.2.0             # sets the version, runs the tests, commits, tags v0.2.0
git push origin main v0.2.0   # the release workflow does the rest
```

The [release workflow](.github/workflows/release.yml) tests the tag, builds
the prebuilt tarball, makes the GitHub release and pushes all three AUR
packages, using the `AUR_SSH_PRIVATE_KEY` repository secret. Without that
secret, run `packaging/aur/publish 0.2.0` yourself (`--dry-run` builds and
checks them without pushing).

## Known limits

- A few Omarchy actions (Universal copy, paste and cut, zoom) are Lua code
  rather than a command, so Tweaks lists them but can't move their key or give
  them a gesture. If moving another key would affect one of them, Tweaks warns
  you first.
- Shortcuts are recorded by key position using the first layout in
  `kb_layout`, which is how Hyprland reads bindings.
- English only for now; the app follows Omarchy's language setting, so
  translations can be added as `src/i18n/<code>.json`.

## License

MIT. The theme and language support follow Omacut and Monologue by David
Heinemeier Hansson (MIT).
# omarchy-shortcuts
