#pragma once

#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

class Runner;

// Wi-Fi and the personal hotspot, through NetworkManager's nmcli. The hotspot
// is the Wi-Fi card in access-point mode sharing the laptop's other
// connection; while it's on, the card can't join another Wi-Fi network.
class Network {
public:
    explicit Network(Runner &runner);

    // wifi: radio on; device: the Wi-Fi card; connection / ssid: what it's on;
    // hotspotOn, hotspotName, hotspotSsid, hotspotBand; wired: on Ethernet.
    QVariantMap status();
    // Nearby networks, strongest first, one entry per name: ssid, signal
    // (0-100), secure, inUse, known (saved).
    QVariantList networks(bool rescan);
    // The hotspot's saved name, password and band ("" auto, "bg", "a").
    QVariantMap hotspotSettings();

    bool setWifi(bool on, QString *error);
    bool connect(const QString &ssid, const QString &password, QString *error);
    bool disconnect(QString *error);
    bool forget(const QString &ssid, QString *error);
    bool setHotspot(bool on, QString *error);
    // Saves new settings, and turns the hotspot on with them.
    bool startHotspot(const QString &ssid, const QString &password, const QString &band, QString *error);

    // The text phones read from a Wi-Fi QR code, and the code itself as a PNG
    // (from qrencode; the password goes in on stdin, never the command line).
    static QString qrPayload(const QString &ssid, const QString &password);
    static QByteArray qrPng(const QString &payload, QString *error);

    // nmcli's terse output escapes ':' and '\' in values; this splits a line
    // into its fields.
    static QStringList splitTerse(const QString &line);

private:
    struct Profile {
        QString name, ssid, mode, device;
        qint64 used = 0;
        bool active = false;
    };
    QList<Profile> wifiProfiles();
    QString wifiDevice();
    // The hotspot profile: the active one, else the one used most recently.
    Profile hotspotProfile();

    Runner &m_runner;
};
