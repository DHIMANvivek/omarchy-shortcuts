#pragma once

#include <QString>

// Names a pressed key the way Hyprland binds read it. The name comes from the
// key's place on the keyboard rather than the character it typed, so
// Super+Shift+1 records as "1", not "exclam", and it follows the person's
// layout (the first in kb_layout, which is the one Hyprland reads binds with).
namespace KeyNames {

// The xkb name of the key's unshifted symbol: "s", "Return", "comma", "F5".
// scanCode is Qt's nativeScanCode, an xkb keycode on Wayland. Empty for
// modifier keys, which only count together with another key.
QString fromScanCode(quint32 scanCode, const QString &layout = "us", const QString &variant = {});

// The same from the symbol the key typed (Qt's nativeVirtualKey on Wayland).
// This is the one to trust: remote desktops, on-screen keyboards, wtype and
// some input methods type through a keymap of their own, where the keycode
// means nothing in the person's layout but the symbol is still right. A
// shifted symbol goes back to its key ("exclam" is "1" on US), because that's
// the name Hyprland binds read.
QString fromKeysym(quint32 keysym, const QString &layout = "us", const QString &variant = {});

// "SUPER + SHIFT + S" from Qt's modifier flags and a key name.
QString combine(int qtModifiers, const QString &key);

} // namespace KeyNames
