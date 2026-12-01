#pragma once

#include <QByteArray>
#include <QList>
#include <QString>
#include <QStringList>
#include <QVariantMap>

class Runner;

// Every action on the desktop that has a shortcut, read from the running
// Hyprland, so the Controls page shows Omarchy's defaults and the person's own
// bindings alike.
namespace Controls {

struct Action {
    QString id;
    QString description;
    QString dispatch;     // What it runs, as a Lua dispatcher; empty when Tweaks can't repeat it.
    QString category;
    QStringList keys;     // Canonical, "SUPER + SHIFT + S".
    QVariantMap opts;     // locked / repeating, kept when a key moves.
    QString builtin;      // Set for Hyprland's own gesture actions, which have no keys.
};

QString idFor(const QString &description, const QString &dispatch);

// `hyprctl binds -j` has the exact keys (code:20, not MINUS) and flags;
// Omarchy's keybinding records have what each bind runs. Together they give
// one action per thing a person can do, with all its keys.
QList<Action> parse(const QByteArray &bindsJson, const QString &records);

// Runs omarchy-menu-keybindings so its records match the config now, then
// reads them and the live binds. cacheDirectory is ~/.cache/omarchy unless given.
QList<Action> load(Runner &runner, QString *error, const QString &cacheDirectory = {});

// Hyprland's own gestures, which follow the fingers as they move.
QList<Action> builtinGestures();

// Common actions that may have no shortcut yet (minimize, pin, screenshot a
// region, suspend...), so every one can be given a key or gesture from the
// list, not only the ones Omarchy happens to bind.
QList<Action> library();

// The same dispatcher written two ways ("hl.dsp.focus({workspace=\"3\"})" and
// with spaces) compares equal.
QString normalizeDispatch(const QString &dispatch);

QString category(const QString &description, const QString &dispatch);

} // namespace Controls
