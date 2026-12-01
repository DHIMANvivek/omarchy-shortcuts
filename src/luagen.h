#pragma once

#include <QString>
#include <QVariant>

#include "store.h"

// Turns what someone set in Tweaks into ~/.config/hypr/tweaks.lua. Pure: the
// same store always gives the same file, so tests can check it line by line.
namespace LuaGen {

QString generate(const Store &store);

// A Lua string literal for any text.
QString quote(const QString &text);
// An option's path in Hyprland's Lua config: "input:touchpad:tap-to-click"
// (as hyprctl names it) is input.touchpad.tap_to_click there.
QStringList luaPath(const QString &option);

// A Lua literal for a setting's value: true, 12, 0.5, "flat".
QString literal(const QVariant &value);
// hl.dsp.exec_cmd("...") for a shell command.
QString execDispatch(const QString &command);

// "super+shift+s", "SUPER SHIFT + S" and "SHIFT + SUPER + s" all become
// "SUPER + SHIFT + S", so the same shortcut always reads and compares the same.
QString canonicalKeys(const QString &keys);

// The gesture directions Hyprland accepts, and which ones overlap (a
// horizontal swipe and a left swipe with the same fingers can't both work).
const QStringList &directions();
bool directionsOverlap(const QString &a, const QString &b);

} // namespace LuaGen
