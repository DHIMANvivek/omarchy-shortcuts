#include "applier.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QStandardPaths>

#include "luagen.h"
#include "runner.h"
#include "schema.h"

namespace {

QString tr(const char *text) {
    return QCoreApplication::translate("Applier", text);
}

const QRegularExpression &requirePattern() {
    static const QRegularExpression pattern(R"re(require\s*\(?\s*["']hypr\.tweaks["'])re");
    return pattern;
}

// Hyprland's error text starts with the file path and line; people only need
// what went wrong.
QString plainError(const QString &text) {
    QString out = text.trimmed();
    out.remove(QRegularExpression("^error:\\s*"));
    // Everything up to the last "file:line:" (or "[C]:-1:") is where, not what.
    out.remove(QRegularExpression("^.*:-?\\d+:\\s*", QRegularExpression::DotMatchesEverythingOption));
    return out.trimmed();
}

// What tweaks.lua holds when there's nothing to save into it yet. hyprland.lua
// requires it once Tweaks has added its line, so it must always exist: a
// missing file stops everything after that line in hyprland.lua from loading.
const QByteArray &emptyTweaksLua() {
    static const QByteArray text = "-- Settings from the Tweaks app. Nothing saved here yet.\n";
    return text;
}

// A config error without its line number. Adding the require line moves every
// later line of hyprland.lua down one, and an error the desktop already had
// mustn't look new just because its line number changed.
QString withoutLineNumbers(const QString &error) {
    static const QRegularExpression lineNumber(R"re((\.lua):\d+)re");
    QString out = error;
    return out.replace(lineNumber, "\\1");
}

} // namespace

// The Lua that tries a candidate file in the live Hyprland. The gestures that
// are live now came from the last save, so the candidate's own copies would
// collide with them ("Previous DOWN shadows new DOWN"). During the check each
// gesture gets four more fingers (Tweaks offers 3-5, Hyprland allows up to 9):
// nothing anyone can perform, and still fully checked. The reload after the
// check puts the real ones back.
QString Applier::checkCode(const QString &candidate) {
    return "local real = hl.gesture "
           "hl.gesture = function(opts) "
           "local copy = {} for k, v in pairs(opts) do copy[k] = v end "
           "copy.fingers = (copy.fingers or 3) + 4 "
           "return real(copy) end "
           "local ok, err = pcall(dofile, " + LuaGen::quote(candidate) + ") "
           "hl.gesture = real "
           "if not ok then error(err, 0) end";
}


Paths Paths::defaults() {
    const QString config = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
    QString state = qEnvironmentVariable("XDG_STATE_HOME");
    if (state.isEmpty())
        state = QDir::homePath() + "/.local/state";
    return {config + "/hypr", state + "/tweaks",
            QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + "/tweaks",
            config + "/omarchy/shell.json"};
}

Applier::Applier(Runner &runner, Paths paths) : m_runner(runner), m_paths(std::move(paths)) {}

bool Applier::writeAtomically(const QString &path, const QByteArray &data, QString *error) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    // A symlinked dotfile stays a symlink: write where it points.
    const QFileInfo info(path);
    const QString target = info.isSymLink() ? info.canonicalFilePath() : path;
    QSaveFile file(target);
    if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size() || !file.commit()) {
        if (error)
            *error = tr("Couldn't write %1: %2").arg(path, file.errorString());
        return false;
    }
    return true;
}

QString Applier::backup(const QString &file, const QString &name) {
    if (!QFileInfo::exists(file))
        return {};
    const QString directory = m_paths.stateDir + "/backups";
    QDir().mkpath(directory);
    const QString stamp = QDateTime::currentDateTime().toString("yyyyMMdd-HHmmss-zzz");
    const QString target = QStringLiteral("%1/%2.%3").arg(directory, name, stamp);
    QFile::copy(file, target);
    // Twenty of each is plenty to step back through, without piling up forever.
    auto old = QDir(directory).entryInfoList({name + ".*"}, QDir::Files, QDir::Time);
    for (int i = 20; i < old.size(); ++i)
        QFile::remove(old[i].absoluteFilePath());
    return target;
}

QString Applier::lastBackup() const {
    const auto list = QDir(m_paths.stateDir + "/backups").entryInfoList({"tweaks.lua.*"}, QDir::Files, QDir::Time);
    return list.isEmpty() ? QString() : list.first().absoluteFilePath();
}

bool Applier::hasRequire() const {
    QFile file(m_paths.hyprlandLua());
    return file.open(QIODevice::ReadOnly) && requirePattern().match(QString::fromUtf8(file.readAll())).hasMatch();
}

bool Applier::repair() {
    if (!hasRequire() || QFileInfo::exists(m_paths.tweaksLua()))
        return false;
    // hyprland.lua loads a tweaks.lua that isn't there (an earlier version
    // could remove it while keeping the line): put an empty one back.
    if (!writeAtomically(m_paths.tweaksLua(), emptyTweaksLua(), nullptr))
        return false;
    if (m_runner.inHyprland())
        m_runner.run("hyprctl", {"reload", "config-only"});
    return true;
}

bool Applier::ensureRequire(QString *error) {
    QFile file(m_paths.hyprlandLua());
    if (!file.exists()) {
        if (error)
            *error = tr("There's no %1. Tweaks needs Hyprland's Lua config, which Omarchy sets up.").arg(m_paths.hyprlandLua());
        return false;
    }
    if (!file.open(QIODevice::ReadOnly)) {
        if (error)
            *error = file.errorString();
        return false;
    }
    const QString text = QString::fromUtf8(file.readAll());
    file.close();
    if (requirePattern().match(text).hasMatch())
        return true;

    // Loaded with the person's other overrides, after Omarchy's defaults so it
    // wins over them, and before Omarchy's toggles so those keep working.
    const QString line = "require(\"hypr.tweaks\") -- Settings from the Tweaks app.";
    QStringList lines = text.split('\n');
    int at = -1;
    for (int i = 0; i < lines.size(); ++i)
        if (lines[i].contains(QRegularExpression(R"re(^\s*require\s*\(?\s*["']hypr\.autostart["'])re")))
            at = i + 1;
    if (at < 0)
        for (int i = 0; i < lines.size(); ++i)
            if (lines[i].contains(QRegularExpression(R"re(^\s*require\s*\(?\s*["']default\.hypr\.toggles["'])re"))) {
                at = i;
                break;
            }
    if (at < 0) {
        while (!lines.isEmpty() && lines.last().trimmed().isEmpty())
            lines.removeLast();
        lines << "" << line << "";
    } else {
        lines.insert(at, line);
    }
    backup(m_paths.hyprlandLua(), "hyprland.lua");
    return writeAtomically(m_paths.hyprlandLua(), lines.join('\n').toUtf8(), error);
}

QStringList Applier::configErrors() {
    const auto r = m_runner.run("hyprctl", {"configerrors"});
    QStringList out;
    for (const auto &line : r.text().split('\n', Qt::SkipEmptyParts))
        if (!line.trimmed().isEmpty())
            out << line.trimmed();
    return out;
}

Applier::Outcome Applier::apply(const Store &store, const QVariantMap &shellChanges) {
    Outcome outcome;
    const QByteArray lua = LuaGen::generate(store).toUtf8();
    const QString target = m_paths.tweaksLua();

    QByteArray previous;
    bool hadFile = false;
    {
        QFile file(target);
        if (file.open(QIODevice::ReadOnly)) {
            previous = file.readAll();
            hadFile = true;
        }
    }
    const bool live = m_runner.inHyprland();
    const bool changed = !hadFile || previous != lua || !hasRequire();

    if (changed) {
        // Run the new file in the live Hyprland first. It says exactly what's
        // wrong (an unknown option, a value of the wrong type, a bad gesture),
        // and nothing has been saved yet.
        if (live) {
            const QString candidate = m_paths.cacheDir + "/candidate.lua";
            QString error;
            if (!writeAtomically(candidate, lua, &error))
                return {false, error, {}, false};
            const auto check = m_runner.run("hyprctl", {"eval", checkCode(candidate)});
            if (!check.ok() || check.text().startsWith("error")) {
                // Undo whatever the check had applied before it stopped.
                m_runner.run("hyprctl", {"reload", "config-only"});
                return {false, tr("Hyprland didn't accept this: %1").arg(plainError(check.message())), {}, true};
            }
        }

        const QStringList before = live ? configErrors() : QStringList();
        backup(target, "tweaks.lua");
        QString error;
        if (!writeAtomically(target, lua, &error))
            return {false, error, {}, false};
        if (!ensureRequire(&error)) {
            outcome.warnings << error;
        }

        if (live) {
            m_runner.run("hyprctl", {"reload", "config-only"});
            outcome.reloaded = true;
            QStringList added;
            QSet<QString> old;
            for (const auto &e : before)
                old.insert(withoutLineNumbers(e));
            for (const auto &e : configErrors())
                if (!old.contains(withoutLineNumbers(e)))
                    added << e;
            if (!added.isEmpty()) {
                // Put the last good file back so the desktop stays as it was.
                // With no earlier file, an empty one: hyprland.lua requires it now.
                writeAtomically(target, hadFile ? previous : emptyTweaksLua(), nullptr);
                m_runner.run("hyprctl", {"reload", "config-only"});
                return {false, tr("Hyprland reported a problem, so nothing was changed: %1").arg(plainError(added.join("; "))), {}, true};
            }
        }
    }

    // Omarchy and GNOME settings go through their own commands.
    for (auto it = shellChanges.begin(); it != shellChanges.end(); ++it) {
        const auto *s = Schema::find(it.key());
        if (!s)
            continue;
        QString value = it.value().toString();
        if (s->kind == Schema::Kind::Bool)
            value = it.value().toBool() ? "on" : "off";
        Runner::Result r;
        if (s->target == Schema::Target::Omarchy) {
            QStringList command = s->write;
            for (auto &part : command)
                part.replace("%1", value);
            const QString program = command.takeFirst();
            r = m_runner.run(program, command, 20000);
        } else if (s->target == Schema::Target::GSettings) {
            r = m_runner.run("gsettings", {"set", s->gschema, s->gkey, it.value().toString()});
        }
        if (!r.ok())
            outcome.warnings << tr("%1: %2").arg(QCoreApplication::translate("Schema", s->label), r.message());
    }
    return outcome;
}

QVariant Applier::readOption(const QString &option) {
    const auto r = m_runner.run("hyprctl", {"getoption", option, "-j"});
    if (!r.ok())
        return {};
    const QJsonObject o = QJsonDocument::fromJson(r.out).object();
    if (o.contains("bool"))
        return o.value("bool").toBool();
    if (o.contains("int"))
        return o.value("int").toInt();
    if (o.contains("float"))
        return o.value("float").toDouble();
    if (o.contains("css")) {
        // Gaps read as "5 5 5 5"; the sliders show one number for all sides.
        return o.value("css").toString().section(' ', 0, 0).toInt();
    }
    if (o.contains("gradient"))
        return o.value("gradient").toString();
    if (o.contains("custom"))
        return o.value("custom").toString();
    if (o.contains("str")) {
        const QString s = o.value("str").toString();
        return s == "[[EMPTY]]" ? QString() : s;
    }
    return {};
}

QVariant Applier::readValue(const QString &id) {
    const auto *s = Schema::find(id);
    if (!s)
        return readOption(id);
    QVariant value;
    switch (s->target) {
    case Schema::Target::Hypr:
        value = readOption(s->id);
        if (s->kind == Schema::Kind::Choice && value.isValid())
            value = value.toString();
        break;
    case Schema::Target::Omarchy:
        if (s->read.value(0) == "@shell") {
            QFile file(m_paths.shellJson);
            if (file.open(QIODevice::ReadOnly)) {
                QJsonObject o = QJsonDocument::fromJson(file.readAll()).object();
                const QStringList path = s->read.value(1).split('.');
                for (int i = 0; i < path.size() - 1; ++i)
                    o = o.value(path[i]).toObject();
                const QJsonValue v = o.value(path.last());
                if (v.isString())
                    value = v.toString();
            }
        } else {
            QStringList command = s->read;
            const QString program = command.takeFirst();
            const auto r = m_runner.run(program, command);
            if (r.ok() && !r.text().isEmpty()) {
                value = r.text().section('\n', 0, 0).trimmed();
                if (s->kind == Schema::Kind::Bool)
                    value = value.toString() == "on" || value.toString() == "true";
            }
        }
        break;
    case Schema::Target::GSettings: {
        const auto r = m_runner.run("gsettings", {"get", s->gschema, s->gkey});
        if (r.ok()) {
            QString text = r.text();
            if (text.size() >= 2 && text.startsWith('\'') && text.endsWith('\''))
                text = text.mid(1, text.size() - 2);
            value = text;
        }
        break;
    }
    }
    if (!value.isValid())
        return s->fallback;
    const QVariant fitted = Schema::coerce(*s, value);
    return fitted.isValid() ? fitted : value;
}

QVariantMap Applier::readValues() {
    QVariantMap out;
    for (const auto &s : Schema::settings())
        out[s.id] = readValue(s.id);
    return out;
}
