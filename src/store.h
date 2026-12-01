#pragma once

#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>
#include <QVariantMap>

// One trackpad gesture: how many fingers, and which way.
struct Gesture {
    int fingers = 3;
    QString direction;
    bool operator==(const Gesture &o) const { return fingers == o.fingers && direction == o.direction; }
};

// A shortcut another action keeps on a key Tweaks had to unbind. Hyprland
// unbinds a key for every action on it, so the others are bound again.
struct KeptBind {
    QString keys, description, dispatch;
    QVariantMap opts;
};

// An action someone changed on the Controls page: a key moved or removed, a
// gesture added, or an action of their own. Untouched actions aren't stored;
// they stay exactly as Omarchy and the person's own files define them.
struct Control {
    QString id;              // description + "\x1f" + dispatch, or "custom:..." / "gesture:...".
    QString description;
    QString dispatch;        // A Lua dispatcher expression, hl.dsp.exec_cmd("...").
    QString builtin;         // For gesture-only actions: Hyprland's own gesture action.
    QString workspace;       // For the "special" built-in gesture: which scratchpad.
    bool custom = false;
    bool keysChanged = false;
    QStringList originalKeys;
    QStringList keys;
    QList<Gesture> gestures;
    QVariantMap opts;        // locked, repeating: kept from the original bind.
    QList<KeptBind> keep;
};

struct Store {
    // Hyprland options set here, by option name ("decoration:rounding"),
    // including ones added on the Advanced page.
    QVariantMap options;
    QList<Control> controls;
    QStringList startup;

    Control *control(const QString &id);
    const Control *control(const QString &id) const;
    bool isEmpty() const { return options.isEmpty() && controls.isEmpty() && startup.isEmpty(); }

    QJsonObject toJson() const;
    static Store fromJson(const QJsonObject &json);

    // ~/.config/tweaks/tweaks.json. Saves write beside the file and rename it
    // over, so a crash never leaves half a file.
    static QString defaultPath();
    static Store load(const QString &path, QString *error = nullptr);
    bool save(const QString &path, QString *error = nullptr) const;
};
