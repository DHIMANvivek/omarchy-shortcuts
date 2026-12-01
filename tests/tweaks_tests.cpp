#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QtTest>

#include "applier.h"
#include "backend.h"
#include "controls.h"
#include "keynames.h"
#include "luagen.h"
#include "runner.h"
#include "schema.h"
#include "shapelock.h"
#include "network.h"
#include <QJSEngine>
#include "store.h"
#include "theme.h"
#include "translator.h"

// A whole desktop in memory: Hyprland's options and binds, Omarchy's
// commands, and a record of everything Tweaks asked it to do.
class FakeRunner : public Runner {
public:
    QVariantMap options{{"decoration:rounding", 0}, {"input:touchpad:natural_scroll", false},
                        {"input:touchpad:drag_3fg", 0}, {"input:kb_layout", QString("us")}};
    QByteArray binds = "[]";
    QString evalError;
    QString configErrorsBefore;
    QString configErrorsAfterReload;
    bool reloaded = false;
    bool hyprland = true;
    QStringList calls;

    Result run(const QString &program, const QStringList &args, int) override {
        calls << program + " " + args.join(' ');
        Result r;
        r.code = 0;
        if (program == "hyprctl" && args.value(0) == "getoption") {
            const QString option = args.value(1);
            if (!options.contains(option)) {
                r.code = 1;
                r.out = "no such option";
                return r;
            }
            const QVariant v = options.value(option);
            QJsonObject o{{"option", option}, {"set", true}};
            if (v.typeId() == QMetaType::Bool) o["bool"] = v.toBool();
            else if (v.typeId() == QMetaType::Int) o["int"] = v.toInt();
            else if (v.typeId() == QMetaType::Double) o["float"] = v.toDouble();
            else o["str"] = v.toString();
            r.out = QJsonDocument(o).toJson();
        } else if (program == "hyprctl" && args.value(0) == "binds") {
            r.out = binds;
        } else if (program == "hyprctl" && args.value(0) == "eval") {
            if (!evalError.isEmpty() && args.value(1).contains("dofile")) {
                r.code = 7;
                r.out = ("error: /tmp/candidate.lua:3: " + evalError).toUtf8();
            } else {
                r.out = "ok";
            }
        } else if (program == "hyprctl" && args.value(0) == "reload") {
            reloaded = true;
        } else if (program == "hyprctl" && args.value(0) == "configerrors") {
            r.out = (reloaded ? configErrorsAfterReload : configErrorsBefore).toUtf8();
        } else if (program == "omarchy" && args.value(0) == "dock" && args.size() == 2) {
            r.out = args.value(1) == "position" ? "bottom" : args.value(1) == "autohide" ? "off" : "org.gnome.Nautilus\n";
        } else if (program == "gsettings" && args.value(0) == "get") {
            r.out = "'appmenu:close'";
        }
        return r;
    }
    bool detach(const QString &) override { return true; }
    bool inHyprland() const override { return hyprland; }
};

class TweaksTests : public QObject {
    Q_OBJECT

private:
    static void write(const QString &path, const QByteArray &contents) {
        QDir().mkpath(QFileInfo(path).absolutePath());
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(contents);
    }
    static QString read(const QString &path) {
        QFile file(path);
        return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
    }

    // Omarchy's shape of things: Screenshot on PRINT and SUPER CTRL ALT + C,
    // two actions sharing SUPER + C (one Tweaks can't repeat), and a key
    // that Omarchy shows by its label (MINUS) but binds by code.
    struct Desktop {
        QTemporaryDir dir;
        std::shared_ptr<FakeRunner> runner = std::make_shared<FakeRunner>();
        Paths paths;
        QString store, cache;
        Desktop() {
            paths = {dir.path() + "/hypr", dir.path() + "/state", dir.path() + "/cache", dir.path() + "/shell.json"};
            store = dir.path() + "/tweaks.json";
            cache = dir.path() + "/omarchy-cache";
            write(paths.hyprlandLua(),
                  "require(\"default.hypr.omarchy\")\n"
                  "require(\"hypr.monitors\")\n"
                  "require(\"hypr.autostart\")\n"
                  "\n"
                  "require(\"default.hypr.toggles\")\n");
            runner->binds = R"([
              {"mouse": false, "submap": "", "description": "Screenshot", "key": "PRINT", "keycode": 0, "modmask": 0, "dispatcher": "exec", "arg": "omarchy-capture-screenshot"},
              {"mouse": false, "submap": "", "description": "Screenshot", "key": "C", "keycode": 0, "modmask": 76, "dispatcher": "exec", "arg": "omarchy-capture-screenshot"},
              {"mouse": false, "submap": "", "description": "Universal copy", "key": "C", "keycode": 0, "modmask": 64, "dispatcher": "__lua", "arg": "3"},
              {"mouse": false, "submap": "", "description": "Toggle Chrome scratchpad", "key": "C", "keycode": 0, "modmask": 64, "dispatcher": "__lua", "arg": "4"},
              {"mouse": false, "submap": "", "description": "Close window", "key": "W", "keycode": 0, "modmask": 64, "locked": false, "dispatcher": "__lua", "arg": "5"},
              {"mouse": false, "submap": "", "description": "Expand window left", "key": "", "keycode": 20, "modmask": 64, "dispatcher": "__lua", "arg": "6"},
              {"mouse": false, "submap": "", "description": "Volume up", "key": "XF86AudioRaiseVolume", "keycode": 0, "modmask": 0, "locked": true, "repeat": true, "dispatcher": "__lua", "arg": "7"},
              {"mouse": true, "submap": "", "description": "Move window", "key": "mouse:272", "keycode": 0, "modmask": 64, "dispatcher": "__lua", "arg": "8"}
            ])";
            write(cache + "/keybindings-abc.records",
                  QStringLiteral("PRINT                               → Screenshot\texec\tomarchy-capture-screenshot\n"
                                 "SUPER CTRL ALT + C                  → Screenshot\texec\tomarchy-capture-screenshot\n"
                                 "SUPER + C                           → Universal copy\t\t\n"
                                 "SUPER + C                           → Toggle Chrome scratchpad\tlua\thl.dsp.workspace.toggle_special(\"chrome\")\n"
                                 "SUPER + W                           → Close window\tlua\thl.dsp.window.close()\n"
                                 "SUPER + MINUS                       → Expand window left\tlua\thl.dsp.window.resize({ x = -100, y = 0, relative = true })\n"
                                 "XF86AudioRaiseVolume                → Volume up\tlua\thl.dsp.global(\"omarchy:audio.raise\")\n")
                      .toUtf8());
        }
        std::unique_ptr<Backend> backend() {
            auto b = std::make_unique<Backend>(runner, paths, store, cache);
            b->loadNow();
            return b;
        }
    };

    static QVariantMap action(Backend &b, const QString &description) {
        for (const auto &a : b.actions())
            if (a.toMap()["description"] == description)
                return a.toMap();
        return {};
    }

private slots:
    // Lua -------------------------------------------------------------------

    void keysReadTheSameHoweverTheyreWritten() {
        QCOMPARE(LuaGen::canonicalKeys("super+shift+s"), QString("SUPER + SHIFT + S"));
        QCOMPARE(LuaGen::canonicalKeys("SUPER SHIFT + S"), QString("SUPER + SHIFT + S"));
        QCOMPARE(LuaGen::canonicalKeys("SHIFT + SUPER + s"), QString("SUPER + SHIFT + S"));
        QCOMPARE(LuaGen::canonicalKeys("SUPER CTRL ALT + C"), QString("SUPER + CTRL + ALT + C"));
        QCOMPARE(LuaGen::canonicalKeys("PRINT"), QString("PRINT"));
        QCOMPARE(LuaGen::canonicalKeys("SUPER + code:20"), QString("SUPER + code:20"));
        QCOMPARE(LuaGen::canonicalKeys("win + Return"), QString("SUPER + Return"));
    }

    void stringsAreQuotedSafely() {
        QCOMPARE(LuaGen::quote("a \"b\" \\ c\nd"), QString("\"a \\\"b\\\" \\\\ c\\nd\""));
        QCOMPARE(LuaGen::execDispatch("notify-send \"hi\""), QString("hl.dsp.exec_cmd(\"notify-send \\\"hi\\\"\")"));
    }

    void optionsBecomeNestedTables() {
        Store store;
        store.options["decoration:rounding"] = 12;
        store.options["decoration:blur:enabled"] = true;
        store.options["input:touchpad:tap-to-click"] = false;
        store.options["input:touchpad:drag_3fg"] = "1";
        store.options["input:accel_profile"] = "flat";
        store.options["decoration:dim_strength"] = 0.25;
        const QString lua = LuaGen::generate(store);
        QVERIFY2(lua.contains("decoration = {\n    blur = {\n      enabled = true,\n    },\n    dim_strength = 0.25,\n    rounding = 12,\n  },"), qPrintable(lua));
        QVERIFY2(lua.contains("tap_to_click = false,"), qPrintable(lua));
        QVERIFY(lua.contains("drag_3fg = 1,"));
        QVERIFY(lua.contains("accel_profile = \"flat\","));
    }

    void shortcutsUnbindThenBind() {
        Store store;
        Control c;
        c.id = "x";
        c.description = "Screenshot";
        c.dispatch = LuaGen::execDispatch("omarchy-capture-screenshot");
        c.keysChanged = true;
        c.originalKeys = {"PRINT"};
        c.keys = {"SUPER + SHIFT + S"};
        c.gestures = {{4, "down"}};
        c.keep = {{"PRINT", "Other", "hl.dsp.window.close()", {{"locked", true}}}};
        store.controls << c;
        Control g;
        g.id = "gesture:workspace";
        g.builtin = "workspace";
        g.gestures = {{3, "horizontal"}};
        store.controls << g;
        Control s;
        s.id = "gesture:special";
        s.builtin = "special";
        s.workspace = "chrome";
        s.gestures = {{4, "up"}};
        store.controls << s;
        store.startup << "waybar";

        const QString lua = LuaGen::generate(store);
        const int unbind = lua.indexOf("hl.unbind(\"PRINT\")");
        const int unbindNew = lua.indexOf("hl.unbind(\"SUPER + SHIFT + S\")");
        const int kept = lua.indexOf("o.bind(\"PRINT\", \"Other\", hl.dsp.window.close(), { locked = true })");
        const int bind = lua.indexOf("o.bind(\"SUPER + SHIFT + S\", \"Screenshot\", hl.dsp.exec_cmd(\"omarchy-capture-screenshot\"))");
        QVERIFY2(unbind >= 0 && unbindNew >= 0 && kept > unbind && bind > kept, qPrintable(lua));
        QVERIFY(lua.contains("hl.gesture({ fingers = 4, direction = \"down\", action = tweaks_once(function() hl.dispatch(hl.dsp.exec_cmd(\"omarchy-capture-screenshot\")) end) })"));
        // Defined once, before the first gesture that uses it.
        QCOMPARE(lua.count("local function tweaks_once"), 1);
        QVERIFY(lua.indexOf("local function tweaks_once") < lua.indexOf("tweaks_once(function"));
        QVERIFY(lua.contains("hl.gesture({ fingers = 3, direction = \"horizontal\", action = \"workspace\" })"));
        QVERIFY(lua.contains("hl.gesture({ fingers = 4, direction = \"up\", action = \"special\", workspace = \"chrome\" })"));
        QVERIFY(lua.contains("o.launch_on_start(\"waybar\")"));
    }

    void gestureDirectionsOverlap() {
        QVERIFY(LuaGen::directionsOverlap("horizontal", "left"));
        QVERIFY(LuaGen::directionsOverlap("swipe", "up"));
        QVERIFY(LuaGen::directionsOverlap("pinch", "pinchin"));
        QVERIFY(!LuaGen::directionsOverlap("left", "right"));
        QVERIFY(!LuaGen::directionsOverlap("horizontal", "vertical"));
        QVERIFY(!LuaGen::directionsOverlap("pinch", "left"));
    }

    // Reading the desktop --------------------------------------------------------

    void actionsComeFromBindsAndRecords() {
        Desktop d;
        QString error;
        const auto actions = Controls::load(*d.runner, &error, d.cache);
        QVERIFY(error.isEmpty());
        const Controls::Action *shot = nullptr, *expand = nullptr, *copy = nullptr, *volume = nullptr;
        for (const auto &a : actions) {
            if (a.description == "Screenshot") shot = &a;
            if (a.description == "Expand window left") expand = &a;
            if (a.description == "Universal copy") copy = &a;
            if (a.description == "Volume up") volume = &a;
        }
        QVERIFY(shot && expand && copy && volume);
        QCOMPARE(shot->keys, QStringList({"PRINT", "SUPER + CTRL + ALT + C"}));
        QCOMPARE(shot->dispatch, QString("hl.dsp.exec_cmd(\"omarchy-capture-screenshot\")"));
        // Shown as MINUS, bound by code: the real key is what gets unbound.
        QCOMPARE(expand->keys, QStringList({"SUPER + code:20"}));
        QVERIFY(copy->dispatch.isEmpty());
        QCOMPARE(volume->opts.value("locked").toBool(), true);
        QCOMPARE(volume->opts.value("repeating").toBool(), true);
        for (const auto &a : actions)
            QVERIFY(a.description != "Move window"); // Mouse drags aren't shortcuts.
    }

    void settingsReadFromTheDesktop() {
        Desktop d;
        Applier applier(*d.runner, d.paths);
        QCOMPARE(applier.readValue("decoration:rounding").toInt(), 0);
        QCOMPARE(applier.readValue("input:touchpad:drag_3fg").toString(), QString("0"));
        QCOMPARE(applier.readValue("dock.position").toString(), QString("bottom"));
        QCOMPARE(applier.readValue("dock.autohide").toBool(), false);
        QCOMPARE(applier.readValue("gtk.buttons").toString(), QString("appmenu:close"));
        // Unknown to this Hyprland: the default shows instead.
        QCOMPARE(applier.readValue("decoration:blur:size").toInt(), 8);
    }

    void valuesAreChecked() {
        const auto *rounding = Schema::find("decoration:rounding");
        QVERIFY(rounding);
        QCOMPARE(Schema::coerce(*rounding, "12").toInt(), 12);
        QVERIFY(!Schema::coerce(*rounding, "99").isValid());
        QVERIFY(!Schema::coerce(*rounding, "abc").isValid());
        const auto *accel = Schema::find("input:accel_profile");
        QVERIFY(!Schema::coerce(*accel, "fast").isValid());
        QCOMPARE(Schema::coerce(*accel, "flat").toString(), QString("flat"));
        QCOMPARE(Schema::coerce(*Schema::find("input:touchpad:natural_scroll"), "on").toBool(), true);
    }

    // Editing -------------------------------------------------------------------

    void editsStayInTheDraftUntilSaved() {
        Desktop d;
        auto b = d.backend();
        QVERIFY(!b->dirty());
        QVERIFY(b->setValue("decoration:rounding", 10));
        QVERIFY(b->dirty());
        QCOMPARE(b->values().value("decoration:rounding").toInt(), 10);
        QVERIFY(b->edited().contains("decoration:rounding"));
        QVERIFY(!b->setValue("decoration:rounding", 500));
        QVERIFY(!b->error().isEmpty());
        b->undo();
        QCOMPARE(b->values().value("decoration:rounding").toInt(), 0);
        QVERIFY(!b->dirty());
        b->redo();
        QCOMPARE(b->values().value("decoration:rounding").toInt(), 10);
        b->revert();
        QVERIFY(!b->dirty());
    }

    void unboundActionsAreListedToo() {
        Desktop d;
        auto b = d.backend();
        const auto minimize = action(*b, "Minimize window to the dock");
        QVERIFY(!minimize.isEmpty());
        QVERIFY(minimize["keys"].toStringList().isEmpty());
        QVERIFY(minimize["canKeys"].toBool());
        // The library doesn't duplicate what the desktop already binds.
        int closes = 0;
        for (const auto &a : b->actions())
            closes += a.toMap()["description"] == "Close window";
        QCOMPARE(closes, 1);
    }

    void aKeyMovesFromTheActionThatHadIt() {
        Desktop d;
        auto b = d.backend();
        const QString shot = action(*b, "Screenshot")["id"].toString();
        const QVariantMap preview = b->previewKey(shot, 0, "super + w");
        QCOMPARE(preview["takenFrom"].toStringList(), QStringList({"Close window"}));
        QVERIFY(b->setKey(shot, 0, "super + w"));
        QCOMPARE(action(*b, "Screenshot")["keys"].toStringList(), QStringList({"SUPER + W", "SUPER + CTRL + ALT + C"}));
        QVERIFY(action(*b, "Close window")["keys"].toStringList().isEmpty());

        QVERIFY(b->saveNow());
        const QString lua = read(d.paths.tweaksLua());
        QVERIFY2(lua.contains("hl.unbind(\"PRINT\")"), qPrintable(lua));
        QVERIFY(lua.contains("hl.unbind(\"SUPER + W\")"));
        QVERIFY(lua.contains("o.bind(\"SUPER + W\", \"Screenshot\""));
        QVERIFY(!lua.contains("o.bind(\"SUPER + W\", \"Close window\""));
    }

    void sharedKeysAreKeptForTheOtherAction() {
        Desktop d;
        auto b = d.backend();
        // Moving Chrome scratchpad off SUPER + C would also unbind Universal
        // copy, which Tweaks can't put back: the preview says so first.
        const QString chrome = action(*b, "Toggle Chrome scratchpad")["id"].toString();
        const QVariantMap preview = b->previewKey(chrome, 0, "SUPER + ALT + G");
        QCOMPARE(preview["lost"].toStringList(), QStringList({"Universal copy"}));

        // A key two repeatable actions share stays on the one not moved.
        const QString shot = action(*b, "Screenshot")["id"].toString();
        QVERIFY(b->setKey(shot, 1, "SUPER + SHIFT + S"));
        QVERIFY(b->saveNow());
        const QString lua = read(d.paths.tweaksLua());
        QVERIFY2(lua.contains("hl.unbind(\"SUPER + CTRL + ALT + C\")"), qPrintable(lua));
        QVERIFY(lua.contains("o.bind(\"PRINT\", \"Screenshot\""));
        QVERIFY(lua.contains("o.bind(\"SUPER + SHIFT + S\", \"Screenshot\""));
    }

    void lockedKeysStayLocked() {
        Desktop d;
        auto b = d.backend();
        QVERIFY(b->setKey(action(*b, "Volume up")["id"].toString(), 0, "SUPER + UP"));
        QVERIFY(b->generatedLua().contains("o.bind(\"SUPER + UP\", \"Volume up\", hl.dsp.global(\"omarchy:audio.raise\"), { locked = true, repeating = true })"));
    }

    void codeOnlyActionsCantMove() {
        Desktop d;
        auto b = d.backend();
        const QString copy = action(*b, "Universal copy")["id"].toString();
        QVERIFY(!action(*b, "Universal copy")["canKeys"].toBool());
        QVERIFY(!b->setKey(copy, 0, "SUPER + Y"));
        QVERIFY(!b->error().isEmpty());
    }

    void gesturesMoveToTheNewAction() {
        Desktop d;
        auto b = d.backend();
        const QString shot = action(*b, "Screenshot")["id"].toString();
        const QString close = action(*b, "Close window")["id"].toString();
        QVERIFY(b->setGesture(shot, 4, "down"));
        QCOMPARE(b->gestureUsers(4, "down", close), QStringList({"Screenshot"}));
        QVERIFY(b->setGesture(close, 4, "down"));
        QVERIFY(action(*b, "Screenshot")["gestures"].toList().isEmpty());
        QCOMPARE(action(*b, "Close window")["gestures"].toList().size(), 1);
        QVERIFY(!b->setGesture(close, 2, "down"));
        QVERIFY(!b->setGesture(close, 3, "sideways"));
    }

    void fingerDragClashesWithGestures() {
        Desktop d;
        auto b = d.backend();
        QVERIFY(b->setValue("input:touchpad:drag_3fg", "1"));
        QVERIFY(b->setGesture(action(*b, "Screenshot")["id"].toString(), 3, "up"));
        QVERIFY(!action(*b, "Screenshot")["gestureClash"].toStringList().isEmpty());
    }

    void customActionsGetKeysAndGestures() {
        Desktop d;
        auto b = d.backend();
        const QString id = b->addCustomAction("Open notes", "obsidian");
        QVERIFY(!id.isEmpty());
        QVERIFY(b->setKey(id, 0, "SUPER + N"));
        QVERIFY(b->setGesture(id, 3, "pinchout"));
        QCOMPARE(b->commandFor(id), QString("obsidian"));
        QVERIFY(b->saveNow());
        const QString lua = read(d.paths.tweaksLua());
        QVERIFY(lua.contains("o.bind(\"SUPER + N\", \"Open notes\", hl.dsp.exec_cmd(\"obsidian\"))"));
        QVERIFY(lua.contains("direction = \"pinchout\""));

        // Remembered across restarts.
        auto again = d.backend();
        QCOMPARE(action(*again, "Open notes")["keys"].toStringList(), QStringList({"SUPER + N"}));
        again->removeCustomAction(id);
        QVERIFY(action(*again, "Open notes").isEmpty());
    }

    void resettingAnActionForgetsIt() {
        Desktop d;
        auto b = d.backend();
        const QString shot = action(*b, "Screenshot")["id"].toString();
        QVERIFY(b->setKey(shot, 0, "SUPER + SHIFT + S"));
        QVERIFY(b->setGesture(shot, 4, "down"));
        b->resetAction(shot);
        QVERIFY(b->draft().controls.isEmpty());
        QCOMPARE(action(*b, "Screenshot")["keys"].toStringList(), QStringList({"PRINT", "SUPER + CTRL + ALT + C"}));
    }

    // Saving --------------------------------------------------------------------

    void savingLoadsTheFileFromHyprlandLua() {
        Desktop d;
        auto b = d.backend();
        QVERIFY(b->firstSave());
        QVERIFY(b->setValue("decoration:rounding", 10));
        QVERIFY(b->saveNow());
        const QString hyprland = read(d.paths.hyprlandLua());
        // After the person's autostart, before Omarchy's toggles.
        QVERIFY2(hyprland.indexOf("require(\"hypr.tweaks\")") > hyprland.indexOf("hypr.autostart"), qPrintable(hyprland));
        QVERIFY(hyprland.indexOf("require(\"hypr.tweaks\")") < hyprland.indexOf("default.hypr.toggles"));
        QVERIFY(read(d.paths.tweaksLua()).contains("rounding = 10"));
        QVERIFY(d.runner->reloaded);
        // A backup of hyprland.lua before it was changed.
        QCOMPARE(QDir(d.paths.stateDir + "/backups").entryList({"hyprland.lua.*"}).size(), 1);

        // Saving again doesn't add the line twice.
        QVERIFY(b->setValue("decoration:rounding", 12));
        QVERIFY(b->saveNow());
        QCOMPARE(read(d.paths.hyprlandLua()).count("hypr.tweaks"), 1);
        QVERIFY(!b->firstSave());
        QVERIFY(!b->dirty());
    }

    void aRejectedChangeIsntSaved() {
        Desktop d;
        auto b = d.backend();
        QVERIFY(b->setValue("decoration:rounding", 10));
        QVERIFY(b->saveNow());
        const QString good = read(d.paths.tweaksLua());

        d.runner->evalError = "unknown config key 'decoration.rounding'";
        QVERIFY(b->setValue("decoration:rounding", 4));
        QVERIFY(!b->saveNow());
        QVERIFY2(b->error().contains("unknown config key"), qPrintable(b->error()));
        QVERIFY(!b->error().contains("candidate.lua"));
        QCOMPARE(read(d.paths.tweaksLua()), good);
        QVERIFY(b->dirty()); // The edit is still there to fix.
    }

    // Gestures already live from the last save mustn't fail the next save's
    // check: during it they move to fingers no one has.
    void theCheckMovesGesturesOutOfTheWay() {
        const QString code = Applier::checkCode("/tmp/c.lua");
        QVERIFY(code.contains("copy.fingers = (copy.fingers or 3) + 4"));
        QVERIFY(code.contains("pcall(dofile, \"/tmp/c.lua\")"));
        QVERIFY(code.indexOf("hl.gesture = real") > code.indexOf("pcall(dofile"));
    }

    void errorsReadPlainly() {
        Desktop d;
        auto b = d.backend();
        d.runner->evalError = "hl.gesture: invalid direction \"sideways\"";
        QVERIFY(b->setValue("decoration:rounding", 3));
        QVERIFY(!b->saveNow());
        QCOMPARE(b->error(), QString("Hyprland didn't accept this: hl.gesture: invalid direction \"sideways\""));
    }

    void aConfigErrorAfterReloadPutsTheOldFileBack() {
        Desktop d;
        auto b = d.backend();
        QVERIFY(b->setValue("decoration:rounding", 10));
        QVERIFY(b->saveNow());
        const QString good = read(d.paths.tweaksLua());
        d.runner->reloaded = false;
        d.runner->configErrorsAfterReload = "tweaks.lua:5: something broke";
        QVERIFY(b->setValue("decoration:rounding", 4));
        QVERIFY(!b->saveNow());
        QCOMPARE(read(d.paths.tweaksLua()), good);
    }

    // The first save adds the require line to hyprland.lua. Rolling it back
    // mustn't leave that line loading a tweaks.lua that isn't there, which
    // stops the rest of hyprland.lua loading ("module 'hypr.tweaks' not found").
    void aRolledBackFirstSaveLeavesARequirableFile() {
        Desktop d;
        auto b = d.backend();
        d.runner->configErrorsAfterReload = "tweaks.lua:5: something broke";
        QVERIFY(b->setValue("decoration:rounding", 10));
        QVERIFY(!b->saveNow());
        QVERIFY(read(d.paths.hyprlandLua()).contains("require(\"hypr.tweaks\")"));
        QVERIFY(QFileInfo::exists(d.paths.tweaksLua()));
        QVERIFY(!read(d.paths.tweaksLua()).contains("rounding"));
    }

    // Adding the require line moves the rest of hyprland.lua down a line, so
    // an error that was already there comes back with a new line number.
    void anErrorThatWasAlreadyThereDoesntBlockTheFirstSave() {
        Desktop d;
        auto b = d.backend();
        d.runner->configErrorsBefore = "/home/me/.config/hypr/hyprland.lua:30: bad value for gaps_in";
        d.runner->configErrorsAfterReload = "/home/me/.config/hypr/hyprland.lua:31: bad value for gaps_in";
        QVERIFY(b->setValue("decoration:rounding", 10));
        QVERIFY2(b->saveNow(), qPrintable(b->error()));
        QVERIFY(read(d.paths.tweaksLua()).contains("rounding"));
    }

    // Desktops an earlier version left with the line but no file are mended
    // as soon as Tweaks reads them.
    void aMissingTweaksLuaIsPutBack() {
        Desktop d;
        write(d.paths.hyprlandLua(), (read(d.paths.hyprlandLua()) + "require(\"hypr.tweaks\") -- Settings from the Tweaks app.\n").toUtf8());
        QVERIFY(!QFileInfo::exists(d.paths.tweaksLua()));
        auto b = d.backend();
        QVERIFY(QFileInfo::exists(d.paths.tweaksLua()));
        QVERIFY(d.runner->calls.contains("hyprctl reload config-only"));
    }

    void shellSettingsUseTheirOwnCommands() {
        Desktop d;
        auto b = d.backend();
        QVERIFY(b->setValue("dock.position", "left"));
        QVERIFY(b->setValue("dock.autohide", true));
        QVERIFY(b->setValue("gtk.buttons", "close,minimize,maximize:"));
        b->pin("firefox");
        QVERIFY(b->saveNow());
        QVERIFY(d.runner->calls.contains("omarchy dock position left"));
        QVERIFY(d.runner->calls.contains("omarchy dock autohide on"));
        QVERIFY(d.runner->calls.contains("gsettings set org.gnome.desktop.wm.preferences button-layout close,minimize,maximize:"));
        QVERIFY(d.runner->calls.contains("omarchy dock pinned org.gnome.Nautilus firefox"));
    }

    void advancedOptionsTakeTheirType() {
        Desktop d;
        d.runner->options["misc:vfr"] = true;
        d.runner->options["general:col.active_border"] = QString("rgba(ffffffff)");
        auto b = d.backend();
        QVERIFY(b->setAdvanced("misc.vfr", "off"));
        QVERIFY(b->setAdvanced("general:col.active_border", "rgba(33ccffee)"));
        QVERIFY(!b->setAdvanced("misc:nope", "1"));
        QVERIFY(!b->setAdvanced("misc:vfr", "maybe"));
        const QString lua = b->generatedLua();
        QVERIFY2(lua.contains("vfr = false"), qPrintable(lua));
        QVERIFY(lua.contains("[\"col.active_border\"] = \"rgba(33ccffee)\""));
        // Lua spelling works too, and a gradient goes in as a table.
        QCOMPARE(Backend::normalizeOption("general.col.active_border"), QString("general:col.active_border"));
        QCOMPARE(Backend::normalizeOption("decoration.blur.size"), QString("decoration:blur:size"));
        QVERIFY(b->setAdvanced("general.col.active_border", "{ colors = { \"rgba(33ccffee)\", \"rgba(00ff99ee)\" }, angle = 45 }"));
        QVERIFY(b->generatedLua().contains("[\"col.active_border\"] = { colors = { \"rgba(33ccffee)\", \"rgba(00ff99ee)\" }, angle = 45 },"));
    }

    void storeRoundTrips() {
        Store store;
        store.options["decoration:rounding"] = 8;
        Control c;
        c.id = "custom:1";
        c.description = "Notes";
        c.dispatch = "hl.dsp.exec_cmd(\"obsidian\")";
        c.custom = true;
        c.keysChanged = true;
        c.keys = {"SUPER + N"};
        c.gestures = {{3, "up"}};
        store.controls << c;
        store.startup << "foo";
        const Store again = Store::fromJson(store.toJson());
        QCOMPARE(again.toJson(), store.toJson());
    }

    void keysAreNamedByWhereTheyAre() {
        // xkb keycodes are evdev codes + 8: 39 is S, 10 is 1, 36 is Return.
        QCOMPARE(KeyNames::fromScanCode(39, "us"), QString("S"));
        QCOMPARE(KeyNames::fromScanCode(10, "us"), QString("1"));
        QCOMPARE(KeyNames::fromScanCode(36, "us"), QString("RETURN"));
        QCOMPARE(KeyNames::fromScanCode(59, "us"), QString("comma"));
        QCOMPARE(KeyNames::fromScanCode(50, "us"), QString()); // Shift alone.
        // Shift doesn't turn 1 into "exclam".
        QCOMPARE(KeyNames::combine(Qt::MetaModifier | Qt::ShiftModifier, KeyNames::fromScanCode(10, "us")),
                 QString("SUPER + SHIFT + 1"));
        // AZERTY: the key left of S types Q.
        QCOMPARE(KeyNames::fromScanCode(38, "fr"), QString("Q"));
    }

    void keysAreNamedByWhatTheyTyped() {
        // X keysyms: s, S, 1, exclam, comma, Print, F5, Shift_L.
        QCOMPARE(KeyNames::fromKeysym(0x73, "us"), QString("S"));
        QCOMPARE(KeyNames::fromKeysym(0x53, "us"), QString("S"));
        QCOMPARE(KeyNames::fromKeysym(0x31, "us"), QString("1"));
        QCOMPARE(KeyNames::fromKeysym(0x21, "us"), QString("1"));      // Shift + 1 types "!".
        QCOMPARE(KeyNames::fromKeysym(0x40, "us"), QString("2"));      // Shift + 2 types "@".
        QCOMPARE(KeyNames::fromKeysym(0x3c, "us"), QString("comma"));  // Shift + , types "<".
        QCOMPARE(KeyNames::fromKeysym(0x2c, "us"), QString("comma"));
        QCOMPARE(KeyNames::fromKeysym(0xff61, "us"), QString("PRINT"));
        QCOMPARE(KeyNames::fromKeysym(0xffc2, "us"), QString("F5"));
        QCOMPARE(KeyNames::fromKeysym(0xffe1, "us"), QString());       // Shift alone.
        QCOMPARE(KeyNames::fromKeysym(0, "us"), QString());
        // On German keyboards Shift + 7 types "/".
        QCOMPARE(KeyNames::fromKeysym(0x2f, "de"), QString("7"));
    }

    // Against the real Hyprland, when one is running: every action in the
    // library builds a dispatcher it accepts (building one doesn't run it).
    void libraryDispatchersAreValid() {
        if (qEnvironmentVariableIsEmpty("HYPRLAND_INSTANCE_SIGNATURE"))
            QSKIP("Needs a running Hyprland");
        Runner runner;
        for (const auto &a : Controls::library()) {
            const auto r = runner.run("hyprctl", {"eval", "local d = " + a.dispatch + " if d == nil then error('nil') end"});
            QVERIFY2(r.ok() && !r.text().startsWith("error"), qPrintable(a.description + ": " + r.message()));
            if (a.dispatch.startsWith("hl.dsp.exec_cmd(")) {
                const QString program = a.dispatch.section('"', 1, 1).section(' ', 0, 0);
                QVERIFY2(!QStandardPaths::findExecutable(program).isEmpty(), qPrintable(a.description + ": " + program));
            }
        }
    }

    // Every Hyprland option the app shows exists under the name Tweaks writes.
    void optionsExistInLua() {
        if (qEnvironmentVariableIsEmpty("HYPRLAND_INSTANCE_SIGNATURE"))
            QSKIP("Needs a running Hyprland");
        Runner runner;
        for (const auto &s : Schema::settings()) {
            if (s.target != Schema::Target::Hypr)
                continue;
            const QString path = LuaGen::luaPath(s.id).join('.');
            const auto r = runner.run("hyprctl", {"eval", "if hl.get_config('" + path + "') == nil then error('missing') end"});
            QVERIFY2(r.ok() && !r.text().startsWith("error"), qPrintable(s.id + " as " + path + ": " + r.message()));
        }
    }

    // Omarchy's own lock files take the shape-unlock edits, each exactly once.
    void lockScreenPatchesApply() {
        const QString stock = ShapeLock::Paths::defaults().stockDir;
        if (!QFile::exists(stock + "/Service.qml"))
            QSKIP("Omarchy's lock screen isn't installed");
        QString error;
        const QString service = ShapeLock::patchService(read(stock + "/Service.qml"), &error);
        QVERIFY2(!service.isEmpty(), qPrintable(error));
        QVERIFY(service.contains("import \"ShapeUnlock.js\" as ShapeUnlock"));
        QVERIFY(service.contains("function submitShape(points)"));
        QVERIFY(service.contains("if (result === PamResult.Success) { root.shapeFailures = 0; root.finishUnlock() }"));
        QCOMPARE(service.count("onShapeDrawn"), 1);  // The real lock, not the preview.
        QVERIFY(service.contains("/.config/tweaks/unlock-shape.json"));
        QVERIFY(service.contains("shapeAvailable: root.shapeAvailable\n      })"));
        const QString view = ShapeLock::patchLockView(read(stock + "/LockView.qml"), &error);
        QVERIFY2(!view.isEmpty(), qPrintable(error));
        QVERIFY(view.indexOf("ShapePad {") > view.indexOf("onPositionChanged: root.wakeRequested()"));
        QVERIFY(view.indexOf("ShapePad {") < view.indexOf("BorderSurface {"));
        // The pointer is hidden by a layer above everything else.
        QVERIFY(view.endsWith("      horizontalAlignment: Text.AlignHCenter\n    }\n\n    MouseArea {\n"
                              "      anchors.fill: parent\n      acceptedButtons: Qt.NoButton\n"
                              "      cursorShape: root.shapeEnabled ? Qt.BlankCursor : Qt.ArrowCursor\n    }\n  }\n}\n"));
        // Every brace still has its pair.
        QCOMPARE(view.count('{'), view.count('}'));
        QCOMPARE(service.count('{'), service.count('}'));
        // A lock screen that changed shape is refused, not patched wrongly.
        QVERIFY(ShapeLock::patchService("import QtQuick\n", &error).isEmpty());
        QVERIFY(!error.isEmpty());
    }

    // The recognizer the lock screen runs, in the same JavaScript engine.
    void shapesAreToldApart() {
        QFile file(":/ShapeUnlock.js");
        QVERIFY(file.open(QIODevice::ReadOnly));
        QJSEngine js;
        QString code = QString::fromUtf8(file.readAll());
        code.remove(".pragma library");
        js.evaluate(code);
        const QJSValue result = js.evaluate(R"(
            function stroke(c, scale, dx, wobble, seed) {
                var s = seed, pts = []
                function r() { s = (s * 9301 + 49297) % 233280; return s / 233280 - 0.5 }
                for (var k = 0; k < c.length - 1; k++)
                    for (var i = 0; i <= 30; i++) {
                        var t = i / 30
                        pts.push({ x: dx + scale * (c[k][0] + (c[k+1][0] - c[k][0]) * t) + wobble * r(),
                                   y: scale * (c[k][1] + (c[k+1][1] - c[k][1]) * t) + wobble * r() })
                    }
                return pts
            }
            var V = [[0,0],[50,100],[100,0]]
            var rec = [1,2,3].map(function(i) { return normalize(stroke(V, 2 + i * 0.3, i * 40, 8, i)) })
            var th = thresholdFor(rec);
            [matches(stroke(V, 4, 300, 12, 9), rec, th),
             matches(stroke([[0,100],[50,0],[100,100]], 2, 0, 6, 3), rec, th),
             matches(stroke([[100,0],[50,100],[0,0]], 2, 0, 6, 2), rec, th),
             matches(stroke([[0,0],[100,0],[0,100],[100,100]], 2, 0, 6, 13), rec, th),
             matches([{x: 0, y: 0}, {x: 10, y: 10}], rec, th)]
        )");
        QVERIFY2(!result.isError(), qPrintable(result.toString()));
        QCOMPARE(result.property(0).toBool(), true);   // A bigger, shifted V.
        QCOMPARE(result.property(1).toBool(), false);  // Upside down.
        QCOMPARE(result.property(2).toBool(), false);  // Drawn the other way.
        QCOMPARE(result.property(3).toBool(), false);  // A Z.
        QCOMPARE(result.property(4).toBool(), false);  // A click.
    }

    void nmcliFieldsSplitWithEscapes() {
        QCOMPARE(Network::splitTerse("*:Cafe\\: Free:72:WPA2"), QStringList({"*", "Cafe: Free", "72", "WPA2"}));
        QCOMPARE(Network::splitTerse(" :back\\\\slash:40:"), QStringList({" ", "back\\slash", "40", ""}));
    }

    void wifiQrCodesFollowTheFormat() {
        QCOMPARE(Network::qrPayload("vivek pc", "mypassword123"), QString("WIFI:T:WPA;S:vivek pc;P:mypassword123;;"));
        QCOMPARE(Network::qrPayload("a;b:c", "p,w\\d"), QString("WIFI:T:WPA;S:a\\;b\\:c;P:p\\,w\\\\d;;"));
        QCOMPARE(Network::qrPayload("Open Cafe", ""), QString("WIFI:T:nopass;S:Open Cafe;;"));
        if (QStandardPaths::findExecutable("qrencode").isEmpty())
            return;
        QString error;
        const QByteArray png = Network::qrPng(Network::qrPayload("vivek pc", "mypassword123"), &error);
        QVERIFY2(png.startsWith("\x89PNG"), qPrintable(error));
    }

    void hotspotNeedsAGoodPassword() {
        FakeRunner fake;
        Network net(fake);
        QString error;
        QVERIFY(!net.startHotspot("MyHotspot", "short", "", &error));
        QVERIFY(error.contains("8"));
        QVERIFY(!net.startHotspot("", "longenough", "", &error));
        QVERIFY(!net.startHotspot("MyHotspot", "longenough", "6ghz", &error));
    }

    // From the Omarchy app template ---------------------------------------------

    void themeFallsBack() {
        QTemporaryDir dir;
        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QString("#FFD60A"));
    }

    void translatorFallsBackToEnglish() {
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("en"));
        QVERIFY(translator.translate("Main", "Save").isNull());
    }
};

QTEST_MAIN(TweaksTests)
#include "tweaks_tests.moc"
