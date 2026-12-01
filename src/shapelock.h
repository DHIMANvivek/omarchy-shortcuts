#pragma once

#include <QString>
#include <QVariantList>
#include <QVariantMap>

class Runner;

// Unlocking with a shape drawn on the trackpad. Omarchy's lock screen is a
// shell plugin, so Tweaks makes the person's own copy of it (the way
// `omarchy plugin clone` does), adds a drawing layer and a shape check that
// ends in the same unlock as a correct password, and stores the recorded
// shape in ~/.config/tweaks/unlock-shape.json. The password keeps working;
// five wrong shapes switch shapes off until the password is used.
class ShapeLock {
public:
    struct Paths {
        QString stockDir;    // Omarchy's lock plugin.
        QString pluginsDir;  // ~/.config/omarchy/plugins
        QString shapeFile;   // ~/.config/tweaks/unlock-shape.json
        QString user;
        static Paths defaults();
        QString copyDir() const { return pluginsDir + "/" + user + ".lock"; }
        QString copyId() const { return user + ".lock"; }
    };

    explicit ShapeLock(Runner &runner, Paths paths = Paths::defaults());

    // on: a shape is recorded and switched on. installed: the lock screen copy
    // with shape unlock is in place. foreign: there's a copy Tweaks didn't
    // make, which it won't touch. outdated: Omarchy's lock changed since.
    QVariantMap status() const;

    // Saves the shape and makes sure the lock screen copy is in place.
    bool enable(const QVariantList &templates, double threshold, QString *error);
    // Removes the copy (Omarchy's own lock comes back) and the saved shape.
    bool disable(QString *error);
    // Makes the copy again from Omarchy's current lock, after an update.
    bool refresh(QString *error);

    // The edits to Omarchy's lock files, pure so tests can check them on any
    // version. Empty with a reason when an expected line isn't there.
    static QString patchService(const QString &text, QString *error);
    static QString patchLockView(const QString &text, QString *error);
    QString stockHash() const;

private:
    bool install(QString *error);
    bool removeCopy(QString *error);
    bool writeShape(const QVariantList &templates, double threshold, bool on, QString *error);
    void ensureALock();

    Runner &m_runner;
    Paths m_paths;
};
