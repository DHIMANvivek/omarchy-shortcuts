#include "backend.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QKeyEvent>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>
#include <QStandardPaths>
#include <QtConcurrent>

#include "keynames.h"
#include "luagen.h"
#include "schema.h"
#include "shapelock.h"
#include "network.h"

namespace {

QString tr(const char *text) {
    return QCoreApplication::translate("Backend", text);
}

QString upper(const QString &keys) {
    return LuaGen::canonicalKeys(keys).toUpper();
}

bool sameKeys(QStringList a, QStringList b) {
    for (auto &k : a) k = upper(k);
    for (auto &k : b) k = upper(k);
    a.sort();
    b.sort();
    return a == b;
}

// Directions an action can be given. Hyprland's own gestures follow the
// fingers, so they also take a whole axis; a shortcut-style action fires once
// at the end of a swipe in one direction.
const QStringList &actionDirections() {
    static const QStringList list{"left", "right", "up", "down", "pinchin", "pinchout"};
    return list;
}

} // namespace

Backend::Backend(QObject *parent)
    : Backend(std::make_shared<Runner>(), Paths::defaults(), Store::defaultPath(), {}, parent) {
    m_background = true;
    if (QCoreApplication::instance())
        QCoreApplication::instance()->installEventFilter(this);
    // A package update replaces the program while this window keeps running
    // the old one; Linux marks the running file as deleted. Say so, rather
    // than let an old version save.
    m_updateCheck.setInterval(15000);
    connect(&m_updateCheck, &QTimer::timeout, this, [this] {
        const bool old = QFileInfo("/proc/self/exe").symLinkTarget().endsWith(" (deleted)");
        if (old != m_outdated) {
            m_outdated = old;
            emit outdatedChanged();
        }
    });
    m_updateCheck.start();
    reload();
}

bool Backend::eventFilter(QObject *watched, QEvent *event) {
    if (event->type() == QEvent::KeyPress) {
        const auto *key = static_cast<QKeyEvent *>(event);
        m_lastScanCode = key->nativeScanCode();
        m_lastKeysym = key->nativeVirtualKey();
    }
    return QObject::eventFilter(watched, event);
}

Backend::Backend(std::shared_ptr<Runner> runner, Paths paths, QString storePath, QString cacheDirectory, QObject *parent)
    : QObject(parent), m_runner(std::move(runner)), m_paths(std::move(paths)), m_storePath(std::move(storePath)),
      m_cacheDirectory(std::move(cacheDirectory)) {
    m_background = false;
    QString error;
    m_saved = Store::load(m_storePath, &error);
    m_draft = m_saved;
    if (!error.isEmpty())
        m_error = error;

    connect(&m_loadWatcher, &QFutureWatcher<Loaded>::finished, this, [this] {
        take(m_loadWatcher.result());
        m_loading = false;
        emit busyChanged();
    });
    connect(&m_saveWatcher, &QFutureWatcher<QPair<Applier::Outcome, Loaded>>::finished, this, [this] {
        const auto [outcome, loaded] = m_saveWatcher.result();
        m_busy = false;
        if (outcome.ok) {
            QString error;
            if (!m_draft.save(m_storePath, &error)) {
                setStatus({}, tr("Your settings are live, but Tweaks couldn't remember them: %1").arg(error));
            } else {
                m_saved = m_draft;
                m_shellDraft.clear();
                m_pinnedSaved = m_pinnedDraft;
                setStatus(outcome.warnings.isEmpty() ? tr("Saved. Your changes are live.")
                                                     : tr("Saved, with problems: %1").arg(outcome.warnings.join(" · ")),
                          {});
            }
        } else {
            setStatus({}, outcome.error);
        }
        take(loaded);
        emit busyChanged();
    });
}

Backend::~Backend() {
    if (m_recording)
        endRecording();
    m_loadWatcher.waitForFinished();
    m_saveWatcher.waitForFinished();
}

// Reading -------------------------------------------------------------------

Backend::Loaded Backend::readDesktop(Runner &runner) const {
    Loaded loaded;
    Applier applier(runner, m_paths);
    applier.repair();
    loaded.current = applier.readValues();
    loaded.current["@require"] = applier.hasRequire();
    loaded.actions = Controls::load(runner, &loaded.error, m_cacheDirectory);
    const auto pins = runner.run("omarchy", {"dock", "pinned"});
    if (pins.ok())
        loaded.pinned = pins.text().split('\n', Qt::SkipEmptyParts);
    for (auto &p : loaded.pinned)
        p = p.trimmed();
    return loaded;
}

void Backend::take(const Loaded &loaded) {
    m_current = loaded.current;
    m_live = loaded.actions;
    if (m_pinnedDraft == m_pinnedSaved)
        m_pinnedDraft = loaded.pinned;
    m_pinnedSaved = loaded.pinned;
    if (!loaded.error.isEmpty() && m_error.isEmpty())
        setStatus({}, loaded.error);
    rebuildActions();
    emit valuesChanged();
}

void Backend::reload() {
    if (!m_background) {
        loadNow();
        return;
    }
    if (m_loading)
        return;
    m_loading = true;
    emit busyChanged();
    auto runner = m_runner;
    m_loadWatcher.setFuture(QtConcurrent::run([this, runner] { return readDesktop(*runner); }));
}

void Backend::loadNow() {
    take(readDesktop(*m_runner));
}

// Settings ------------------------------------------------------------------

QVariantList Backend::pages() const {
    return Schema::pagesForQml();
}

QVariantMap Backend::values() const {
    QVariantMap out;
    for (const auto &s : Schema::settings()) {
        if (s.target == Schema::Target::Hypr) {
            if (m_draft.options.contains(s.id))
                out[s.id] = m_draft.options.value(s.id);
            else if (m_saved.options.contains(s.id))
                out[s.id] = s.fallback; // Reset, not saved yet: back to the default.
            else
                out[s.id] = m_current.value(s.id, s.fallback);
        } else {
            out[s.id] = m_shellDraft.value(s.id, m_current.value(s.id, s.fallback));
        }
    }
    return out;
}

QVariantMap Backend::edited() const {
    QVariantMap out;
    for (const auto &s : Schema::settings()) {
        if (s.target == Schema::Target::Hypr) {
            if (m_draft.options.value(s.id) != m_saved.options.value(s.id)
                || m_draft.options.contains(s.id) != m_saved.options.contains(s.id))
                out[s.id] = true;
        } else if (m_shellDraft.contains(s.id)) {
            out[s.id] = true;
        }
    }
    return out;
}

QVariantMap Backend::overridden() const {
    QVariantMap out;
    const QVariantMap now = values();
    for (const auto &s : Schema::settings()) {
        if (s.target == Schema::Target::Hypr) {
            if (m_draft.options.contains(s.id))
                out[s.id] = true;
        } else if (now.value(s.id) != s.fallback) {
            out[s.id] = true;
        }
    }
    return out;
}

bool Backend::dirty() const {
    return m_draft.toJson() != m_saved.toJson() || !m_shellDraft.isEmpty() || m_pinnedDraft != m_pinnedSaved;
}

bool Backend::firstSave() const {
    return !m_current.value("@require", true).toBool();
}

void Backend::remember(const QString &what) {
    // A slider drag is one change, not a hundred.
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (what == m_lastEdit && now - m_lastEditAt < 800) {
        m_lastEditAt = now;
        return;
    }
    m_lastEdit = what;
    m_lastEditAt = now;
    m_undo << Snapshot{m_draft, m_shellDraft, m_pinnedDraft};
    if (m_undo.size() > 200)
        m_undo.removeFirst();
    m_redo.clear();
}

void Backend::changed() {
    rebuildActions();
    emit valuesChanged();
}

bool Backend::setValue(const QString &id, const QVariant &value) {
    const auto *s = Schema::find(id);
    if (!s) {
        setStatus({}, tr("There's no setting called %1.").arg(id));
        return false;
    }
    const QVariant fitted = Schema::coerce(*s, value);
    if (!fitted.isValid()) {
        setStatus({}, tr("%1 can't be “%2”.").arg(QCoreApplication::translate("Schema", s->label), value.toString()));
        return false;
    }
    if (values().value(id) == fitted && !(s->target == Schema::Target::Hypr && !m_draft.options.contains(id)
                                          && m_saved.options.contains(id)))
        return true;
    remember(id);
    if (s->target == Schema::Target::Hypr) {
        m_draft.options[id] = fitted;
    } else if (m_current.value(id) == fitted) {
        m_shellDraft.remove(id);
    } else {
        m_shellDraft[id] = fitted;
    }
    clearStatus();
    changed();
    return true;
}

void Backend::resetValue(const QString &id) {
    const auto *s = Schema::find(id);
    if (!s)
        return;
    remember("reset:" + id);
    if (s->target == Schema::Target::Hypr) {
        m_draft.options.remove(id);
    } else if (m_current.value(id) == s->fallback) {
        m_shellDraft.remove(id);
    } else {
        m_shellDraft[id] = s->fallback;
    }
    changed();
}

// Controls --------------------------------------------------------------------

QList<Controls::Action> Backend::allActions() const {
    QList<Controls::Action> out;
    QSet<QString> liveDispatch;
    auto hiddenBy = [&](const Controls::Action &a, const Store &store) {
        for (const auto &c : store.controls) {
            if (c.id == a.id)
                return true;
            if (c.description == a.description && !c.builtin.size()
                && (Controls::normalizeDispatch(c.dispatch) == Controls::normalizeDispatch(a.dispatch) || c.custom
                    || c.id.startsWith("custom:")))
                return true;
        }
        return false;
    };
    for (const auto &a : m_live) {
        liveDispatch.insert(Controls::normalizeDispatch(a.dispatch));
        // An action Tweaks changed is shown from the draft, below; one whose
        // change is being undone shows its keys from before Tweaks.
        if (hiddenBy(a, m_draft))
            continue;
        if (hiddenBy(a, m_saved)) {
            Controls::Action copy = a;
            for (const auto &c : m_saved.controls)
                if (c.id == a.id || c.description == a.description) {
                    copy.keys = c.originalKeys;
                    break;
                }
            out << copy;
            continue;
        }
        out << a;
    }
    // Library actions the desktop doesn't already have.
    for (const auto &a : Controls::library())
        if (!liveDispatch.contains(Controls::normalizeDispatch(a.dispatch)) && !hiddenBy(a, m_draft) && !hiddenBy(a, m_saved))
            out << a;
    for (const auto &a : Controls::builtinGestures())
        if (!m_draft.control(a.id))
            out << a;
    // Everything Tweaks changed, as the draft has it now.
    for (const auto &c : m_draft.controls) {
        Controls::Action a;
        a.id = c.id;
        a.description = c.description;
        a.dispatch = c.dispatch;
        a.builtin = c.builtin;
        a.opts = c.opts;
        a.keys = c.keysChanged ? c.keys : c.originalKeys;
        if (c.custom)
            a.category = tr("My actions");
        else if (!c.builtin.isEmpty())
            a.category = Controls::builtinGestures().first().category;
        else
            a.category = Controls::category(c.description, c.dispatch);
        // Library actions keep their own category.
        for (const auto &l : Controls::library())
            if (l.id == c.id)
                a.category = l.category;
        out << a;
    }
    return out;
}

void Backend::rebuildActions() {
    const auto all = allActions();

    // Which actions each key and gesture belongs to, to flag clashes.
    QHash<QString, QStringList> byKey;
    for (const auto &a : all)
        for (const auto &k : a.keys)
            byKey[upper(k)] << a.description;

    QList<QPair<const Control *, Gesture>> gestures;
    for (const auto &c : m_draft.controls)
        for (const auto &g : c.gestures)
            gestures << qMakePair(&c, g);

    const int drag = m_draft.options.value("input:touchpad:drag_3fg", m_current.value("input:touchpad:drag_3fg", "0")).toInt();

    QVariantList out;
    QStringList categories;
    for (const auto &a : all) {
        const Control *c = m_draft.control(a.id);
        const Control *saved = m_saved.control(a.id);
        QStringList clashes;
        for (const auto &k : a.keys)
            for (const auto &other : byKey.value(upper(k)))
                if (other != a.description && !clashes.contains(other))
                    clashes << other;

        QVariantList gestureList;
        QStringList gestureClash;
        if (c) {
            for (const auto &g : c->gestures) {
                gestureList << QVariantMap{{"fingers", g.fingers}, {"direction", g.direction},
                                           {"label", gestureLabel(g.fingers, g.direction)}};
                for (const auto &[other, og] : gestures)
                    if (other != c && og.fingers == g.fingers && LuaGen::directionsOverlap(og.direction, g.direction))
                        gestureClash << other->description;
                if ((drag == 1 && g.fingers == 3) || (drag == 2 && g.fingers == 4))
                    gestureClash << tr("Drag with fingers (Trackpad settings)");
            }
        }
        const bool edited = [&] {
            if (!c && !saved) return false;
            if (!c || !saved) return true;
            Store a1, b1;
            a1.controls << *c;
            b1.controls << *saved;
            return a1.toJson() != b1.toJson();
        }();

        out << QVariantMap{
            {"id", a.id},
            {"description", a.description},
            {"category", a.category},
            {"keys", a.keys},
            {"gestures", gestureList},
            {"canKeys", a.builtin.isEmpty() && !a.dispatch.isEmpty()},
            {"canGesture", !a.builtin.isEmpty() || !a.dispatch.isEmpty()},
            {"builtin", !a.builtin.isEmpty()},
            {"custom", c && c->custom},
            {"changed", c != nullptr},
            {"edited", edited},
            {"keyClash", clashes},
            {"gestureClash", gestureClash},
        };
        if (!categories.contains(a.category))
            categories << a.category;
    }
    // Sorted by category, then name, the way a game lists its controls.
    std::stable_sort(out.begin(), out.end(), [](const QVariant &x, const QVariant &y) {
        const auto a = x.toMap(), b = y.toMap();
        if (a["category"] != b["category"])
            return a["category"].toString() < b["category"].toString();
        return QString::localeAwareCompare(a["description"].toString(), b["description"].toString()) < 0;
    });
    std::sort(categories.begin(), categories.end());
    // My actions first, gestures last: the two places people look most.
    const QString mine = tr("My actions"), touch = Controls::builtinGestures().first().category;
    if (categories.removeAll(mine))
        categories.prepend(mine);
    if (categories.removeAll(touch))
        categories << touch;
    m_actionsQml = out;
    m_categories = categories;
    emit actionsChanged();
}

Control &Backend::ensureControl(const QString &id) {
    if (Control *c = m_draft.control(id))
        return *c;
    Control c;
    c.id = id;
    for (const auto &a : allActions())
        if (a.id == id) {
            c.description = a.description;
            c.dispatch = a.dispatch;
            c.builtin = a.builtin;
            c.opts = a.opts;
            c.originalKeys = a.keys;
            break;
        }
    // An action changed before keeps the keys it had before Tweaks.
    if (const Control *saved = m_saved.control(id))
        c.originalKeys = saved->originalKeys;
    if (c.builtin == "special")
        c.workspace = "scratchpad";
    c.keys = c.originalKeys;
    m_draft.controls << c;
    return m_draft.controls.last();
}

void Backend::dropIfDefault(const QString &id) {
    for (int i = 0; i < m_draft.controls.size(); ++i) {
        Control &c = m_draft.controls[i];
        if (c.id != id)
            continue;
        if (c.keysChanged && sameKeys(c.keys, c.originalKeys))
            c.keysChanged = false;
        if (!c.custom && !c.keysChanged && c.gestures.isEmpty())
            m_draft.controls.removeAt(i);
        return;
    }
}

QVariantMap Backend::previewKey(const QString &id, int slot, const QString &keys) const {
    QVariantMap out;
    const QString combo = LuaGen::canonicalKeys(keys);
    const auto all = allActions();
    const Controls::Action *self = nullptr;
    for (const auto &a : all)
        if (a.id == id)
            self = &a;
    if (!self)
        return {{"error", tr("That action isn't there any more.")}};
    if (self->dispatch.isEmpty())
        return {{"error", tr("Omarchy runs “%1” with its own code, which Tweaks can't copy to another key.").arg(self->description)}};

    QStringList takenFrom, lost;
    QSet<QString> freed;
    if (slot >= 0 && slot < self->keys.size())
        freed.insert(upper(self->keys[slot]));
    if (!combo.isEmpty())
        freed.insert(upper(combo));
    for (const auto &a : all) {
        if (a.id == id)
            continue;
        for (const auto &k : a.keys) {
            if (!combo.isEmpty() && upper(k) == upper(combo))
                takenFrom << a.description;
            else if (freed.contains(upper(k)) && a.dispatch.isEmpty())
                lost << a.description;
        }
    }
    takenFrom.removeDuplicates();
    lost.removeDuplicates();
    out["takenFrom"] = takenFrom;
    out["lost"] = lost;
    out["keys"] = combo;
    return out;
}

bool Backend::setKey(const QString &id, int slot, const QString &keys) {
    const QVariantMap preview = previewKey(id, slot, keys);
    if (preview.contains("error")) {
        setStatus({}, preview.value("error").toString());
        return false;
    }
    const QString combo = preview.value("keys").toString();
    remember("key:" + id + QString::number(slot) + combo);

    // The key moves here from whichever action had it.
    if (!combo.isEmpty()) {
        QStringList others;
        for (const auto &a : allActions())
            if (a.id != id)
                for (const auto &k : a.keys)
                    if (upper(k) == upper(combo) && !a.dispatch.isEmpty())
                        others << a.id;
        for (const auto &other : others) {
            Control &o = ensureControl(other);
            o.keysChanged = true;
            o.keys.erase(std::remove_if(o.keys.begin(), o.keys.end(), [&](const QString &k) { return upper(k) == upper(combo); }),
                         o.keys.end());
            dropIfDefault(other);
        }
    }

    Control &c = ensureControl(id);
    c.keysChanged = true;
    if (slot >= 0 && slot < c.keys.size()) {
        if (combo.isEmpty())
            c.keys.removeAt(slot);
        else
            c.keys[slot] = combo;
    } else if (!combo.isEmpty()) {
        c.keys << combo;
    }
    c.keys.removeDuplicates();
    dropIfDefault(id);
    clearStatus();
    changed();
    return true;
}

QStringList Backend::gestureUsers(int fingers, const QString &direction, const QString &exceptId) const {
    QStringList out;
    for (const auto &c : m_draft.controls)
        if (c.id != exceptId)
            for (const auto &g : c.gestures)
                if (g.fingers == fingers && LuaGen::directionsOverlap(g.direction, direction))
                    out << c.description;
    out.removeDuplicates();
    return out;
}

bool Backend::setGesture(const QString &id, int fingers, const QString &direction) {
    if (fingers < 3 || fingers > 5 || !LuaGen::directions().contains(direction)) {
        setStatus({}, tr("Pick three, four or five fingers and a direction."));
        return false;
    }
    remember("gesture:" + id);
    // The gesture moves here from any action it would clash with.
    for (auto &c : m_draft.controls)
        if (c.id != id)
            c.gestures.erase(std::remove_if(c.gestures.begin(), c.gestures.end(),
                                            [&](const Gesture &g) {
                                                return g.fingers == fingers && LuaGen::directionsOverlap(g.direction, direction);
                                            }),
                             c.gestures.end());
    QStringList ids;
    for (const auto &c : m_draft.controls)
        ids << c.id;
    for (const auto &other : ids)
        if (other != id)
            dropIfDefault(other);

    Control &c = ensureControl(id);
    c.gestures = {Gesture{fingers, direction}};
    clearStatus();
    changed();
    return true;
}

void Backend::clearGesture(const QString &id) {
    if (!m_draft.control(id))
        return;
    remember("gesture:" + id);
    m_draft.control(id)->gestures.clear();
    dropIfDefault(id);
    changed();
}

void Backend::resetAction(const QString &id) {
    remember("reset-action:" + id);
    for (int i = 0; i < m_draft.controls.size(); ++i)
        if (m_draft.controls[i].id == id && !m_draft.controls[i].custom)
            m_draft.controls.removeAt(i--);
    changed();
}

QString Backend::addCustomAction(const QString &name, const QString &command) {
    if (name.trimmed().isEmpty() || command.trimmed().isEmpty()) {
        setStatus({}, tr("Give the action a name and a command."));
        return {};
    }
    remember("custom");
    Control c;
    c.id = "custom:" + QString::number(QDateTime::currentMSecsSinceEpoch(), 36);
    c.description = name.trimmed();
    c.dispatch = LuaGen::execDispatch(command.trimmed());
    c.custom = true;
    c.keysChanged = true;
    m_draft.controls << c;
    changed();
    return c.id;
}

void Backend::editCustomAction(const QString &id, const QString &name, const QString &command) {
    Control *c = m_draft.control(id);
    if (!c || !c->custom || name.trimmed().isEmpty() || command.trimmed().isEmpty())
        return;
    remember("custom:" + id);
    c->description = name.trimmed();
    c->dispatch = LuaGen::execDispatch(command.trimmed());
    changed();
}

void Backend::removeCustomAction(const QString &id) {
    remember("remove:" + id);
    for (int i = 0; i < m_draft.controls.size(); ++i)
        if (m_draft.controls[i].id == id)
            m_draft.controls.removeAt(i--);
    changed();
}

QString Backend::commandFor(const QString &id) const {
    const Control *c = m_draft.control(id);
    if (!c)
        return {};
    // hl.dsp.exec_cmd("...") back to the plain command, for editing.
    QString d = c->dispatch;
    if (d.startsWith("hl.dsp.exec_cmd(\"") && d.endsWith("\")")) {
        d = d.mid(17, d.size() - 19);
        QString out;
        for (int i = 0; i < d.size(); ++i) {
            if (d[i] == '\\' && i + 1 < d.size()) {
                const QChar n = d[++i];
                out += n == 'n' ? QChar('\n') : n == 't' ? QChar('\t') : n;
            } else {
                out += d[i];
            }
        }
        return out;
    }
    return d;
}

QString Backend::launchCommand(const QString &desktopId) const {
    // uwsm-app starts the app in its own session scope, as Omarchy does.
    if (!QStandardPaths::findExecutable("uwsm-app").isEmpty())
        return "uwsm-app -- " + desktopId + ".desktop";
    return "gtk-launch " + desktopId;
}

QVariantList Backend::gestureDirections(bool builtin) const {
    const QStringList list = builtin ? LuaGen::directions() : actionDirections();
    QVariantList out;
    for (const auto &d : list)
        out << QVariantMap{{"value", d}, {"label", gestureLabel(0, d)}};
    return out;
}

QString Backend::gestureLabel(int fingers, const QString &direction) const {
    static const QHash<QString, const char *> names{
        {"left", QT_TRANSLATE_NOOP("Backend", "Swipe left")},
        {"right", QT_TRANSLATE_NOOP("Backend", "Swipe right")},
        {"up", QT_TRANSLATE_NOOP("Backend", "Swipe up")},
        {"down", QT_TRANSLATE_NOOP("Backend", "Swipe down")},
        {"horizontal", QT_TRANSLATE_NOOP("Backend", "Swipe sideways")},
        {"vertical", QT_TRANSLATE_NOOP("Backend", "Swipe up or down")},
        {"swipe", QT_TRANSLATE_NOOP("Backend", "Swipe any way")},
        {"pinchin", QT_TRANSLATE_NOOP("Backend", "Pinch in")},
        {"pinchout", QT_TRANSLATE_NOOP("Backend", "Spread out")},
        {"pinch", QT_TRANSLATE_NOOP("Backend", "Pinch in or out")},
    };
    const QString what = tr(names.value(direction, "Gesture"));
    return fingers > 0 ? tr("%1 · %2 fingers").arg(what).arg(fingers) : what;
}

void Backend::runAction(const QString &id) {
    for (const auto &a : allActions())
        if (a.id == id && !a.dispatch.isEmpty()) {
            const auto r = m_runner->run("hyprctl", {"dispatch", a.dispatch});
            if (!r.ok() || r.text().startsWith("error"))
                setStatus({}, tr("“%1” didn't run: %2").arg(a.description, r.message()));
            return;
        }
}

// Recording -------------------------------------------------------------------

void Backend::beginRecording() {
    if (m_recording)
        return;
    m_recording = true;
    emit recordingChanged();
    if (!inHyprland())
        return;
    // A submap with no real shortcuts, so every key reaches the window.
    // Hyprland only keeps a submap with at least one bind, so it gets one
    // nobody presses. A timer leaves it on its own, so a crash here can't
    // leave the desktop without its shortcuts for more than a few seconds.
    m_runner->run("hyprctl", {"eval",
                              "hl.define_submap(\"tweaks-record\", function() "
                              "hl.bind(\"SUPER + CTRL + ALT + SHIFT + Pause\", hl.dsp.submap(\"reset\")) end) "
                              "hl.dispatch(hl.dsp.submap(\"tweaks-record\")) "
                              "hl.timer(function() if hl.get_current_submap() == \"tweaks-record\" then "
                              "hl.dispatch(hl.dsp.submap(\"reset\")) end end, { timeout = 15000, type = \"oneshot\" })"});
}

void Backend::endRecording() {
    if (!m_recording)
        return;
    m_recording = false;
    emit recordingChanged();
    if (inHyprland())
        m_runner->run("hyprctl", {"eval", "if hl.get_current_submap() == \"tweaks-record\" then "
                                          "hl.dispatch(hl.dsp.submap(\"reset\")) end"});
}

QString Backend::keyFromEvent(quint32 scanCode, int modifiers) const {
    const QVariantMap v = values();
    const QString layout = v.value("input:kb_layout").toString(), variant = v.value("input:kb_variant").toString();
    // The symbol typed is right whatever keymap the key came through; the
    // keycode is only a fallback when there's no symbol.
    const QString key = m_lastScanCode == scanCode && m_lastKeysym
                            ? KeyNames::fromKeysym(m_lastKeysym, layout, variant)
                            : KeyNames::fromScanCode(scanCode, layout, variant);
    return KeyNames::combine(modifiers, key);
}

QString Backend::normalizeKeys(const QString &text) const {
    return LuaGen::canonicalKeys(text);
}

// Startup, Advanced, Dock -------------------------------------------------------

void Backend::addStartup(const QString &command) {
    if (command.trimmed().isEmpty())
        return;
    remember("startup");
    m_draft.startup << command.trimmed();
    changed();
}

void Backend::removeStartup(int index) {
    if (index < 0 || index >= m_draft.startup.size())
        return;
    remember("startup-remove");
    m_draft.startup.removeAt(index);
    changed();
}

void Backend::runNow(const QString &command) {
    if (!m_runner->detach(command))
        setStatus({}, tr("Couldn't start %1.").arg(command));
}

QString Backend::normalizeOption(const QString &raw) {
    const QString text = raw.trimmed();
    if (text.contains(':'))
        return text;
    // decoration.blur.size -> decoration:blur:size, but general.col.active_border
    // keeps "col.active_border", which is one option name in Hyprland.
    const QStringList parts = text.split('.', Qt::SkipEmptyParts);
    QStringList out;
    for (int i = 0; i < parts.size(); ++i) {
        if (parts[i] == "col" && i + 1 < parts.size())
            out << "col." + parts[++i];
        else
            out << parts[i];
    }
    return out.join(':');
}

QVariantList Backend::advanced() const {
    QVariantList out;
    for (auto it = m_draft.options.begin(); it != m_draft.options.end(); ++it)
        if (!Schema::find(it.key()))
            out << QVariantMap{{"option", it.key()}, {"value", LuaGen::literal(it.value())}};
    return out;
}

bool Backend::setAdvanced(const QString &rawOption, const QString &text) {
    const QString option = normalizeOption(rawOption);
    if (Schema::find(option))
        return setValue(option, text);
    Applier applier(*m_runner, m_paths);
    const QVariant live = applier.readOption(option);
    if (!live.isValid()) {
        setStatus({}, tr("Hyprland has no option called %1.").arg(option));
        return false;
    }
    QVariant value;
    const QString t = text.trimmed();
    bool ok = true;
    switch (live.typeId()) {
    case QMetaType::Bool: {
        const QString l = t.toLower();
        if (l == "true" || l == "1" || l == "on" || l == "yes") value = true;
        else if (l == "false" || l == "0" || l == "off" || l == "no") value = false;
        else ok = false;
        break;
    }
    case QMetaType::Int: value = t.toInt(&ok); break;
    case QMetaType::Double: value = t.toDouble(&ok); break;
    default:
        // Colors are text; a gradient is a Lua table, written as typed and
        // checked by Hyprland before it's saved.
        if (t.startsWith('{') && t.endsWith('}'))
            value = QVariantMap{{"@lua", t}};
        else if (t.size() >= 2 && t.startsWith('"') && t.endsWith('"'))
            value = t.mid(1, t.size() - 2);
        else
            value = t;
    }
    if (!ok) {
        setStatus({}, tr("%1 needs a %2 value.").arg(option, live.typeName()));
        return false;
    }
    remember("advanced:" + option);
    m_draft.options[option] = value;
    clearStatus();
    changed();
    return true;
}

void Backend::removeAdvanced(const QString &rawOption) {
    const QString option = normalizeOption(rawOption);
    remember("advanced-remove:" + option);
    m_draft.options.remove(option);
    changed();
}

void Backend::pin(const QString &desktopId) {
    if (desktopId.isEmpty() || m_pinnedDraft.contains(desktopId))
        return;
    remember("pin");
    m_pinnedDraft << desktopId;
    changed();
}

void Backend::unpin(const QString &desktopId) {
    remember("unpin");
    m_pinnedDraft.removeAll(desktopId);
    changed();
}

void Backend::movePin(int from, int to) {
    if (from < 0 || to < 0 || from >= m_pinnedDraft.size() || to >= m_pinnedDraft.size() || from == to)
        return;
    remember("move-pin");
    m_pinnedDraft.move(from, to);
    changed();
}

QVariantList Backend::desktopApps() {
    if (m_appsLoaded)
        return m_apps;
    m_appsLoaded = true;
    QHash<QString, QVariantMap> found;
    for (const auto &dir : QStandardPaths::standardLocations(QStandardPaths::ApplicationsLocation)) {
        QDirIterator it(dir, {"*.desktop"}, QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            const QString path = it.next();
            QString id = QDir(dir).relativeFilePath(path);
            id.chop(8);
            id.replace('/', '-');
            if (found.contains(id))
                continue; // The user's own copy, earlier in the list, wins.
            QFile file(path);
            if (!file.open(QIODevice::ReadOnly))
                continue;
            QString name, icon;
            bool entry = false, hidden = false, app = false;
            for (const auto &raw : QString::fromUtf8(file.readAll()).split('\n')) {
                const QString line = raw.trimmed();
                if (line.startsWith('[')) {
                    entry = line == "[Desktop Entry]";
                    continue;
                }
                if (!entry)
                    continue;
                if (line.startsWith("Name="))
                    name = line.mid(5);
                else if (line.startsWith("Icon="))
                    icon = line.mid(5);
                else if (line == "NoDisplay=true" || line == "Hidden=true")
                    hidden = true;
                else if (line == "Type=Application")
                    app = true;
            }
            found.insert(id, hidden || !app || name.isEmpty() ? QVariantMap{{"skip", true}}
                                                             : QVariantMap{{"id", id}, {"name", name}, {"icon", icon}});
        }
    }
    QVariantList out;
    for (const auto &app : found)
        if (!app.contains("skip"))
            out << app;
    std::sort(out.begin(), out.end(), [](const QVariant &a, const QVariant &b) {
        return QString::localeAwareCompare(a.toMap()["name"].toString(), b.toMap()["name"].toString()) < 0;
    });
    m_apps = out;
    return m_apps;
}

QString Backend::appName(const QString &desktopId) {
    for (const auto &a : desktopApps())
        if (a.toMap()["id"].toString() == desktopId)
            return a.toMap()["name"].toString();
    return desktopId;
}

// Saving ------------------------------------------------------------------------

void Backend::computeKeep(Store &store) const {
    // The keys each action had before Tweaks touched it.
    QList<Controls::Action> baseline = m_live;
    for (auto &a : baseline)
        for (const auto &c : m_saved.controls)
            if (c.id == a.id) {
                a.keys = c.originalKeys;
                break;
            }

    QSet<QString> claimed;
    QSet<QString> moved;
    for (const auto &c : store.controls)
        if (c.keysChanged) {
            moved.insert(c.id);
            moved.insert(c.description + QChar(0x1e) + Controls::normalizeDispatch(c.dispatch));
            for (const auto &k : c.keys)
                claimed.insert(upper(k));
        }
    for (auto &c : store.controls) {
        c.keep.clear();
        if (!c.keysChanged || !c.builtin.isEmpty())
            continue;
        QSet<QString> unbound;
        for (const auto &k : c.originalKeys + c.keys)
            unbound.insert(upper(k));
        for (const auto &a : baseline) {
            if (a.id == c.id || a.dispatch.isEmpty() || moved.contains(a.id)
                || moved.contains(a.description + QChar(0x1e) + Controls::normalizeDispatch(a.dispatch)))
                continue;
            for (const auto &k : a.keys)
                if (unbound.contains(upper(k)) && !claimed.contains(upper(k)))
                    c.keep << KeptBind{k, a.description, a.dispatch, a.opts};
        }
    }
}

QString Backend::generatedLua() const {
    Store store = m_draft;
    computeKeep(store);
    return LuaGen::generate(store);
}

bool Backend::saveNow() {
    computeKeep(m_draft);
    Applier applier(*m_runner, m_paths);
    const auto outcome = applier.apply(m_draft, m_shellDraft);
    if (outcome.ok && m_pinnedDraft != m_pinnedSaved) {
        QStringList args{"dock", "pinned"};
        args << m_pinnedDraft;
        m_runner->run("omarchy", args);
    }
    QString error = outcome.error;
    if (outcome.ok && !m_draft.save(m_storePath, &error)) {
        setStatus({}, tr("Your settings are live, but Tweaks couldn't remember them: %1").arg(error));
        loadNow();
        return false;
    }
    if (outcome.ok) {
        m_saved = m_draft;
        m_shellDraft.clear();
        m_pinnedSaved = m_pinnedDraft;
        setStatus(tr("Saved. Your changes are live."), {});
    } else {
        setStatus({}, error);
    }
    loadNow();
    return outcome.ok;
}

void Backend::save() {
    if (m_busy)
        return;
    if (!m_background) {
        saveNow();
        return;
    }
    computeKeep(m_draft);
    m_busy = true;
    emit busyChanged();
    setStatus(tr("Saving…"), {});
    const Store store = m_draft;
    const QVariantMap shell = m_shellDraft;
    const QStringList pins = m_pinnedDraft != m_pinnedSaved ? m_pinnedDraft : QStringList();
    const bool pinsChanged = m_pinnedDraft != m_pinnedSaved;
    auto runner = m_runner;
    const Paths paths = m_paths;
    m_saveWatcher.setFuture(QtConcurrent::run([this, runner, paths, store, shell, pins, pinsChanged] {
        Applier applier(*runner, paths);
        auto outcome = applier.apply(store, shell);
        if (outcome.ok && pinsChanged) {
            QStringList args{"dock", "pinned"};
            args << pins;
            const auto r = runner->run("omarchy", args);
            if (!r.ok())
                outcome.warnings << tr("Dock: %1").arg(r.message());
        }
        return qMakePair(outcome, readDesktop(*runner));
    }));
}

QVariantMap Backend::lockShape() const {
    ShapeLock lock(*m_runner);
    QVariantMap s = lock.status();
    s["message"] = m_lockMessage;
    s["error"] = m_lockError;
    return s;
}

// Making or removing the lock screen copy takes a few seconds (the shell
// reloads it and Tweaks checks it loaded), so it runs off the window's thread.
void Backend::runLockTask(const std::function<bool(QString *)> &task, const QString &done) {
    if (m_lockBusy)
        return;
    m_lockBusy = true;
    m_lockMessage.clear();
    m_lockError.clear();
    emit lockShapeChanged();
    QObject::disconnect(&m_lockWatcher, nullptr, this, nullptr);
    connect(&m_lockWatcher, &QFutureWatcher<QString>::finished, this, [this, done] {
        const QString error = m_lockWatcher.result();
        m_lockBusy = false;
        m_lockError = error;
        m_lockMessage = error.isEmpty() ? done : QString();
        emit lockShapeChanged();
    });
    m_lockWatcher.setFuture(QtConcurrent::run([task] {
        QString error;
        if (!task(&error) && error.isEmpty())
            error = QCoreApplication::translate("Backend", "Something went wrong.");
        return error;
    }));
}

void Backend::saveShape(const QVariantList &templates, double threshold) {
    auto runner = m_runner;
    runLockTask([runner, templates, threshold](QString *error) {
        return ShapeLock(*runner).enable(templates, threshold, error);
    }, tr("Shape unlock is on. Lock your screen and draw your shape to try it."));
}

void Backend::turnOffShape() {
    auto runner = m_runner;
    runLockTask([runner](QString *error) { return ShapeLock(*runner).disable(error); },
                tr("Shape unlock is off. Your lock screen is Omarchy's own again."));
}

void Backend::refreshShape() {
    auto runner = m_runner;
    runLockTask([runner](QString *error) { return ShapeLock(*runner).refresh(error); },
                tr("Your lock screen copy now matches Omarchy's latest one."));
}

QVariantList Backend::savedShape() const {
    QFile file(ShapeLock::Paths::defaults().shapeFile);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    return QJsonDocument::fromJson(file.readAll()).object().value("templates").toArray().toVariantList();
}

void Backend::lockNow() {
    m_runner->detach("omarchy-system-lock || omarchy system lock");
}

void Backend::runNetworkTask(const std::function<bool(QString *)> &task, const QString &done, bool rescan) {
    if (m_networkWatcher.isRunning())
        return;
    m_network["busy"] = true;
    m_network["error"] = QString();
    m_network["message"] = QString();
    emit networkChanged();
    QObject::disconnect(&m_networkWatcher, nullptr, this, nullptr);
    connect(&m_networkWatcher, &QFutureWatcher<QVariantMap>::finished, this, [this] {
        m_network = m_networkWatcher.result();
        emit networkChanged();
    });
    auto runner = m_runner;
    m_networkWatcher.setFuture(QtConcurrent::run([runner, task, done, rescan] {
        Network net(*runner);
        QString error;
        const bool ok = task ? task(&error) : true;
        QVariantMap out = net.status();
        out["networks"] = net.networks(rescan);
        out["hotspot"] = net.hotspotSettings();
        out["busy"] = false;
        out["error"] = ok ? QString() : error;
        out["message"] = ok ? done : QString();
        return out;
    }));
}

void Backend::refreshNetwork(bool rescan) {
    runNetworkTask(nullptr, {}, rescan);
}

void Backend::setWifi(bool on) {
    auto runner = m_runner;
    runNetworkTask([runner, on](QString *e) { return Network(*runner).setWifi(on, e); },
                   on ? tr("Wi-Fi is on.") : tr("Wi-Fi is off."), false);
}

void Backend::joinNetwork(const QString &ssid, const QString &password) {
    auto runner = m_runner;
    runNetworkTask([runner, ssid, password](QString *e) { return Network(*runner).connect(ssid, password, e); },
                   tr("Connected to %1.").arg(ssid), false);
}

void Backend::disconnectWifi() {
    auto runner = m_runner;
    runNetworkTask([runner](QString *e) { return Network(*runner).disconnect(e); }, tr("Disconnected."), false);
}

void Backend::forgetNetwork(const QString &ssid) {
    auto runner = m_runner;
    runNetworkTask([runner, ssid](QString *e) { return Network(*runner).forget(ssid, e); },
                   tr("Forgot %1.").arg(ssid), false);
}

void Backend::setHotspot(bool on) {
    auto runner = m_runner;
    runNetworkTask([runner, on](QString *e) { return Network(*runner).setHotspot(on, e); },
                   on ? tr("Hotspot is on.") : tr("Hotspot is off."), false);
}

void Backend::saveHotspot(const QString &ssid, const QString &password, const QString &band) {
    auto runner = m_runner;
    runNetworkTask([runner, ssid, password, band](QString *e) { return Network(*runner).startHotspot(ssid, password, band, e); },
                   tr("Hotspot %1 is on.").arg(ssid), false);
}

QString Backend::wifiQr(const QString &ssid, const QString &password) {
    QString error;
    const QByteArray png = Network::qrPng(Network::qrPayload(ssid, password), &error);
    if (png.isEmpty()) {
        m_network["error"] = error;
        emit networkChanged();
        return {};
    }
    return "data:image/png;base64," + QString::fromLatin1(png.toBase64());
}

void Backend::restart() {
    // The installed program, not this deleted one; uwsm-app gives it its own
    // session scope as the launcher would.
    m_runner->detach(QStandardPaths::findExecutable("uwsm-app").isEmpty() ? "tweaks" : "uwsm-app -- tweaks");
}

void Backend::resetAll() {
    remember("reset-all");
    m_draft = Store();
    for (const auto &s : Schema::settings())
        if (s.target != Schema::Target::Hypr && m_current.value(s.id) != s.fallback)
            m_shellDraft[s.id] = s.fallback;
    clearStatus();
    changed();
}

void Backend::revert() {
    if (!dirty())
        return;
    remember("revert");
    m_draft = m_saved;
    m_shellDraft.clear();
    m_pinnedDraft = m_pinnedSaved;
    clearStatus();
    changed();
}

void Backend::undo() {
    if (m_undo.isEmpty())
        return;
    m_redo << Snapshot{m_draft, m_shellDraft, m_pinnedDraft};
    const Snapshot s = m_undo.takeLast();
    m_draft = s.draft;
    m_shellDraft = s.shellDraft;
    m_pinnedDraft = s.pinned;
    m_lastEdit.clear();
    changed();
}

void Backend::redo() {
    if (m_redo.isEmpty())
        return;
    m_undo << Snapshot{m_draft, m_shellDraft, m_pinnedDraft};
    const Snapshot s = m_redo.takeLast();
    m_draft = s.draft;
    m_shellDraft = s.shellDraft;
    m_pinnedDraft = s.pinned;
    m_lastEdit.clear();
    changed();
}

void Backend::setStatus(const QString &status, const QString &error) {
    m_status = status;
    m_error = error;
    emit statusChanged();
}

void Backend::clearStatus() {
    if (m_status.isEmpty() && m_error.isEmpty())
        return;
    setStatus({}, {});
}
