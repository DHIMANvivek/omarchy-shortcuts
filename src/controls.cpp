#include "controls.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QStandardPaths>
#include <optional>

#include "luagen.h"
#include "runner.h"

namespace Controls {

namespace {

struct Bind {
    int modmask = 0;
    QString key;
    bool locked = false;
    bool repeat = false;
};

int modmaskOf(const QString &canonical) {
    int mask = 0;
    const QStringList parts = canonical.split(" + ");
    for (int i = 0; i < parts.size() - 1; ++i) {
        const QString &m = parts[i];
        if (m == "SHIFT") mask |= 1;
        else if (m == "CTRL") mask |= 4;
        else if (m == "ALT") mask |= 8;
        else if (m == "SUPER") mask |= 64;
    }
    return mask;
}

QString modsOf(int mask) {
    QStringList mods;
    if (mask & 64) mods << "SUPER";
    if (mask & 4) mods << "CTRL";
    if (mask & 8) mods << "ALT";
    if (mask & 1) mods << "SHIFT";
    return mods.join(" + ");
}

QString join(const QString &mods, const QString &key) {
    return LuaGen::canonicalKeys(mods.isEmpty() ? key : mods + " + " + key);
}

QString tr(const char *text) {
    return QCoreApplication::translate("Controls", text);
}

} // namespace

QString idFor(const QString &description, const QString &dispatch) {
    return description + QChar(0x1f) + dispatch;
}

QString category(const QString &description, const QString &dispatch) {
    const QString d = description.toLower();
    auto has = [&](const char *pattern) { return QRegularExpression(pattern).match(d).hasMatch(); };
    if (has("screenshot|screenrecord|recording|color picker|ocr|webcam|^share|transcode"))
        return tr("Screenshots & recording");
    if (has("volume|mute|brightness|track$|^play|^pause|media|audio output|eject|backlight|touchpad"))
        return tr("Sound, brightness & media");
    if (has("workspace|monitor|scratchpad|console"))
        return tr("Workspaces & monitors");
    if (has("window|full screen|full width|floating|split|pseudo|^close|^focus|^swap|^expand|^shrink|minimize|^pop|gaps|aspect"))
        return tr("Windows");
    if (has("copy|paste|cut$|select all|clipboard|emoji|dictation|input language|zoom|direct input"))
        return tr("Typing & clipboard");
    if (dispatch.contains("launch") || dispatch.contains("webapp") || dispatch.contains("omacalc")
        || dispatch.contains("omawrite"))
        return tr("Apps");
    return tr("System & menus");
}

QList<Action> parse(const QByteArray &bindsJson, const QString &records) {
    // Live binds by description, for their exact keys and flags.
    QHash<QString, QList<Bind>> live;
    QList<QPair<QString, Bind>> liveOrder;
    QHash<QString, QString> liveExec;  // description -> command, when records are missing.
    for (const auto &value : QJsonDocument::fromJson(bindsJson).array()) {
        const QJsonObject o = value.toObject();
        if (o.value("mouse").toBool() || !o.value("submap").toString().isEmpty())
            continue;
        const QString description = o.value("description").toString();
        QString key = o.value("key").toString();
        if (key.isEmpty() && o.value("keycode").toInt() > 0)
            key = QStringLiteral("code:%1").arg(o.value("keycode").toInt());
        if (description.isEmpty() || key.isEmpty() || key.startsWith("switch:"))
            continue;
        Bind b{o.value("modmask").toInt(), key, o.value("locked").toBool(), o.value("repeat").toBool()};
        live[description] << b;
        liveOrder << qMakePair(description, b);
        if (o.value("dispatcher").toString() == "exec")
            liveExec[description] = o.value("arg").toString();
    }

    QList<Action> actions;
    QHash<QString, int> index;
    auto add = [&](const QString &description, const QString &dispatch, const QString &key, const Bind *bind) {
        const QString id = idFor(description, dispatch);
        if (!index.contains(id)) {
            index[id] = actions.size();
            actions << Action{id, description, dispatch, category(description, dispatch), {}, {}, {}};
        }
        Action &a = actions[index[id]];
        if (!key.isEmpty() && !a.keys.contains(key))
            a.keys << key;
        if (bind) {
            if (bind->locked) a.opts["locked"] = true;
            if (bind->repeat) a.opts["repeating"] = true;
        }
    };

    if (!records.trimmed().isEmpty()) {
        const QChar arrow(0x2192);
        for (const auto &line : records.split('\n', Qt::SkipEmptyParts)) {
            const QStringList fields = line.split('\t');
            const QString display = fields.value(0);
            const int split = display.indexOf(arrow);
            if (split < 0)
                continue;
            const QString keysText = display.left(split).trimmed();
            const QString description = display.mid(split + 1).trimmed();
            const QString dispatcher = fields.value(1).trimmed();
            const QString arg = fields.mid(2).join('\t').trimmed();
            if (description.isEmpty())
                continue;

            QString dispatch;
            if (dispatcher == "lua")
                dispatch = arg;
            else if (dispatcher == "exec")
                dispatch = LuaGen::execDispatch(arg);

            for (const auto &shown : keysText.split(" / ", Qt::SkipEmptyParts)) {
                QString key = LuaGen::canonicalKeys(shown);
                // Omarchy shows some keys by what's printed on them (MINUS for
                // code:20); the live bind with the same modifiers has the real one.
                std::optional<Bind> match;
                const int mask = modmaskOf(key);
                const QList<Bind> binds = live.value(description);
                for (const auto &b : binds)
                    if (b.modmask == mask) {
                        if (join(modsOf(b.modmask), b.key) == key) { match = b; break; }
                        if (!match) match = b;
                    }
                if (match)
                    key = join(modsOf(match->modmask), match->key);
                add(description, dispatch, key, match ? &*match : nullptr);
            }
        }
    } else {
        // Without Omarchy's records only plain commands can be repeated.
        for (const auto &[description, b] : liveOrder) {
            const QString command = liveExec.value(description);
            add(description, command.isEmpty() ? QString() : LuaGen::execDispatch(command),
                join(modsOf(b.modmask), b.key), &b);
        }
    }
    return actions;
}

QList<Action> load(Runner &runner, QString *error, const QString &cacheDirectory) {
    // Refreshes Omarchy's records for the config as it is now.
    runner.run("omarchy-menu-keybindings", {"--print"}, 20000);

    QString directory = cacheDirectory;
    if (directory.isEmpty()) {
        directory = qEnvironmentVariable("XDG_CACHE_HOME");
        if (directory.isEmpty())
            directory = QDir::homePath() + "/.cache";
        directory += "/omarchy";
    }
    QString records;
    const auto files = QDir(directory).entryInfoList({"keybindings-*.records"}, QDir::Files, QDir::Time);
    if (!files.isEmpty()) {
        QFile file(files.first().absoluteFilePath());
        if (file.open(QIODevice::ReadOnly))
            records = QString::fromUtf8(file.readAll());
    }

    const auto binds = runner.run("hyprctl", {"binds", "-j"});
    if (!binds.ok()) {
        if (error)
            *error = tr("Couldn't read the shortcuts from Hyprland: %1").arg(binds.message());
        return {};
    }
    return parse(binds.out, records);
}

QList<Action> builtinGestures() {
    const QString c = tr("Trackpad gestures");
    auto g = [&](const char *id, const char *label) {
        return Action{QStringLiteral("gesture:") + id, tr(label), {}, c, {}, {}, QString::fromLatin1(id)};
    };
    return {
        g("workspace", QT_TRANSLATE_NOOP("Controls", "Swipe between workspaces")),
        g("move", QT_TRANSLATE_NOOP("Controls", "Move the window under your fingers")),
        g("resize", QT_TRANSLATE_NOOP("Controls", "Resize the window under your fingers")),
        g("close", QT_TRANSLATE_NOOP("Controls", "Close window (follows your fingers)")),
        g("fullscreen", QT_TRANSLATE_NOOP("Controls", "Full screen (follows your fingers)")),
        g("float", QT_TRANSLATE_NOOP("Controls", "Float or tile the window")),
        g("special", QT_TRANSLATE_NOOP("Controls", "Show or hide the scratchpad")),
    };
}

QString normalizeDispatch(const QString &dispatch) {
    QString out = dispatch;
    out.remove(QRegularExpression("\\s+"));
    return out;
}

QList<Action> library() {
    QList<Action> list;
    auto add = [&](const char *category, const char *label, const QString &dispatch) {
        const QString description = tr(label);
        list << Action{idFor(description, dispatch), description, dispatch, tr(category), {}, {}, {}};
    };
    auto exec = [](const QString &command) { return LuaGen::execDispatch(command); };

    const char *windows = QT_TRANSLATE_NOOP("Controls", "Windows");
    add(windows, QT_TRANSLATE_NOOP("Controls", "Minimize window to the dock"), exec("omarchy-hyprland-window-minimize"));
    add(windows, QT_TRANSLATE_NOOP("Controls", "Close window"), "hl.dsp.window.close()");
    add(windows, QT_TRANSLATE_NOOP("Controls", "Force quit the app"), "hl.dsp.window.kill()");
    add(windows, QT_TRANSLATE_NOOP("Controls", "Maximize window"), "hl.dsp.window.fullscreen({ mode = \"maximized\" })");
    add(windows, QT_TRANSLATE_NOOP("Controls", "Full screen"), "hl.dsp.window.fullscreen({ mode = \"fullscreen\" })");
    add(windows, QT_TRANSLATE_NOOP("Controls", "Float or tile window"), "hl.dsp.window.float({ action = \"toggle\" })");
    add(windows, QT_TRANSLATE_NOOP("Controls", "Center window"), "hl.dsp.window.center()");
    add(windows, QT_TRANSLATE_NOOP("Controls", "Keep window on every workspace"), "hl.dsp.window.pin({ action = \"toggle\" })");
    add(windows, QT_TRANSLATE_NOOP("Controls", "Pop window out (float & pin)"), exec("omarchy-hyprland-window-pop"));
    add(windows, QT_TRANSLATE_NOOP("Controls", "Next window"), "hl.dsp.window.cycle_next()");
    add(windows, QT_TRANSLATE_NOOP("Controls", "Previous window"), "hl.dsp.window.cycle_next({ next = false })");
    add(windows, QT_TRANSLATE_NOOP("Controls", "Move window left"), "hl.dsp.window.move({ direction = \"l\" })");
    add(windows, QT_TRANSLATE_NOOP("Controls", "Move window right"), "hl.dsp.window.move({ direction = \"r\" })");
    add(windows, QT_TRANSLATE_NOOP("Controls", "Move window up"), "hl.dsp.window.move({ direction = \"u\" })");
    add(windows, QT_TRANSLATE_NOOP("Controls", "Move window down"), "hl.dsp.window.move({ direction = \"d\" })");
    add(windows, QT_TRANSLATE_NOOP("Controls", "Close all windows"), exec("omarchy-hyprland-window-close-all"));

    const char *spaces = QT_TRANSLATE_NOOP("Controls", "Workspaces & monitors");
    add(spaces, QT_TRANSLATE_NOOP("Controls", "Next workspace"), "hl.dsp.focus({ workspace = \"m+1\" })");
    add(spaces, QT_TRANSLATE_NOOP("Controls", "Previous workspace"), "hl.dsp.focus({ workspace = \"m-1\" })");
    add(spaces, QT_TRANSLATE_NOOP("Controls", "Move window to next workspace"), "hl.dsp.window.move({ workspace = \"m+1\" })");
    add(spaces, QT_TRANSLATE_NOOP("Controls", "Move window to previous workspace"), "hl.dsp.window.move({ workspace = \"m-1\" })");
    add(spaces, QT_TRANSLATE_NOOP("Controls", "Toggle scratchpad"), "hl.dsp.workspace.toggle_special(\"scratchpad\")");
    add(spaces, QT_TRANSLATE_NOOP("Controls", "Cycle workspace layout"), exec("omarchy-hyprland-workspace-layout-toggle"));
    for (int n = 1; n <= 10; ++n) {
        list << Action{idFor(tr("Switch to workspace %1").arg(n), QStringLiteral("o.workspaces.focus(%1)").arg(n)),
                       tr("Switch to workspace %1").arg(n), QStringLiteral("o.workspaces.focus(%1)").arg(n), tr(spaces), {}, {}, {}};
        list << Action{idFor(tr("Move window to workspace %1").arg(n), QStringLiteral("o.workspaces.move_window(%1)").arg(n)),
                       tr("Move window to workspace %1").arg(n), QStringLiteral("o.workspaces.move_window(%1)").arg(n), tr(spaces), {}, {}, {}};
    }

    const char *capture = QT_TRANSLATE_NOOP("Controls", "Screenshots & recording");
    add(capture, QT_TRANSLATE_NOOP("Controls", "Screenshot"), exec("omarchy-capture-screenshot"));
    add(capture, QT_TRANSLATE_NOOP("Controls", "Screenshot of an area"), exec("omarchy-capture-screenshot region"));
    add(capture, QT_TRANSLATE_NOOP("Controls", "Screenshot of a window"), exec("omarchy-capture-screenshot windows"));
    add(capture, QT_TRANSLATE_NOOP("Controls", "Screenshot of the whole screen"), exec("omarchy-capture-screenshot fullscreen"));
    add(capture, QT_TRANSLATE_NOOP("Controls", "Scrolling screenshot"), exec("omarchy-capture-screenshot scroll"));
    add(capture, QT_TRANSLATE_NOOP("Controls", "Screenrecording"),
        exec("omarchy-capture-screenrecording --stop-recording || omarchy-menu toggle trigger.capture.screenrecord"));
    add(capture, QT_TRANSLATE_NOOP("Controls", "Color picker"), exec("pkill hyprpicker || hyprpicker -a"));
    add(capture, QT_TRANSLATE_NOOP("Controls", "Extract text (OCR) from screenshot"), exec("omarchy-capture-text"));

    const char *system = QT_TRANSLATE_NOOP("Controls", "System & menus");
    add(system, QT_TRANSLATE_NOOP("Controls", "Lock screen"), exec("omarchy-system-lock"));
    add(system, QT_TRANSLATE_NOOP("Controls", "Sleep"), exec("systemctl suspend"));
    add(system, QT_TRANSLATE_NOOP("Controls", "Log out"), exec("omarchy-system logout"));
    add(system, QT_TRANSLATE_NOOP("Controls", "Restart"), exec("omarchy-system reboot"));
    add(system, QT_TRANSLATE_NOOP("Controls", "Shut down"), exec("omarchy-system shutdown"));
    add(system, QT_TRANSLATE_NOOP("Controls", "Omarchy menu"), "hl.dsp.global(\"omarchy:menu.root\")");
    add(system, QT_TRANSLATE_NOOP("Controls", "Apps"), exec("omarchy-shell omarchy.dock apps"));
    add(system, QT_TRANSLATE_NOOP("Controls", "Toggle night light"), exec("omarchy-toggle-nightlight"));
    add(system, QT_TRANSLATE_NOOP("Controls", "Toggle silencing notifications"), exec("omarchy-toggle-notification-silencing"));
    add(system, QT_TRANSLATE_NOOP("Controls", "Open notification history"), "hl.dsp.global(\"omarchy:ipc.notifications.showHistory\")");
    add(system, QT_TRANSLATE_NOOP("Controls", "Clipboard manager"), "hl.dsp.global(\"omarchy:panel.omarchy.clipboard\")");
    add(system, QT_TRANSLATE_NOOP("Controls", "Open Tweaks"), exec("uwsm-app -- tweaks"));
    add(system, QT_TRANSLATE_NOOP("Controls", "Toggle Wi-Fi"), exec("tweaks wifi toggle --notify"));
    add(system, QT_TRANSLATE_NOOP("Controls", "Toggle hotspot"), exec("tweaks hotspot toggle --notify"));
    return list;
}

} // namespace Controls
