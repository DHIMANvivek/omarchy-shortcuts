#include "store.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <QStandardPaths>

namespace {

QJsonArray strings(const QStringList &list) {
    return QJsonArray::fromStringList(list);
}

QStringList strings(const QJsonValue &value) {
    QStringList out;
    for (const auto &v : value.toArray())
        out << v.toString();
    return out;
}

} // namespace

Control *Store::control(const QString &id) {
    for (auto &c : controls)
        if (c.id == id)
            return &c;
    return nullptr;
}

const Control *Store::control(const QString &id) const {
    return const_cast<Store *>(this)->control(id);
}

QJsonObject Store::toJson() const {
    QJsonArray list;
    for (const auto &c : controls) {
        QJsonObject o{{"id", c.id}, {"description", c.description}, {"dispatch", c.dispatch}};
        if (!c.builtin.isEmpty())
            o["builtin"] = c.builtin;
        if (!c.workspace.isEmpty())
            o["workspace"] = c.workspace;
        if (c.custom)
            o["custom"] = true;
        if (!c.originalKeys.isEmpty())
            o["originalKeys"] = strings(c.originalKeys);
        if (c.keysChanged)
            o["keys"] = strings(c.keys);
        QJsonArray gestures;
        for (const auto &g : c.gestures)
            gestures << QJsonObject{{"fingers", g.fingers}, {"direction", g.direction}};
        if (!gestures.isEmpty())
            o["gestures"] = gestures;
        if (!c.opts.isEmpty())
            o["opts"] = QJsonObject::fromVariantMap(c.opts);
        QJsonArray keep;
        for (const auto &k : c.keep) {
            QJsonObject ko{{"keys", k.keys}, {"description", k.description}, {"dispatch", k.dispatch}};
            if (!k.opts.isEmpty())
                ko["opts"] = QJsonObject::fromVariantMap(k.opts);
            keep << ko;
        }
        if (!keep.isEmpty())
            o["keep"] = keep;
        list << o;
    }
    return {
        {"version", 1},
        {"options", QJsonObject::fromVariantMap(options)},
        {"controls", list},
        {"startup", strings(startup)},
    };
}

Store Store::fromJson(const QJsonObject &json) {
    Store store;
    store.options = json.value("options").toObject().toVariantMap();
    for (const auto &value : json.value("controls").toArray()) {
        const QJsonObject o = value.toObject();
        Control c;
        c.id = o.value("id").toString();
        c.description = o.value("description").toString();
        c.dispatch = o.value("dispatch").toString();
        c.builtin = o.value("builtin").toString();
        c.workspace = o.value("workspace").toString();
        c.custom = o.value("custom").toBool();
        c.originalKeys = strings(o.value("originalKeys"));
        c.keysChanged = o.contains("keys");
        c.keys = strings(o.value("keys"));
        for (const auto &g : o.value("gestures").toArray())
            c.gestures << Gesture{g.toObject().value("fingers").toInt(3), g.toObject().value("direction").toString()};
        c.opts = o.value("opts").toObject().toVariantMap();
        for (const auto &k : o.value("keep").toArray()) {
            const QJsonObject ko = k.toObject();
            c.keep << KeptBind{ko.value("keys").toString(), ko.value("description").toString(),
                               ko.value("dispatch").toString(), ko.value("opts").toObject().toVariantMap()};
        }
        if (!c.id.isEmpty())
            store.controls << c;
    }
    store.startup = strings(json.value("startup"));
    return store;
}

QString Store::defaultPath() {
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/tweaks/tweaks.json";
}

Store Store::load(const QString &path, QString *error) {
    QFile file(path);
    if (!file.exists())
        return {};
    if (!file.open(QIODevice::ReadOnly)) {
        if (error)
            *error = file.errorString();
        return {};
    }
    QJsonParseError parse;
    const auto doc = QJsonDocument::fromJson(file.readAll(), &parse);
    if (parse.error != QJsonParseError::NoError) {
        if (error)
            *error = QStringLiteral("%1 isn't valid JSON: %2").arg(path, parse.errorString());
        return {};
    }
    return fromJson(doc.object());
}

bool Store::save(const QString &path, QString *error) const {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        if (error)
            *error = file.errorString();
        return false;
    }
    file.write(QJsonDocument(toJson()).toJson(QJsonDocument::Indented));
    if (!file.commit()) {
        if (error)
            *error = file.errorString();
        return false;
    }
    return true;
}
