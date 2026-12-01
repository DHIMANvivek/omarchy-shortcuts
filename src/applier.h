#pragma once

#include <QString>
#include <QStringList>
#include <QVariantMap>

#include "store.h"

class Runner;

// Where Tweaks reads and writes. Tests point all of it at a temp directory.
struct Paths {
    QString hyprDir;   // ~/.config/hypr: hyprland.lua and the tweaks.lua we write.
    QString stateDir;  // ~/.local/state/tweaks: backups of every file replaced.
    QString cacheDir;  // ~/.cache/tweaks: the candidate file checked before saving.
    QString shellJson; // ~/.config/omarchy/shell.json, read for the bar settings.

    static Paths defaults();
    QString tweaksLua() const { return hyprDir + "/tweaks.lua"; }
    QString hyprlandLua() const { return hyprDir + "/hyprland.lua"; }
};

class Applier {
public:
    struct Outcome {
        bool ok = true;
        QString error;
        QStringList warnings;
        bool reloaded = false;
    };

    Applier(Runner &runner, Paths paths);

    // Writes the store into tweaks.lua and makes it live. The new file is run
    // in the live Hyprland first, so a mistake is reported before anything is
    // saved; after the reload, any new config error puts the old file back.
    // shellChanges are Omarchy and GNOME settings (by Schema id) to change too.
    Outcome apply(const Store &store, const QVariantMap &shellChanges = {});

    // What every setting in the Schema is right now on this desktop.
    QVariantMap readValues();
    QVariant readValue(const QString &id);
    // A Hyprland option's live value, for the Advanced page: invalid when
    // this Hyprland doesn't have the option.
    QVariant readOption(const QString &option);

    // Makes hyprland.lua load tweaks.lua, once, after a backup. Returns false
    // with a reason when it can't.
    bool ensureRequire(QString *error);
    bool hasRequire() const;

    // Puts back an empty tweaks.lua when hyprland.lua requires one that's
    // missing, and reloads. True when it had to.
    bool repair();

    // The Lua that checks a candidate file in the live Hyprland.
    static QString checkCode(const QString &candidate);

    // The most recent backup of tweaks.lua, to undo the last save by hand.
    QString lastBackup() const;

private:
    QString backup(const QString &file, const QString &name);
    QStringList configErrors();
    bool writeAtomically(const QString &path, const QByteArray &data, QString *error);

    Runner &m_runner;
    Paths m_paths;
};
