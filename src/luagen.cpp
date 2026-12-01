#include "luagen.h"

#include <QMap>
#include <QRegularExpression>
#include <QSet>

#include "schema.h"

namespace LuaGen {

QString quote(const QString &text) {
    QString out;
    out.reserve(text.size() + 2);
    out += '"';
    for (const QChar c : text) {
        switch (c.unicode()) {
        case '\\': out += "\\\\"; break;
        case '"': out += "\\\""; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default:
            if (c.unicode() < 0x20)
                out += QStringLiteral("\\%1").arg(int(c.unicode()), 3, 10, QChar(u'0'));
            else
                out += c;
        }
    }
    out += '"';
    return out;
}

QString literal(const QVariant &value) {
    switch (value.typeId()) {
    case QMetaType::Bool:
        return value.toBool() ? "true" : "false";
    case QMetaType::Int:
    case QMetaType::LongLong:
    case QMetaType::UInt:
    case QMetaType::ULongLong:
        return QString::number(value.toLongLong());
    case QMetaType::Double:
    case QMetaType::Float: {
        const double d = value.toDouble();
        if (d == qRound64(d))
            return QString::number(qRound64(d));
        return QString::number(d, 'g', 10);
    }
    case QMetaType::QVariantMap:
        // A Lua table typed on the Advanced page, like a gradient.
        if (value.toMap().contains("@lua"))
            return value.toMap().value("@lua").toString();
        return "{}";
    default:
        return quote(value.toString());
    }
}

QStringList luaPath(const QString &option) {
    QStringList parts = option.split(':', Qt::SkipEmptyParts);
    for (auto &part : parts)
        part.replace('-', '_');
    return parts;
}

QString execDispatch(const QString &command) {
    return "hl.dsp.exec_cmd(" + quote(command) + ")";
}

QString canonicalKeys(const QString &keys) {
    const QStringList parts = keys.split('+');
    if (parts.isEmpty())
        return {};
    // The last part is the key; everything before it is modifiers, which
    // Omarchy's own listing separates with spaces ("SUPER CTRL + C").
    QString key = parts.last().trimmed();
    QStringList rawMods;
    for (int i = 0; i < parts.size() - 1; ++i)
        rawMods << parts[i].split(QRegularExpression("\\s+"), Qt::SkipEmptyParts);
    // "SUPER + +" style trailing plus: the key itself is a plus.
    if (key.isEmpty() && parts.size() > 1)
        key = "plus";

    static const QStringList order{"SUPER", "CTRL", "ALT", "SHIFT"};
    QSet<QString> mods;
    for (QString m : rawMods) {
        m = m.toUpper();
        if (m == "WIN" || m == "META" || m == "MOD4" || m == "LOGO")
            m = "SUPER";
        else if (m == "CONTROL")
            m = "CTRL";
        else if (m == "MOD1")
            m = "ALT";
        mods.insert(m);
    }
    QStringList out;
    for (const auto &m : order)
        if (mods.remove(m))
            out << m;
    QStringList rest(mods.begin(), mods.end());
    rest.sort();
    out << rest;

    if (key.size() == 1)
        key = key.toUpper();
    out << key;
    return out.join(" + ");
}

const QStringList &directions() {
    static const QStringList list{"left", "right", "up", "down", "horizontal", "vertical", "swipe", "pinchin", "pinchout", "pinch"};
    return list;
}

bool directionsOverlap(const QString &a, const QString &b) {
    if (a == b)
        return true;
    static const QMap<QString, QStringList> covers{
        {"swipe", {"left", "right", "up", "down", "horizontal", "vertical"}},
        {"horizontal", {"left", "right"}},
        {"vertical", {"up", "down"}},
        {"pinch", {"pinchin", "pinchout"}},
    };
    return covers.value(a).contains(b) || covers.value(b).contains(a);
}

namespace {

// Hyprland's options as nested Lua tables, "decoration:blur:size" becoming
// decoration = { blur = { size = 8 } }.
struct Node {
    QMap<QString, Node> children;
    QString value;
    bool leaf = false;
};

QString tableKey(const QString &name) {
    static const QRegularExpression identifier("^[A-Za-z_][A-Za-z0-9_]*$");
    return identifier.match(name).hasMatch() ? name : "[" + quote(name) + "]";
}

void print(const Node &node, int depth, QString &out) {
    const QString pad(depth * 2, ' ');
    for (auto it = node.children.begin(); it != node.children.end(); ++it) {
        if (it->leaf) {
            out += pad + tableKey(it.key()) + " = " + it->value + ",\n";
        } else {
            out += pad + tableKey(it.key()) + " = {\n";
            print(*it, depth + 1, out);
            out += pad + "},\n";
        }
    }
}

// Choices of numeric Hyprland options are stored as their text ("1"), so
// they're written back as numbers.
QString optionLiteral(const QString &option, const QVariant &value) {
    if (const auto *s = Schema::find(option); s && s->kind == Schema::Kind::Choice) {
        static const QRegularExpression integer("^-?\\d+$");
        if (integer.match(value.toString()).hasMatch())
            return value.toString();
    }
    return literal(value);
}

QString bindOptions(const QVariantMap &opts) {
    QStringList parts;
    for (auto it = opts.begin(); it != opts.end(); ++it)
        if (it.value().toBool())
            parts << it.key() + " = true";
    return parts.isEmpty() ? QString() : ", { " + parts.join(", ") + " }";
}

QString bindLine(const QString &keys, const QString &description, const QString &dispatch, const QVariantMap &opts) {
    return "o.bind(" + quote(canonicalKeys(keys)) + ", " + quote(description) + ", " + dispatch + bindOptions(opts) + ")\n";
}

} // namespace

QString generate(const Store &store) {
    QString out;
    out += "-- Written by Tweaks (https://github.com/DHIMANvivek/omarchy-shortcuts).\n"
           "-- Tweaks replaces this file on every save. Change these settings in the app,\n"
           "-- or with `tweaks set`; put your own Lua in the other files in this folder.\n";

    if (!store.options.isEmpty()) {
        Node root;
        for (auto it = store.options.begin(); it != store.options.end(); ++it) {
            Node *node = &root;
            for (const auto &part : luaPath(it.key()))
                node = &node->children[part];
            node->leaf = true;
            node->value = optionLiteral(it.key(), it.value());
        }
        out += "\nhl.config({\n";
        print(root, 1, out);
        out += "})\n";
    }

    // Keys first come off every action that had them, then go back on: the
    // actions that only shared a key, then the ones that moved to it.
    QStringList unbinds;
    QString kept, binds, gestures;
    QSet<QString> keptSeen;
    bool needsOnce = false;
    for (const auto &c : store.controls) {
        if (c.keysChanged && c.builtin.isEmpty()) {
            for (const auto &k : c.originalKeys + c.keys) {
                const QString key = canonicalKeys(k);
                if (!key.isEmpty() && !unbinds.contains(key))
                    unbinds << key;
            }
            for (const auto &k : c.keep) {
                const QString line = bindLine(k.keys, k.description, k.dispatch, k.opts);
                if (!k.dispatch.isEmpty() && !keptSeen.contains(line)) {
                    keptSeen.insert(line);
                    kept += line;
                }
            }
            if (!c.dispatch.isEmpty())
                for (const auto &k : c.keys)
                    binds += bindLine(k, c.description, c.dispatch, c.opts);
        }
        for (const auto &g : c.gestures) {
            QString action;
            if (!c.builtin.isEmpty()) {
                action = "action = " + quote(c.builtin);
                if (c.builtin == "special")
                    action += ", workspace = " + quote(c.workspace.isEmpty() ? "scratchpad" : c.workspace);
            } else if (!c.dispatch.isEmpty()) {
                action = "action = tweaks_once(function() hl.dispatch(" + c.dispatch + ") end)";
                needsOnce = true;
            } else {
                continue;
            }
            gestures += QStringLiteral("hl.gesture({ fingers = %1, direction = %2, %3 })\n")
                            .arg(g.fingers).arg(quote(g.direction), action);
        }
    }
    unbinds.sort();

    if (!unbinds.isEmpty() || !binds.isEmpty() || !kept.isEmpty()) {
        out += "\n-- Shortcuts\n";
        for (const auto &k : unbinds)
            out += "hl.unbind(" + quote(k) + ")\n";
        out += kept + binds;
    }
    if (!gestures.isEmpty()) {
        out += "\n-- Trackpad gestures\n";
        // A touchpad that loses a finger mid-swipe reports the gesture twice,
        // which would turn full screen on and straight back off. Each action
        // runs once, then waits a moment before it can run again.
        if (needsOnce)
            out += "local function tweaks_once(fn)\n"
                   "  local busy = false\n"
                   "  return function()\n"
                   "    if busy then return end\n"
                   "    busy = true\n"
                   "    hl.timer(function() busy = false end, { timeout = 700, type = \"oneshot\" })\n"
                   "    fn()\n"
                   "  end\n"
                   "end\n";
        out += gestures;
    }
    if (!store.startup.isEmpty()) {
        out += "\n-- Startup apps\n";
        for (const auto &command : store.startup)
            if (!command.trimmed().isEmpty())
                out += "o.launch_on_start(" + quote(command.trimmed()) + ")\n";
    }
    return out;
}

} // namespace LuaGen
