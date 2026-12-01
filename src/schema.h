#pragma once

#include <QList>
#include <QString>
#include <QStringList>
#include <QVariant>
#include <QVariantList>
#include <QVariantMap>

// Every setting Tweaks shows, in one table. A setting lives in one of three
// places: a Hyprland option (written into ~/.config/hypr/tweaks.lua), an
// Omarchy setting changed through its own `omarchy` command, or a GNOME
// setting changed with gsettings (GTK apps read their buttons and dark mode
// from there).
namespace Schema {

enum class Kind { Bool, Int, Float, Choice, Text };
enum class Target { Hypr, Omarchy, GSettings };

struct Choice {
    QString value;
    const char *label;
};

struct Setting {
    QString id;          // Hypr: the option, "decoration:rounding". Others: a name of our own.
    QString page;
    const char *section;
    const char *label;
    const char *help;
    Kind kind;
    Target target;
    double min = 0, max = 0, step = 1;
    const char *unit = "";
    QList<Choice> choices;
    QVariant fallback;   // Shown when the current value can't be read.
    QStringList read;    // Omarchy: the command that prints the value.
    QStringList write;   // Omarchy: the command that sets it, %1 is the value.
    QString gschema, gkey;
};

struct Page {
    QString id;
    const char *title;
    QString icon;   // A Nerd Font glyph, which Omarchy ships.
    QString color;  // The sidebar tile, like the colored squares in macOS settings.
    bool custom;    // Drawn by its own QML page rather than from the table.
};

const QList<Setting> &settings();
const QList<Page> &pages();
const Setting *find(const QString &id);

// The table for QML, with labels translated into the current language.
QVariantList pagesForQml();
QVariantMap toQml(const Setting &setting);

// Turns text or a QML value into the setting's type, or an invalid QVariant
// when it doesn't fit (out of range, not a number, not one of the choices).
QVariant coerce(const Setting &setting, const QVariant &value);

} // namespace Schema
