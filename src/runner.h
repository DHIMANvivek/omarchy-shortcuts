#pragma once

#include <QByteArray>
#include <QString>
#include <QStringList>

// Runs the desktop's own tools (hyprctl, omarchy, gsettings). Everything Tweaks
// reads or changes outside its own files goes through here, so tests can
// replace the whole desktop with a fake.
class Runner {
public:
    struct Result {
        int code = -1;
        QByteArray out;
        QByteArray err;
        bool ok() const { return code == 0; }
        QString text() const { return QString::fromUtf8(out).trimmed(); }
        // What to show a person when the tool failed: its own words if it said any.
        QString message() const;
    };

    virtual ~Runner() = default;
    virtual Result run(const QString &program, const QStringList &args, int timeoutMs = 8000);
    // Starts a command and forgets it, for "Run now" on startup apps.
    virtual bool detach(const QString &command);
    // True inside a running Hyprland session, where hyprctl can reach it.
    virtual bool inHyprland() const;
};
