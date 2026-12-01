#include "network.h"

#include <QCoreApplication>
#include <QHash>
#include <QSet>
#include <QProcess>
#include <QStandardPaths>

#include "runner.h"

namespace {

QString tr(const char *text) {
    return QCoreApplication::translate("Network", text);
}

bool fail(QString *error, const QString &message) {
    if (error)
        *error = message;
    return false;
}

} // namespace

Network::Network(Runner &runner) : m_runner(runner) {}

QStringList Network::splitTerse(const QString &line) {
    QStringList fields;
    QString current;
    for (int i = 0; i < line.size(); ++i) {
        const QChar c = line[i];
        if (c == '\\' && i + 1 < line.size()) {
            current += line[++i];
        } else if (c == ':') {
            fields << current;
            current.clear();
        } else {
            current += c;
        }
    }
    fields << current;
    return fields;
}

QString Network::wifiDevice() {
    const auto r = m_runner.run("nmcli", {"-t", "-f", "DEVICE,TYPE", "device"});
    for (const auto &line : r.text().split('\n', Qt::SkipEmptyParts)) {
        const QStringList f = splitTerse(line);
        if (f.value(1) == "wifi")
            return f.value(0);
    }
    return {};
}

QList<Network::Profile> Network::wifiProfiles() {
    QList<Profile> out;
    const auto r = m_runner.run("nmcli", {"-t", "-f", "NAME,TYPE,TIMESTAMP,ACTIVE,DEVICE", "connection", "show"});
    for (const auto &line : r.text().split('\n', Qt::SkipEmptyParts)) {
        const QStringList f = splitTerse(line);
        if (f.value(1) != "802-11-wireless")
            continue;
        Profile p;
        p.name = f.value(0);
        p.used = f.value(2).toLongLong();
        p.active = f.value(3) == "yes";
        p.device = f.value(4);
        const auto details = m_runner.run("nmcli", {"-g", "802-11-wireless.ssid,802-11-wireless.mode", "connection", "show", p.name});
        const QStringList values = details.text().split('\n');
        p.ssid = values.value(0);
        p.mode = values.value(1);
        out << p;
    }
    return out;
}

Network::Profile Network::hotspotProfile() {
    Profile best;
    for (const auto &p : wifiProfiles()) {
        if (p.mode != "ap")
            continue;
        if (p.active)
            return p;
        if (best.name.isEmpty() || p.used > best.used)
            best = p;
    }
    return best;
}

QVariantMap Network::status() {
    QVariantMap out;
    out["wifi"] = m_runner.run("nmcli", {"radio", "wifi"}).text() == "enabled";
    const QString device = wifiDevice();
    out["device"] = device;
    out["available"] = !device.isEmpty();

    const auto devices = m_runner.run("nmcli", {"-t", "-f", "DEVICE,TYPE,STATE,CONNECTION", "device"});
    bool wired = false;
    QString connection;
    for (const auto &line : devices.text().split('\n', Qt::SkipEmptyParts)) {
        const QStringList f = splitTerse(line);
        if (f.value(1) == "ethernet" && f.value(2) == "connected")
            wired = true;
        if (f.value(0) == device && f.value(2) == "connected")
            connection = f.value(3);
    }
    out["wired"] = wired;

    const Profile hotspot = hotspotProfile();
    const bool hotspotOn = hotspot.active && hotspot.name == connection;
    out["hotspotOn"] = hotspotOn;
    out["hotspotName"] = hotspot.name;
    out["hotspotSsid"] = hotspot.ssid;
    out["connection"] = hotspotOn ? QString() : connection;
    if (!connection.isEmpty() && !hotspotOn) {
        const auto ssid = m_runner.run("nmcli", {"-g", "802-11-wireless.ssid", "connection", "show", connection});
        out["ssid"] = ssid.text().isEmpty() ? connection : ssid.text();
    }
    return out;
}

QVariantList Network::networks(bool rescan) {
    const QSet<QString> known = [this] {
        QSet<QString> set;
        for (const auto &p : wifiProfiles())
            if (p.mode != "ap")
                set.insert(p.ssid);
        return set;
    }();
    const auto r = m_runner.run("nmcli", {"-t", "-f", "IN-USE,SSID,SIGNAL,SECURITY", "device", "wifi", "list",
                                          "--rescan", rescan ? "yes" : "auto"}, 20000);
    QHash<QString, QVariantMap> best;
    for (const auto &line : r.text().split('\n', Qt::SkipEmptyParts)) {
        const QStringList f = splitTerse(line);
        const QString ssid = f.value(1);
        if (ssid.isEmpty())
            continue; // Hidden networks have no name to show.
        const int signal = f.value(2).toInt();
        const QString security = f.value(3).trimmed();
        QVariantMap entry{{"ssid", ssid}, {"signal", signal},
                          {"secure", !security.isEmpty() && security != "--"},
                          {"inUse", f.value(0).trimmed() == "*"},
                          {"known", known.contains(ssid)}};
        if (!best.contains(ssid) || best[ssid]["signal"].toInt() < signal || entry["inUse"].toBool())
            best[ssid] = entry;
    }
    QVariantList out;
    for (const auto &entry : best)
        out << entry;
    std::sort(out.begin(), out.end(), [](const QVariant &a, const QVariant &b) {
        const auto x = a.toMap(), y = b.toMap();
        if (x["inUse"] != y["inUse"])
            return x["inUse"].toBool();
        return x["signal"].toInt() > y["signal"].toInt();
    });
    return out;
}

QVariantMap Network::hotspotSettings() {
    const Profile p = hotspotProfile();
    if (p.name.isEmpty())
        return {{"ssid", QString()}, {"password", QString()}, {"band", QString()}, {"saved", false}};
    // -s includes the password, which NetworkManager gives the logged-in user.
    const auto r = m_runner.run("nmcli", {"-s", "-g", "802-11-wireless.ssid,802-11-wireless-security.psk,802-11-wireless.band",
                                          "connection", "show", p.name});
    const QStringList v = r.text().split('\n');
    return {{"ssid", v.value(0)}, {"password", v.value(1)}, {"band", v.value(2)}, {"saved", true}, {"profile", p.name}};
}

bool Network::setWifi(bool on, QString *error) {
    const auto r = m_runner.run("nmcli", {"radio", "wifi", on ? "on" : "off"});
    return r.ok() || fail(error, r.message());
}

bool Network::connect(const QString &ssid, const QString &password, QString *error) {
    // A saved network comes back with what it already knows.
    for (const auto &p : wifiProfiles())
        if (p.ssid == ssid && p.mode != "ap") {
            const auto r = m_runner.run("nmcli", {"connection", "up", "id", p.name}, 45000);
            if (r.ok())
                return true;
            if (password.isEmpty())
                return fail(error, tr("Couldn't join %1: %2").arg(ssid, r.message()));
        }
    QStringList args{"device", "wifi", "connect", ssid};
    if (!password.isEmpty())
        args << "password" << password;
    const auto r = m_runner.run("nmcli", args, 45000);
    if (r.ok())
        return true;
    const QString message = r.message();
    if (message.contains("Secrets were required") || message.contains("802-1X") || message.contains("password"))
        return fail(error, tr("%1 needs the right password.").arg(ssid));
    return fail(error, tr("Couldn't join %1: %2").arg(ssid, message));
}

bool Network::disconnect(QString *error) {
    const QString device = wifiDevice();
    const auto r = m_runner.run("nmcli", {"device", "disconnect", device});
    return r.ok() || fail(error, r.message());
}

bool Network::forget(const QString &ssid, QString *error) {
    for (const auto &p : wifiProfiles())
        if (p.ssid == ssid && p.mode != "ap") {
            const auto r = m_runner.run("nmcli", {"connection", "delete", "id", p.name});
            if (!r.ok())
                return fail(error, r.message());
        }
    return true;
}

bool Network::setHotspot(bool on, QString *error) {
    const Profile p = hotspotProfile();
    if (!on) {
        if (!p.active)
            return true;
        const auto r = m_runner.run("nmcli", {"connection", "down", "id", p.name});
        return r.ok() || fail(error, r.message());
    }
    if (p.name.isEmpty())
        return fail(error, tr("Set a name and password for the hotspot first."));
    if (!m_runner.run("nmcli", {"radio", "wifi"}).text().contains("enabled"))
        m_runner.run("nmcli", {"radio", "wifi", "on"});
    const auto r = m_runner.run("nmcli", {"connection", "up", "id", p.name}, 45000);
    return r.ok() || fail(error, tr("The hotspot didn't start: %1").arg(r.message()));
}

bool Network::startHotspot(const QString &ssid, const QString &password, const QString &band, QString *error) {
    if (ssid.trimmed().isEmpty())
        return fail(error, tr("Give the hotspot a name."));
    if (password.size() < 8 || password.size() > 63)
        return fail(error, tr("The hotspot password needs 8 to 63 characters."));
    if (!band.isEmpty() && band != "a" && band != "bg")
        return fail(error, tr("Pick a band: Auto, 2.4 GHz or 5 GHz."));
    if (!m_runner.run("nmcli", {"radio", "wifi"}).text().contains("enabled"))
        m_runner.run("nmcli", {"radio", "wifi", "on"});

    const Profile p = hotspotProfile();
    if (!p.name.isEmpty()) {
        // Keep the saved profile, with the new settings.
        const auto m = m_runner.run("nmcli", {"connection", "modify", p.name, "802-11-wireless.ssid", ssid.trimmed(),
                                              "802-11-wireless-security.key-mgmt", "wpa-psk",
                                              "802-11-wireless-security.psk", password, "802-11-wireless.band", band});
        if (!m.ok())
            return fail(error, tr("Couldn't save the hotspot settings: %1").arg(m.message()));
        if (p.active)
            m_runner.run("nmcli", {"connection", "down", "id", p.name});
        const auto r = m_runner.run("nmcli", {"connection", "up", "id", p.name}, 45000);
        return r.ok() || fail(error, tr("The hotspot didn't start: %1").arg(r.message()));
    }
    QStringList args{"device", "wifi", "hotspot", "ifname", wifiDevice(), "con-name", "Hotspot",
                     "ssid", ssid.trimmed(), "password", password};
    if (!band.isEmpty())
        args << "band" << band;
    const auto r = m_runner.run("nmcli", args, 45000);
    return r.ok() || fail(error, tr("The hotspot didn't start: %1").arg(r.message()));
}

QString Network::qrPayload(const QString &ssid, const QString &password) {
    // Escaped like omarchy-network-qr, which follows the Wi-Fi QR format.
    auto escape = [](QString v) {
        v.replace("\\", "\\\\");
        v.replace(";", "\\;");
        v.replace(",", "\\,");
        v.replace(":", "\\:");
        v.replace("\"", "\\\"");
        return v;
    };
    const QString security = password.isEmpty() ? "nopass" : "WPA";
    QString payload = "WIFI:T:" + security + ";S:" + escape(ssid) + ";";
    if (!password.isEmpty())
        payload += "P:" + escape(password) + ";";
    return payload + ";";
}

QByteArray Network::qrPng(const QString &payload, QString *error) {
    if (QStandardPaths::findExecutable("qrencode").isEmpty()) {
        fail(error, tr("Install qrencode to show a QR code."));
        return {};
    }
    QProcess process;
    process.start("qrencode", {"--type", "PNG", "--size", "10", "--margin", "2", "--output", "-"});
    if (!process.waitForStarted(2000)) {
        fail(error, process.errorString());
        return {};
    }
    process.write(payload.toUtf8());
    process.closeWriteChannel();
    if (!process.waitForFinished(5000) || process.exitCode() != 0) {
        fail(error, QString::fromUtf8(process.readAllStandardError()).trimmed());
        return {};
    }
    return process.readAllStandardOutput();
}
