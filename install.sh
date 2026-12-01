#!/usr/bin/env bash
# Installs Tweaks on Omarchy or any Arch system with Hyprland.
#
#   curl -fsSL https://raw.githubusercontent.com/DHIMANvivek/omarchy-shortcuts/main/install.sh | bash
#
# Pass options after `bash -s --`:
#   --bin         prebuilt binary, no compiling (default on x86_64)
#   --release     build the latest release from source (default elsewhere)
#   --git         build the latest commit on main
#   --source      clone the GitHub repository and build it, skipping the AUR
#   --uninstall   remove the package; your settings keep working in Hyprland
#   --purge       with --uninstall, also remove every setting Tweaks wrote
#   --yes         don't ask before installing or removing
set -euo pipefail

REPO="DHIMANvivek/omarchy-shortcuts"
ALL_PACKAGES=(omarchy-tweaks omarchy-tweaks-bin omarchy-tweaks-git omarchy-tweaks-local tweaks)

bold=$'\e[1m' dim=$'\e[2m' red=$'\e[31m' green=$'\e[32m' reset=$'\e[0m'
[ -t 2 ] || { bold= dim= red= green= reset=; }
say()  { printf '%s==>%s %s\n' "$bold$green" "$reset$bold" "$*$reset" >&2; }
note() { printf '    %s\n' "$dim$*$reset" >&2; }
die()  { printf '%serror:%s %s\n' "$bold$red" "$reset" "$*" >&2; exit 1; }

# Under `curl | bash` stdin is this script, so prompts must read the terminal.
has_tty() { { : </dev/tty; } 2>/dev/null; }
tty_in() { if has_tty; then "$@" </dev/tty; else "$@"; fi; }

usage() {
  cat <<'EOF_USAGE'
Usage: install.sh [--bin | --release | --git | --source] [--yes]
       install.sh --uninstall [--purge] [--yes]

  --bin         prebuilt binary, no compiling (default on x86_64)
  --release     build the latest release from source (default elsewhere)
  --git         build the latest commit on main
  --source      clone the GitHub repository and build it, skipping the AUR
  --uninstall   remove the package; your settings keep working in Hyprland
  --purge       with --uninstall, also remove every setting Tweaks wrote
  --yes         don't ask before installing or removing
EOF_USAGE
}

aur_has() {
  curl -fsSL "https://aur.archlinux.org/rpc/v5/info?arg[]=$1" 2>/dev/null \
    | grep -q '"resultcount":[1-9]'
}

installed() {
  # By exact name: `pacman -Q tweaks` would also match what provides it.
  local pattern
  pattern="^($(IFS='|'; echo "${ALL_PACKAGES[*]}"))\$"
  pacman -Qq | grep -E "$pattern" || true
}

check_system() {
  command -v pacman >/dev/null || die "Tweaks is packaged for Arch Linux and Omarchy (no pacman found)."
  [ "$(id -u)" != 0 ] || die "Run this as your own user, not root. It asks for sudo when it needs it."
  if [ ! -f "${XDG_CONFIG_HOME:-$HOME/.config}/hypr/hyprland.lua" ]; then
    note "No ~/.config/hypr/hyprland.lua found. Tweaks needs Hyprland 0.56 or newer"
    note "with its Lua config; it installs anyway but has nothing to change yet."
  fi
}

install_from_aur() {
  local pkg="$1" helper
  for helper in yay paru; do
    if command -v "$helper" >/dev/null; then
      say "Installing $pkg from the AUR with $helper"
      tty_in "$helper" -S --needed ${YES:+--noconfirm} "$pkg"
      return
    fi
  done

  say "Installing $pkg from the AUR with makepkg"
  tty_in sudo pacman -S --needed ${YES:+--noconfirm} base-devel git
  git clone -q "https://aur.archlinux.org/$pkg.git" "$WORK/$pkg"
  (cd "$WORK/$pkg" && tty_in makepkg -si ${YES:+--noconfirm})
}

install_from_source() {
  say "Building Tweaks from github.com/$REPO"
  tty_in sudo pacman -S --needed ${YES:+--noconfirm} base-devel git
  git clone -q "https://github.com/$REPO.git" "$WORK/tweaks"
  tty_in "$WORK/tweaks/bin/install" ${YES:+--noconfirm}
}

do_install() {
  local flavor="$1" pkg
  case "$flavor" in
    bin)     pkg=omarchy-tweaks-bin ;;
    release) pkg=omarchy-tweaks ;;
    git)     pkg=omarchy-tweaks-git ;;
    source)  install_from_source; finish; return ;;
  esac

  if [ "$flavor" = bin ] && [ "$(uname -m)" != x86_64 ]; then
    note "The prebuilt binary is x86_64 only; building the release instead."
    pkg=omarchy-tweaks
  fi

  if aur_has "$pkg"; then
    install_from_aur "$pkg"
  else
    note "$pkg isn't on the AUR yet; building from GitHub instead."
    install_from_source
  fi
  finish
}

finish() {
  command -v tweaks >/dev/null || die "Installation didn't finish; see the messages above."
  say "Installed $(tweaks --version 2>/dev/null | head -1 || echo Tweaks)"
  note "Open Tweaks from the app launcher (Super + Space), or run: tweaks"
}

do_uninstall() {
  local packages
  mapfile -t packages < <(installed)
  if [ ${#packages[@]} -gt 0 ]; then
    say "Removing ${packages[*]}"
    tty_in sudo pacman -Rns ${YES:+--noconfirm} "${packages[@]}"
  else
    note "Tweaks isn't installed as a package."
  fi

  local config="${XDG_CONFIG_HOME:-$HOME/.config}"
  local state="${XDG_STATE_HOME:-$HOME/.local/state}"
  local hypr="$config/hypr/hyprland.lua"

  if [ "$PURGE" != 1 ]; then
    if [ -f "$config/hypr/tweaks.lua" ]; then
      note "Your settings stay in ~/.config/hypr/tweaks.lua and keep working."
      note "To remove them as well, run this again with --uninstall --purge."
    fi
    return
  fi

  if [ -z "$YES" ]; then
    printf 'Remove every setting Tweaks wrote and go back to your own Hyprland config? [y/N] ' >&2
    local answer=
    if has_tty; then read -r answer </dev/tty || true; fi
    [[ "$answer" =~ ^[Yy] ]] || { note "Settings kept."; return; }
  fi

  if [ -f "$hypr" ] && grep -q 'require("hypr.tweaks")' "$hypr"; then
    cp -p "$hypr" "$hypr.before-tweaks-purge"
    sed -i '/^[[:space:]]*require("hypr\.tweaks")/d' "$hypr"
    note "Removed the Tweaks line from hyprland.lua (copy kept as hyprland.lua.before-tweaks-purge)."
  fi
  rm -f "$config/hypr/tweaks.lua"
  rm -rf "$config/tweaks" "$state/tweaks"
  note "Removed ~/.config/hypr/tweaks.lua, ~/.config/tweaks and ~/.local/state/tweaks."
  if [ -n "${HYPRLAND_INSTANCE_SIGNATURE:-}" ] && command -v hyprctl >/dev/null; then
    hyprctl reload >/dev/null && note "Reloaded Hyprland."
  fi
}

main() {
  local flavor= uninstall=0
  PURGE=0 YES=
  while [ $# -gt 0 ]; do
    case "$1" in
      --bin) flavor=bin ;;
      --release) flavor=release ;;
      --git) flavor=git ;;
      --source) flavor=source ;;
      --uninstall) uninstall=1 ;;
      --purge) PURGE=1 ;;
      -y|--yes) YES=1 ;;
      -h|--help) usage; exit 0 ;;
      *) die "Unknown option $1 (try --help)" ;;
    esac
    shift
  done

  check_system
  WORK="$(mktemp -d)"
  trap 'rm -rf "$WORK"' EXIT
  if [ "$uninstall" = 1 ]; then
    do_uninstall
    return
  fi
  [ "$PURGE" = 0 ] || die "--purge goes with --uninstall."
  if [ -z "$flavor" ]; then
    if [ "$(uname -m)" = x86_64 ]; then flavor=bin; else flavor=release; fi
  fi
  do_install "$flavor"
}

# Everything above only defines functions, so a cut-off download does nothing.
main "$@"
