#include "shapelock.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>
#include <QThread>
#include <unistd.h>

#include "runner.h"

namespace {

const char *MARKER = ".tweaks-shape-unlock";

QString tr(const char *text) {
    return QCoreApplication::translate("ShapeLock", text);
}

QString read(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
}

bool write(const QString &path, const QByteArray &data, QString *error, bool privateFile = false) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size() || !file.commit()) {
        if (error)
            *error = tr("Couldn't write %1: %2").arg(path, file.errorString());
        return false;
    }
    if (privateFile)
        QFile::setPermissions(path, QFile::ReadOwner | QFile::WriteOwner);
    return true;
}

// Adds text right after (or before) a line that must appear exactly once, so
// a lock screen that changed shape is caught instead of patched wrongly.
bool insertAt(QString &text, const QString &anchor, const QString &addition, bool after, QString *error) {
    if (text.count(anchor) != 1) {
        if (error)
            *error = tr("Omarchy's lock screen changed (expected one “%1”).").arg(anchor.trimmed().left(60));
        return false;
    }
    const int at = text.indexOf(anchor) + (after ? anchor.size() : 0);
    text.insert(at, addition);
    return true;
}

bool replaceOnce(QString &text, const QString &from, const QString &to, QString *error) {
    if (text.count(from) != 1) {
        if (error)
            *error = tr("Omarchy's lock screen changed (expected one “%1”).").arg(from.trimmed().left(60));
        return false;
    }
    text.replace(from, to);
    return true;
}

// The lock's own report, or an empty object while the shell is starting.
QJsonObject lockStatus(Runner &runner) {
    const auto r = runner.run("omarchy", {"shell", "lock", "status"}, 5000);
    return r.ok() ? QJsonDocument::fromJson(r.out.trimmed()).object() : QJsonObject();
}

// A plugin that reloads in place leaves the old lock service answering lock
// requests, so a changed lock only takes over once the shell restarts.
QJsonObject restartShell(Runner &runner) {
    runner.run("omarchy", {"restart", "shell"}, 30000);
    QElapsedTimer waited;
    waited.start();
    while (waited.elapsed() < 20000) {
        const QJsonObject status = lockStatus(runner);
        if (status.contains("passwordPam"))
            return status;
        QThread::msleep(300);
    }
    return {};
}

// Waits for the shell to answer plugin requests, as it does again a moment
// after a restart.
bool waitForShell(Runner &runner) {
    QElapsedTimer waited;
    waited.start();
    while (waited.elapsed() < 20000) {
        if (runner.run("omarchy", {"plugin", "list", "--json"}, 5000).ok() && lockStatus(runner).contains("passwordPam"))
            return true;
        QThread::msleep(400);
    }
    return false;
}

bool pluginEnabled(Runner &runner, const QString &id) {
    const auto r = runner.run("omarchy", {"plugin", "list", "--json"}, 5000);
    for (const auto &value : QJsonDocument::fromJson(r.out).array())
        if (value.toObject().value("id").toString() == id)
            return value.toObject().value("enabled").toBool();
    return false;
}

} // namespace

// Whatever went wrong, the screen must still be able to lock: with no copy of
// the lock screen in place, Omarchy's own lock is switched on.
void ShapeLock::ensureALock() {
    if (QFileInfo::exists(m_paths.copyDir()) && pluginEnabled(m_runner, m_paths.copyId()))
        return;
    if (!pluginEnabled(m_runner, "omarchy.lock")) {
        m_runner.run("omarchy", {"plugin", "enable", "omarchy.lock"}, 30000);
        restartShell(m_runner);
    }
}

ShapeLock::Paths ShapeLock::Paths::defaults() {
    QString omarchy = qEnvironmentVariable("OMARCHY_PATH");
    if (omarchy.isEmpty())
        omarchy = "/usr/share/omarchy";
    const QString config = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
    QString user = qEnvironmentVariable("USER");
    if (user.isEmpty())
        user = qEnvironmentVariable("LOGNAME");
    return {omarchy + "/shell/plugins/lock", config + "/omarchy/plugins", config + "/tweaks/unlock-shape.json", user};
}

ShapeLock::ShapeLock(Runner &runner, Paths paths) : m_runner(runner), m_paths(std::move(paths)) {}

QString ShapeLock::stockHash() const {
    QCryptographicHash hash(QCryptographicHash::Sha256);
    for (const char *name : {"Service.qml", "LockView.qml", "FingerprintModel.js", "manifest.json"})
        hash.addData(read(m_paths.stockDir + "/" + name).toUtf8());
    return QString::fromLatin1(hash.result().toHex().left(16));
}

QVariantMap ShapeLock::status() const {
    const QJsonObject shape = QJsonDocument::fromJson(read(m_paths.shapeFile).toUtf8()).object();
    const bool copy = QFileInfo::exists(m_paths.copyDir());
    const bool ours = QFileInfo::exists(m_paths.copyDir() + "/" + MARKER);
    const int templates = shape.value("templates").toArray().size();
    return {
        {"on", shape.value("enabled").toBool() && templates > 0 && copy && ours},
        {"recorded", templates > 0},
        {"installed", copy && ours},
        {"foreign", copy && !ours},
        {"outdated", copy && ours && read(m_paths.copyDir() + "/" + MARKER).trimmed() != stockHash()},
        {"available", QFileInfo::exists(m_paths.stockDir + "/Service.qml")},
        {"copyDir", m_paths.copyDir()},
    };
}

QString ShapeLock::patchService(const QString &original, QString *error) {
    QString text = original;
    const bool ok =
        insertAt(text, "import \"FingerprintModel.js\" as FingerprintModel\n",
                 "import \"ShapeUnlock.js\" as ShapeUnlock\n", true, error)
        && insertAt(text, "  readonly property bool locked: lockRequested || sessionLock.locked || sessionLock.secure\n",
                    "\n"
                    "  // Shape unlock, added by Tweaks: a shape drawn on the touchpad that matches\n"
                    "  // the one recorded in Tweaks unlocks like the password does. Nothing on\n"
                    "  // screen gives it away; 15 wrong shapes switch it off until the password\n"
                    "  // is used.\n"
                    "  property var shapeTemplates: []\n"
                    "  property real shapeThreshold: 0.15\n"
                    "  property bool shapeEnabled: false\n"
                    "  property int shapeFailures: 0\n"
                    "  readonly property int shapeMaxFailures: 15\n"
                    "  readonly property bool shapeAvailable: shapeEnabled && shapeTemplates.length > 0 && shapeFailures < shapeMaxFailures\n"
                    "\n"
                    "  function loadShape(text) {\n"
                    "    try {\n"
                    "      var shape = JSON.parse(text || \"{}\")\n"
                    "      shapeTemplates = shape.templates || []\n"
                    "      shapeThreshold = Math.min(0.25, Math.max(0.05, Number(shape.threshold) || 0.15))\n"
                    "      shapeEnabled = shape.enabled === true\n"
                    "    } catch (e) {\n"
                    "      shapeEnabled = false\n"
                    "      shapeTemplates = []\n"
                    "    }\n"
                    "  }\n"
                    "\n"
                    "  function submitShape(points) {\n"
                    "    if (!lockRequested || !shapeAvailable || authenticatingPassword) return\n"
                    "    runWake()\n"
                    "    if (ShapeUnlock.matches(points, shapeTemplates, shapeThreshold)) {\n"
                    "      shapeFailures = 0\n"
                    "      logEvent(\"shape-unlock\")\n"
                    "      finishUnlock()\n"
                    "      return\n"
                    "    }\n"
                    "    // Silent: a wrong shape looks like the pointer moving, nothing more.\n"
                    "    shapeFailures += 1\n"
                    "  }\n",
                    true, error)
        // The lock's status report says whether shapes are on, for Tweaks.
        && replaceOnce(text, "        lastEventAt: root.lastEventAt\n      })",
                       "        lastEventAt: root.lastEventAt,\n"
                       "        shapeEnabled: root.shapeEnabled,\n"
                       "        shapeTemplates: root.shapeTemplates.length,\n"
                       "        shapeFailures: root.shapeFailures,\n"
                       "        shapeAvailable: root.shapeAvailable\n"
                       "      })", error)
        // Only the password turns shapes back on after too many wrong ones.
        && replaceOnce(text, "      if (result === PamResult.Success) root.finishUnlock()\n",
                       "      if (result === PamResult.Success) { root.shapeFailures = 0; root.finishUnlock() }\n", error)
        // The real lock (not the preview) gets the drawing layer.
        && insertAt(text, "        onWakeRequested: root.runWake()\n",
                    "        shapeEnabled: root.shapeAvailable\n"
                    "        onShapeDrawn: function(points) { root.submitShape(points) }\n",
                    false, error)
        && insertAt(text, "  FileView {\n    path: \"/etc/pam.d/omarchy-lock-password\"\n",
                    "  FileView {\n"
                    "    path: root.home + \"/.config/tweaks/unlock-shape.json\"\n"
                    "    watchChanges: true\n"
                    "    printErrors: false\n"
                    "    onLoaded: root.loadShape(text())\n"
                    "    onLoadFailed: root.loadShape(\"\")\n"
                    "    onFileChanged: reload()\n"
                    "  }\n\n",
                    false, error);
    return ok ? text : QString();
}

QString ShapeLock::patchLockView(const QString &original, QString *error) {
    QString text = original;
    const bool ok =
        insertAt(text, "  signal wakeRequested()\n",
                 "\n"
                 "  // Shape unlock, added by Tweaks.\n"
                 "  property bool shapeEnabled: false\n"
                 "  signal shapeDrawn(var points)\n",
                 true, error)
        // Above the wallpaper's click area, below the password field, so a
        // drag draws and the field still takes clicks.
        && insertAt(text, "      onPositionChanged: root.wakeRequested()\n    }\n",
                    "\n"
                    "    ShapePad {\n"
                    "      anchors.fill: parent\n"
                    "      visible: root.shapeEnabled && root.inputEnabled\n"
                    "      onDrawn: function(points) { root.shapeDrawn(points) }\n"
                    "      onTapped: { root.wakeRequested(); root.forcePasswordFocus() }\n"
                    "      onMoved: root.wakeRequested()\n"
                    "    }\n",
                    true, error)
        // Last, so it's on top of everything: no pointer anywhere on the lock
        // screen, so nobody can follow a shape being drawn. It takes no
        // clicks, so the password field works as before.
        && replaceOnce(text, "      horizontalAlignment: Text.AlignHCenter\n    }\n  }\n}",
                       "      horizontalAlignment: Text.AlignHCenter\n    }\n"
                       "\n"
                       "    MouseArea {\n"
                       "      anchors.fill: parent\n"
                       "      acceptedButtons: Qt.NoButton\n"
                       "      cursorShape: root.shapeEnabled ? Qt.BlankCursor : Qt.ArrowCursor\n"
                       "    }\n"
                       "  }\n}", error);
    return ok ? text : QString();
}

bool ShapeLock::writeShape(const QVariantList &templates, double threshold, bool on, QString *error) {
    const QJsonObject shape{
        {"version", 1},
        {"enabled", on},
        {"threshold", threshold},
        {"templates", QJsonArray::fromVariantList(templates)},
    };
    // Only you can read it: it's what unlocks your screen.
    return write(m_paths.shapeFile, QJsonDocument(shape).toJson(QJsonDocument::Compact), error, true);
}

bool ShapeLock::removeCopy(QString *error) {
    if (!QFileInfo::exists(m_paths.copyDir()))
        return true;
    if (!QFileInfo::exists(m_paths.copyDir() + "/" + MARKER)) {
        if (error)
            *error = tr("%1 isn't a copy Tweaks made, so it's left alone.").arg(m_paths.copyDir());
        return false;
    }
    const auto r = m_runner.run("omarchy", {"plugin", "remove", m_paths.copyId(), "--yes"}, 30000);
    if (!r.ok() || QFileInfo::exists(m_paths.copyDir())) {
        if (error)
            *error = tr("Couldn't put Omarchy's own lock screen back: %1").arg(r.message());
        return false;
    }
    // Until the shell restarts, the copy would still be the one locking.
    ensureALock();
    const QJsonObject status = restartShell(m_runner);
    if (status.contains("shapeAvailable")) {
        if (error)
            *error = tr("Omarchy's lock screen is back, but the shell is still running the copy. Run “omarchy restart shell”.");
        return false;
    }
    return true;
}

bool ShapeLock::install(QString *error) {
    if (!QFileInfo::exists(m_paths.stockDir + "/Service.qml")) {
        if (error)
            *error = tr("Shape unlock needs Omarchy's lock screen, which isn't here.");
        return false;
    }
    if (QFileInfo::exists(m_paths.copyDir()) && !QFileInfo::exists(m_paths.copyDir() + "/" + MARKER)) {
        if (error)
            *error = tr("You already have your own lock screen copy in %1. Tweaks won't change it.").arg(m_paths.copyDir());
        return false;
    }

    // Patch Omarchy's files first: if this version can't be patched, nothing
    // has changed yet.
    QString patchError;
    const QString service = patchService(read(m_paths.stockDir + "/Service.qml"), &patchError);
    const QString view = service.isEmpty() ? QString() : patchLockView(read(m_paths.stockDir + "/LockView.qml"), &patchError);
    QFile js(":/ShapeUnlock.js"), pad(":/lock/ShapePad.qml");
    if (service.isEmpty() || view.isEmpty() || !js.open(QIODevice::ReadOnly) || !pad.open(QIODevice::ReadOnly)) {
        if (error)
            *error = patchError.isEmpty() ? tr("Shape unlock files are missing from this build.") : patchError;
        return false;
    }
    const QByteArray jsData = js.readAll(), padData = pad.readAll();

    if (!QFileInfo::exists(m_paths.copyDir())) {
        // Right after a restart the shell can't take plugin requests yet.
        waitForShell(m_runner);
        Runner::Result r;
        for (int attempt = 0; attempt < 3; ++attempt) {
            r = m_runner.run("omarchy", {"plugin", "clone", "omarchy.lock"}, 30000);
            if (r.ok() && QFileInfo::exists(m_paths.copyDir() + "/Service.qml"))
                break;
            QThread::msleep(2000);
            waitForShell(m_runner);
        }
        if (!QFileInfo::exists(m_paths.copyDir() + "/Service.qml")) {
            ensureALock();
            if (error)
                *error = tr("Couldn't make a copy of the lock screen: %1").arg(r.message());
            return false;
        }
    }

    QString writeError;
    const bool written = write(m_paths.copyDir() + "/" + MARKER, stockHash().toUtf8() + "\n", &writeError)
                         && write(m_paths.copyDir() + "/ShapeUnlock.js", jsData, &writeError)
                         && write(m_paths.copyDir() + "/ShapePad.qml", padData, &writeError)
                         && write(m_paths.copyDir() + "/LockView.qml", view.toUtf8(), &writeError)
                         && write(m_paths.copyDir() + "/Service.qml", service.toUtf8(), &writeError);
    if (!written) {
        removeCopy(nullptr);
        ensureALock();
        if (error)
            *error = writeError;
        return false;
    }

    // Restart the shell so the copy is what locks, then check that it is: the
    // lock answers with the shape fields only Tweaks' copy has, and it still
    // knows the password works. Anything else and Omarchy's own lock comes back.
    const QJsonObject status = restartShell(m_runner);
    if (!status.contains("shapeAvailable") || !status.value("passwordPam").toBool()) {
        removeCopy(nullptr);
        ensureALock();
        if (error)
            *error = status.isEmpty() ? tr("The shell didn't come back after loading the lock screen copy, so Omarchy's own lock is back.")
                                      : tr("The lock screen copy didn't take over, so Omarchy's own lock is back.");
        return false;
    }
    return true;
}

bool ShapeLock::enable(const QVariantList &templates, double threshold, QString *error) {
    if (templates.isEmpty()) {
        if (error)
            *error = tr("Record your shape first.");
        return false;
    }
    if (!writeShape(templates, threshold, true, error))
        return false;
    const QVariantMap s = status();
    if (s.value("installed").toBool() && !s.value("outdated").toBool())
        return true;
    if (s.value("outdated").toBool())
        return refresh(error);
    if (!install(error)) {
        // Saved but off, so nothing claims to unlock that can't.
        writeShape(templates, threshold, false, nullptr);
        return false;
    }
    return true;
}

bool ShapeLock::disable(QString *error) {
    if (!removeCopy(error))
        return false;
    QFile::remove(m_paths.shapeFile);
    return true;
}

bool ShapeLock::refresh(QString *error) {
    return removeCopy(error) && install(error);
}
