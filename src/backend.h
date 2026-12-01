#pragma once

#include <QFutureWatcher>
#include <QTimer>
#include <functional>
#include <QObject>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>
#include <memory>

#include "applier.h"
#include "controls.h"
#include "runner.h"
#include "store.h"

// Everything the window shows and changes. Edits go into a draft; Save turns
// the draft into ~/.config/hypr/tweaks.lua (and Omarchy's and GNOME's own
// settings), checked by Hyprland before it's kept.
class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList pages READ pages NOTIFY pagesChanged)
    Q_PROPERTY(QVariantMap values READ values NOTIFY valuesChanged)
    Q_PROPERTY(QVariantMap edited READ edited NOTIFY valuesChanged)
    Q_PROPERTY(QVariantMap overridden READ overridden NOTIFY valuesChanged)
    Q_PROPERTY(bool dirty READ dirty NOTIFY valuesChanged)
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY valuesChanged)
    Q_PROPERTY(bool canRedo READ canRedo NOTIFY valuesChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(bool loading READ loading NOTIFY busyChanged)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    Q_PROPERTY(QString error READ error NOTIFY statusChanged)
    Q_PROPERTY(bool inHyprland READ inHyprland CONSTANT)
    Q_PROPERTY(bool firstSave READ firstSave NOTIFY valuesChanged)
    Q_PROPERTY(QVariantList actions READ actions NOTIFY actionsChanged)
    Q_PROPERTY(QStringList categories READ categories NOTIFY actionsChanged)
    Q_PROPERTY(QStringList startup READ startup NOTIFY valuesChanged)
    Q_PROPERTY(QVariantList advanced READ advanced NOTIFY valuesChanged)
    Q_PROPERTY(QStringList pinned READ pinned NOTIFY valuesChanged)
    Q_PROPERTY(QVariantList desktopApps READ desktopApps NOTIFY desktopAppsChanged)
    Q_PROPERTY(bool recording READ recording NOTIFY recordingChanged)
    Q_PROPERTY(QString generatedLua READ generatedLua NOTIFY valuesChanged)
    Q_PROPERTY(bool outdated READ outdated NOTIFY outdatedChanged)
    Q_PROPERTY(QVariantMap lockShape READ lockShape NOTIFY lockShapeChanged)
    Q_PROPERTY(bool lockBusy READ lockBusy NOTIFY lockShapeChanged)
    Q_PROPERTY(QVariantMap network READ network NOTIFY networkChanged)

public:
    explicit Backend(QObject *parent = nullptr);
    // For tests: a fake desktop, temp paths, and no background loading.
    Backend(std::shared_ptr<Runner> runner, Paths paths, QString storePath, QString cacheDirectory, QObject *parent = nullptr);
    ~Backend() override;

    QVariantList pages() const;
    QVariantMap values() const;
    QVariantMap edited() const;
    QVariantMap overridden() const;
    bool dirty() const;
    bool canUndo() const { return !m_undo.isEmpty(); }
    bool canRedo() const { return !m_redo.isEmpty(); }
    bool busy() const { return m_busy; }
    bool loading() const { return m_loading; }
    QString status() const { return m_status; }
    QString error() const { return m_error; }
    bool inHyprland() const { return m_runner->inHyprland(); }
    bool firstSave() const;
    QVariantList actions() const { return m_actionsQml; }
    QStringList categories() const { return m_categories; }
    QStringList startup() const { return m_draft.startup; }
    QVariantList advanced() const;
    QStringList pinned() const { return m_pinnedDraft; }
    QVariantList desktopApps();
    bool recording() const { return m_recording; }
    QString generatedLua() const;
    bool outdated() const { return m_outdated; }
    QVariantMap lockShape() const;
    bool lockBusy() const { return m_lockBusy; }

    // Shape unlock on the lock screen (see shapelock.h).
    Q_INVOKABLE void saveShape(const QVariantList &templates, double threshold);
    Q_INVOKABLE void turnOffShape();
    Q_INVOKABLE void refreshShape();
    Q_INVOKABLE QVariantList savedShape() const;
    Q_INVOKABLE void lockNow();

    // Wi-Fi and the hotspot (see network.h). Each runs off the window's
    // thread and then reads everything again.
    QVariantMap network() const { return m_network; }
    Q_INVOKABLE void refreshNetwork(bool rescan = false);
    Q_INVOKABLE void setWifi(bool on);
    Q_INVOKABLE void joinNetwork(const QString &ssid, const QString &password);
    Q_INVOKABLE void disconnectWifi();
    Q_INVOKABLE void forgetNetwork(const QString &ssid);
    Q_INVOKABLE void setHotspot(bool on);
    Q_INVOKABLE void saveHotspot(const QString &ssid, const QString &password, const QString &band);
    // A data: URL of the QR code phones scan to join, or "" with the reason in network.error.
    Q_INVOKABLE QString wifiQr(const QString &ssid, const QString &password);

    // Settings.
    Q_INVOKABLE bool setValue(const QString &id, const QVariant &value);
    Q_INVOKABLE void resetValue(const QString &id);

    // Controls: keys and gestures for every action.
    Q_INVOKABLE QVariantMap previewKey(const QString &id, int slot, const QString &keys) const;
    Q_INVOKABLE bool setKey(const QString &id, int slot, const QString &keys);
    Q_INVOKABLE QStringList gestureUsers(int fingers, const QString &direction, const QString &exceptId) const;
    Q_INVOKABLE bool setGesture(const QString &id, int fingers, const QString &direction);
    Q_INVOKABLE void clearGesture(const QString &id);
    Q_INVOKABLE void resetAction(const QString &id);
    Q_INVOKABLE QString addCustomAction(const QString &name, const QString &command);
    Q_INVOKABLE void editCustomAction(const QString &id, const QString &name, const QString &command);
    Q_INVOKABLE void removeCustomAction(const QString &id);
    Q_INVOKABLE QString commandFor(const QString &id) const;
    Q_INVOKABLE QString launchCommand(const QString &desktopId) const;
    Q_INVOKABLE QVariantList gestureDirections(bool builtin) const;
    Q_INVOKABLE QString gestureLabel(int fingers, const QString &direction) const;
    Q_INVOKABLE void runAction(const QString &id);

    // Recording a shortcut: Hyprland's own shortcuts pause meanwhile, so a
    // combination that's already taken reaches the window instead of firing.
    Q_INVOKABLE void beginRecording();
    Q_INVOKABLE void endRecording();
    Q_INVOKABLE QString keyFromEvent(quint32 scanCode, int modifiers) const;
    Q_INVOKABLE QString normalizeKeys(const QString &text) const;

    // Startup apps, Advanced options, dock pins.
    Q_INVOKABLE void addStartup(const QString &command);
    Q_INVOKABLE void removeStartup(int index);
    Q_INVOKABLE void runNow(const QString &command);
    Q_INVOKABLE bool setAdvanced(const QString &option, const QString &value);
    Q_INVOKABLE void removeAdvanced(const QString &option);
    static QString normalizeOption(const QString &raw);
    Q_INVOKABLE void pin(const QString &desktopId);
    Q_INVOKABLE void unpin(const QString &desktopId);
    Q_INVOKABLE void movePin(int from, int to);

    Q_INVOKABLE void save();
    Q_INVOKABLE void revert();
    Q_INVOKABLE void resetAll();
    Q_INVOKABLE void restart();
    Q_INVOKABLE void reload();
    Q_INVOKABLE void undo();
    Q_INVOKABLE void redo();
    Q_INVOKABLE void clearStatus();
    Q_INVOKABLE QString appName(const QString &desktopId);

    // Used by tests and the CLI: load everything now, on this thread.
    void loadNow();
    bool saveNow();
    const Store &draft() const { return m_draft; }

protected:
    // Notes the symbol each key typed, which QML's key events don't carry.
    bool eventFilter(QObject *watched, QEvent *event) override;

signals:
    void pagesChanged();
    void valuesChanged();
    void actionsChanged();
    void busyChanged();
    void statusChanged();
    void desktopAppsChanged();
    void recordingChanged();
    void outdatedChanged();
    void lockShapeChanged();
    void networkChanged();

private:
    struct Snapshot {
        Store draft;
        QVariantMap shellDraft;
        QStringList pinned;
    };
    struct Loaded {
        QVariantMap current;
        QList<Controls::Action> actions;
        QStringList pinned;
        QString error;
    };

    Loaded readDesktop(Runner &runner) const;
    void take(const Loaded &loaded);
    void remember(const QString &what);
    void changed();
    void rebuildActions();
    void computeKeep(Store &store) const;
    Control &ensureControl(const QString &id);
    void dropIfDefault(const QString &id);
    QList<Controls::Action> allActions() const;
    void setStatus(const QString &status, const QString &error = {});

    std::shared_ptr<Runner> m_runner;
    Paths m_paths;
    QString m_storePath;
    QString m_cacheDirectory;
    bool m_background = true;

    Store m_saved, m_draft;
    QVariantMap m_current;     // What the desktop has now.
    QVariantMap m_shellDraft;  // Omarchy and GNOME settings changed but not saved.
    QStringList m_pinnedSaved, m_pinnedDraft;
    QList<Controls::Action> m_live;
    QVariantList m_actionsQml;
    QStringList m_categories;
    QVariantList m_apps;
    bool m_appsLoaded = false;

    QList<Snapshot> m_undo, m_redo;
    QString m_lastEdit;
    qint64 m_lastEditAt = 0;

    bool m_busy = false, m_loading = false, m_recording = false;
    quint32 m_lastScanCode = 0, m_lastKeysym = 0;
    bool m_outdated = false;
    bool m_lockBusy = false;
    QString m_lockMessage, m_lockError;
    QFutureWatcher<QString> m_lockWatcher;
    QVariantMap m_network;
    QFutureWatcher<QVariantMap> m_networkWatcher;
    void runNetworkTask(const std::function<bool(QString *)> &task, const QString &done, bool rescan);
    void runLockTask(const std::function<bool(QString *)> &task, const QString &done);
    QTimer m_updateCheck;
    QString m_status, m_error;
    QFutureWatcher<Loaded> m_loadWatcher;
    QFutureWatcher<QPair<Applier::Outcome, Loaded>> m_saveWatcher;
};
