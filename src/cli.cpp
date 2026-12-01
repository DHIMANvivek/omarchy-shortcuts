#include "cli.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QProcess>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>
#include <cstdio>

#include "backend.h"
#include "luagen.h"
#include "schema.h"
#include "shapelock.h"
#include "network.h"

namespace Cli {

namespace {

void out(const QString &text) {
    std::fputs(text.toUtf8().constData(), stdout);
    std::fputs("\n", stdout);
}

int fail(const QString &text) {
    std::fputs(text.toUtf8().constData(), stderr);
    std::fputs("\n", stderr);
    return 1;
}

std::unique_ptr<Backend> backend() {
    auto b = std::make_unique<Backend>(std::make_shared<Runner>(), Paths::defaults(), Store::defaultPath(), QString());
    b->loadNow();
    return b;
}

// Takes --name VALUE and --json out of the arguments.
QString takeOption(QStringList &args, const QString &name) {
    const int i = args.indexOf(name);
    if (i < 0 || i + 1 >= args.size())
        return {};
    const QString value = args.at(i + 1);
    args.remove(i, 2);
    return value;
}

bool takeFlag(QStringList &args, const QString &name) {
    return args.removeAll(name) > 0;
}

int save(Backend &b, bool json) {
    const bool ok = b.saveNow();
    if (json)
        out(QJsonDocument(QJsonObject{{"ok", ok}, {"error", b.error()}, {"status", b.status()}}).toJson(QJsonDocument::Compact));
    else if (ok)
        out(b.status());
    if (!ok)
        return fail(b.error());
    return 0;
}

} // namespace

QString usage() {
    return QStringLiteral(
        "Usage: tweaks [open]                         Open the window\n"
        "       tweaks list [--json]                  Every setting and its value\n"
        "       tweaks get <id> [--json]              One setting's value\n"
        "       tweaks set <id> <value> [--json]      Change a setting and apply it\n"
        "       tweaks reset <id>                     Back to the default, and apply\n"
        "       tweaks bind <keys> <command> [--name N]       New shortcut that runs a command\n"
        "       tweaks gesture <fingers> <direction> <command> [--name N]\n"
        "                                             New gesture that runs a command\n"
        "       tweaks apply                          Write and load ~/.config/hypr/tweaks.lua again\n"
        "       tweaks lua                            Print the file Tweaks writes\n"
        "       tweaks skill install                  Teach coding agents to use these commands\n"
        "       tweaks shape status|off|update        Shape unlock on the lock screen (record it in the window)\n"
        "       tweaks wifi on|off|toggle|status      Wi-Fi, for a key or gesture (--notify shows a notification)\n"
        "       tweaks hotspot on|off|toggle|status   The personal hotspot, set up in the window\n"
        "\n"
        "Directions: left right up down pinchin pinchout (and horizontal vertical swipe pinch\n"
        "for Hyprland's own gestures). Keys look like \"SUPER + SHIFT + S\".");
}

bool handles(const QStringList &args) {
    if (args.isEmpty())
        return false;
    static const QStringList commands{"list", "get", "set", "reset", "bind", "gesture", "apply", "lua", "skill", "shape", "wifi", "hotspot",
                                      "help", "--help", "-h", "--version", "-v"};
    return commands.contains(args.first());
}

int run(const QStringList &input) {
    QStringList args = input;
    const bool json = takeFlag(args, "--json");
    const QString command = args.takeFirst();

    if (command == "help" || command == "--help" || command == "-h") {
        out(usage());
        return 0;
    }
    if (command == "--version" || command == "-v") {
        out(QCoreApplication::applicationVersion());
        return 0;
    }

    if (command == "skill") {
        if (args.value(0) != "install")
            return fail("Usage: tweaks skill install");
        QFile source(":/skill/SKILL.md");
        if (!source.open(QIODevice::ReadOnly))
            return fail("The skill isn't in this build.");
        const QString path = QDir::homePath() + "/.claude/skills/tweaks/SKILL.md";
        QDir().mkpath(QFileInfo(path).absolutePath());
        QSaveFile target(path);
        if (!target.open(QIODevice::WriteOnly) || target.write(source.readAll()) < 0 || !target.commit())
            return fail("Couldn't write " + path + ": " + target.errorString());
        out("Installed " + path);
        return 0;
    }

    if (command == "wifi" || command == "hotspot") {
        const bool notify = takeFlag(args, "--notify");
        Runner runner;
        Network net(runner);
        const QVariantMap st = net.status();
        const QString what = args.value(0, "status");
        const bool isWifi = command == "wifi";
        const bool now = isWifi ? st.value("wifi").toBool() : st.value("hotspotOn").toBool();
        if (what == "status") {
            if (json)
                out(QJsonDocument(QJsonObject::fromVariantMap(st)).toJson(QJsonDocument::Compact));
            else if (isWifi)
                out(!now ? "Off." : st.value("ssid").toString().isEmpty() ? "On, not connected."
                                                                          : "On, connected to " + st.value("ssid").toString() + ".");
            else
                out(now ? "On: " + st.value("hotspotSsid").toString() + "." : "Off.");
            return 0;
        }
        bool target;
        if (what == "on") target = true;
        else if (what == "off") target = false;
        else if (what == "toggle") target = !now;
        else return fail("Usage: tweaks " + command + " on|off|toggle|status");
        QString error;
        const bool ok = isWifi ? net.setWifi(target, &error) : net.setHotspot(target, &error);
        QString message = ok ? (isWifi ? (target ? "Wi-Fi on" : "Wi-Fi off")
                                       : (target ? "Hotspot on: " + st.value("hotspotSsid").toString() : "Hotspot off"))
                             : error;
        if (notify)
            QProcess::startDetached("notify-send", {"-a", "Tweaks", message});
        if (!ok)
            return fail(error);
        out(message + ".");
        return 0;
    }

    if (command == "shape") {
        Runner runner;
        ShapeLock lock(runner);
        const QString what = args.value(0, "status");
        QString error;
        if (what == "status") {
            const QVariantMap st = lock.status();
            if (json)
                out(QJsonDocument(QJsonObject::fromVariantMap(st)).toJson(QJsonDocument::Compact));
            else
                out(st.value("foreign").toBool() ? "You have your own lock screen copy; Tweaks leaves it alone."
                    : st.value("on").toBool() ? (st.value("outdated").toBool() ? "On (Omarchy updated its lock screen: run `tweaks shape update`)." : "On.")
                    : "Off.");
            return 0;
        }
        if (what == "off") {
            if (!lock.disable(&error))
                return fail(error);
            out("Shape unlock is off. Your lock screen is Omarchy's own again.");
            return 0;
        }
        if (what == "update") {
            if (!lock.refresh(&error))
                return fail(error);
            out("Your lock screen copy now matches Omarchy's latest one.");
            return 0;
        }
        return fail("Usage: tweaks shape status|off|update");
    }

    auto b = backend();

    if (command == "list") {
        const QVariantMap values = b->values();
        if (json) {
            QJsonArray list;
            for (const auto &s : Schema::settings())
                list << QJsonObject{{"id", s.id}, {"page", s.page},
                                    {"label", QCoreApplication::translate("Schema", s.label)},
                                    {"value", QJsonValue::fromVariant(values.value(s.id))}};
            out(QJsonDocument(list).toJson(QJsonDocument::Indented));
        } else {
            for (const auto &s : Schema::settings())
                out(QStringLiteral("%1 = %2").arg(s.id, -44).arg(values.value(s.id).toString()));
        }
        return 0;
    }

    if (command == "get") {
        const QString id = args.value(0);
        if (!Schema::find(id))
            return fail("There's no setting called " + id + ". `tweaks list` shows them all.");
        const QVariant value = b->values().value(id);
        out(json ? QJsonDocument(QJsonObject{{"id", id}, {"value", QJsonValue::fromVariant(value)}}).toJson(QJsonDocument::Compact)
                 : value.toString());
        return 0;
    }

    if (command == "set") {
        if (args.size() < 2)
            return fail("Usage: tweaks set <id> <value>");
        const QString id = args.takeFirst();
        const bool ok = Schema::find(id) ? b->setValue(id, args.join(' ')) : b->setAdvanced(id, args.join(' '));
        if (!ok)
            return fail(b->error());
        return save(*b, json);
    }

    if (command == "reset") {
        const QString id = args.value(0);
        if (Schema::find(id))
            b->resetValue(id);
        else
            b->removeAdvanced(id.trimmed().replace('.', ':'));
        return save(*b, json);
    }

    if (command == "bind") {
        const QString name = takeOption(args, "--name");
        if (args.size() < 2)
            return fail("Usage: tweaks bind <keys> <command> [--name N]");
        const QString keys = args.takeFirst();
        const QString cmd = args.join(' ');
        const QString id = b->addCustomAction(name.isEmpty() ? cmd : name, cmd);
        if (id.isEmpty() || !b->setKey(id, 0, keys))
            return fail(b->error());
        return save(*b, json);
    }

    if (command == "gesture") {
        const QString name = takeOption(args, "--name");
        if (args.size() < 3)
            return fail("Usage: tweaks gesture <fingers> <direction> <command> [--name N]");
        const int fingers = args.takeFirst().toInt();
        const QString direction = args.takeFirst();
        const QString cmd = args.join(' ');
        const QString id = b->addCustomAction(name.isEmpty() ? cmd : name, cmd);
        if (id.isEmpty() || !b->setGesture(id, fingers, direction))
            return fail(b->error());
        return save(*b, json);
    }

    if (command == "apply")
        return save(*b, json);

    if (command == "lua") {
        out(b->generatedLua());
        return 0;
    }

    return fail(usage());
}

} // namespace Cli
