#include "schema.h"

#include <QCoreApplication>
#include <QtGlobal>

namespace Schema {

namespace {

QString tr(const char *text) {
    return text && *text ? QCoreApplication::translate("Schema", text) : QString();
}

Setting hypr(const QString &page, const char *section, const QString &option, const char *label,
             const char *help, Kind kind, QVariant fallback) {
    Setting s{option, page, section, label, help, kind, Target::Hypr};
    s.fallback = fallback;
    return s;
}

Setting range(Setting s, double min, double max, double step, const char *unit = "") {
    s.min = min;
    s.max = max;
    s.step = step;
    s.unit = unit;
    return s;
}

Setting choices(Setting s, QList<Choice> list) {
    s.choices = list;
    return s;
}

Setting omarchy(const QString &page, const char *section, const QString &id, const char *label, const char *help,
                Kind kind, QVariant fallback, QStringList read, QStringList write) {
    Setting s{id, page, section, label, help, kind, Target::Omarchy};
    s.fallback = fallback;
    s.read = read;
    s.write = write;
    return s;
}

Setting gnome(const QString &page, const char *section, const QString &id, const char *label, const char *help,
              Kind kind, QVariant fallback, const QString &schema, const QString &key) {
    Setting s{id, page, section, label, help, kind, Target::GSettings};
    s.fallback = fallback;
    s.gschema = schema;
    s.gkey = key;
    return s;
}

QList<Setting> build() {
    QList<Setting> list;
    const auto B = Kind::Bool, I = Kind::Int, F = Kind::Float, C = Kind::Choice, T = Kind::Text;

    // Trackpad & mouse.
    const char *tp = QT_TRANSLATE_NOOP("Schema", "Trackpad");
    list << hypr("trackpad", tp, "input:touchpad:natural_scroll", QT_TRANSLATE_NOOP("Schema", "Natural scrolling"),
                 QT_TRANSLATE_NOOP("Schema", "Content follows your fingers, like on a Mac or a phone."), B, false)
         << hypr("trackpad", tp, "input:touchpad:tap-to-click", QT_TRANSLATE_NOOP("Schema", "Tap to click"),
                 QT_TRANSLATE_NOOP("Schema", "A light tap counts as a click."), B, true)
         << hypr("trackpad", tp, "input:touchpad:clickfinger_behavior", QT_TRANSLATE_NOOP("Schema", "Click with two fingers to right-click"),
                 QT_TRANSLATE_NOOP("Schema", "Otherwise the bottom-right corner of the pad is the right button."), B, false)
         << choices(hypr("trackpad", tp, "input:touchpad:drag_3fg", QT_TRANSLATE_NOOP("Schema", "Drag with fingers"),
                         QT_TRANSLATE_NOOP("Schema", "Move windows and selections without pressing. Fingers used here can't also run a gesture."), C, 0),
                    {{"0", QT_TRANSLATE_NOOP("Schema", "Off")}, {"1", QT_TRANSLATE_NOOP("Schema", "Three fingers")}, {"2", QT_TRANSLATE_NOOP("Schema", "Four fingers")}})
         << hypr("trackpad", tp, "input:touchpad:tap-and-drag", QT_TRANSLATE_NOOP("Schema", "Tap and drag"),
                 QT_TRANSLATE_NOOP("Schema", "Tap, then keep your finger down to drag."), B, true)
         << choices(hypr("trackpad", tp, "input:touchpad:drag_lock", QT_TRANSLATE_NOOP("Schema", "Drag lock"),
                         QT_TRANSLATE_NOOP("Schema", "Keep dragging after you lift your finger."), C, 0),
                    {{"0", QT_TRANSLATE_NOOP("Schema", "Off")}, {"1", QT_TRANSLATE_NOOP("Schema", "For a moment")}, {"2", QT_TRANSLATE_NOOP("Schema", "Until the next tap")}})
         << hypr("trackpad", tp, "input:touchpad:disable_while_typing", QT_TRANSLATE_NOOP("Schema", "Ignore the trackpad while typing"),
                 "", B, true)
         << hypr("trackpad", tp, "input:touchpad:middle_button_emulation", QT_TRANSLATE_NOOP("Schema", "Middle-click with left and right together"),
                 "", B, false)
         << range(hypr("trackpad", tp, "input:touchpad:scroll_factor", QT_TRANSLATE_NOOP("Schema", "Scrolling speed"),
                       "", F, 1.0), 0.1, 3, 0.05, "×");

    const char *pointer = QT_TRANSLATE_NOOP("Schema", "Pointer");
    list << range(hypr("trackpad", pointer, "input:sensitivity", QT_TRANSLATE_NOOP("Schema", "Pointer speed"),
                       QT_TRANSLATE_NOOP("Schema", "For the trackpad and every mouse."), F, 0.0), -1, 1, 0.05)
         << choices(hypr("trackpad", pointer, "input:accel_profile", QT_TRANSLATE_NOOP("Schema", "Acceleration"),
                         QT_TRANSLATE_NOOP("Schema", "Flat moves the pointer the same distance however fast you move."), C, ""),
                    {{"", QT_TRANSLATE_NOOP("Schema", "Device default")}, {"adaptive", QT_TRANSLATE_NOOP("Schema", "Adaptive")}, {"flat", QT_TRANSLATE_NOOP("Schema", "Flat")}})
         << choices(hypr("trackpad", pointer, "input:follow_mouse", QT_TRANSLATE_NOOP("Schema", "Focus"),
                         QT_TRANSLATE_NOOP("Schema", "Which window gets your typing."), C, 1),
                    {{"1", QT_TRANSLATE_NOOP("Schema", "The window under the pointer")},
                     {"0", QT_TRANSLATE_NOOP("Schema", "The window you click (like macOS)")},
                     {"2", QT_TRANSLATE_NOOP("Schema", "Click for typing, hover for scrolling")}})
         << hypr("trackpad", pointer, "cursor:no_warps", QT_TRANSLATE_NOOP("Schema", "Leave the pointer where it is"),
                 QT_TRANSLATE_NOOP("Schema", "Don't jump the pointer to a window you switch to with the keyboard."), B, false);

    const char *mouse = QT_TRANSLATE_NOOP("Schema", "Mouse");
    list << hypr("trackpad", mouse, "input:natural_scroll", QT_TRANSLATE_NOOP("Schema", "Natural scrolling with a mouse wheel"), "", B, false)
         << range(hypr("trackpad", mouse, "input:scroll_factor", QT_TRANSLATE_NOOP("Schema", "Wheel speed"), "", F, 1.0), 0.1, 3, 0.05, "×")
         << hypr("trackpad", mouse, "input:left_handed", QT_TRANSLATE_NOOP("Schema", "Left-handed buttons"), "", B, false)
         << hypr("trackpad", mouse, "misc:middle_click_paste", QT_TRANSLATE_NOOP("Schema", "Paste with the middle button"), "", B, true);

    const char *feel = QT_TRANSLATE_NOOP("Schema", "How swiping between workspaces feels");
    list << range(hypr("trackpad", feel, "gestures:workspace_swipe_distance", QT_TRANSLATE_NOOP("Schema", "Swipe distance"),
                       QT_TRANSLATE_NOOP("Schema", "How far to swipe for a whole workspace."), I, 300), 100, 1200, 10, "px")
         << hypr("trackpad", feel, "gestures:workspace_swipe_invert", QT_TRANSLATE_NOOP("Schema", "Invert swipe direction"), "", B, true)
         << range(hypr("trackpad", feel, "gestures:workspace_swipe_cancel_ratio", QT_TRANSLATE_NOOP("Schema", "Swipe needed to switch"),
                       QT_TRANSLATE_NOOP("Schema", "A shorter swipe snaps back."), F, 0.5), 0, 1, 0.05)
         << range(hypr("trackpad", feel, "gestures:workspace_swipe_min_speed_to_force", QT_TRANSLATE_NOOP("Schema", "Flick speed"),
                       QT_TRANSLATE_NOOP("Schema", "A flick at least this fast always switches. 0 turns flicks off."), I, 30), 0, 200, 1)
         << hypr("trackpad", feel, "gestures:workspace_swipe_forever", QT_TRANSLATE_NOOP("Schema", "Keep going past the next workspace"), "", B, false)
         << hypr("trackpad", feel, "gestures:workspace_swipe_create_new", QT_TRANSLATE_NOOP("Schema", "Swiping past the last makes a new one"), "", B, true);

    // Keyboard.
    const char *typing = QT_TRANSLATE_NOOP("Schema", "Typing");
    list << range(hypr("keyboard", typing, "input:repeat_rate", QT_TRANSLATE_NOOP("Schema", "Key repeat rate"),
                       QT_TRANSLATE_NOOP("Schema", "Characters per second while a key is held."), I, 25), 5, 100, 1, "/s")
         << range(hypr("keyboard", typing, "input:repeat_delay", QT_TRANSLATE_NOOP("Schema", "Delay until repeat"), "", I, 600), 100, 1500, 10, "ms")
         << hypr("keyboard", typing, "input:numlock_by_default", QT_TRANSLATE_NOOP("Schema", "Num Lock on at start"), "", B, false);

    const char *layout = QT_TRANSLATE_NOOP("Schema", "Layout");
    list << hypr("keyboard", layout, "input:kb_layout", QT_TRANSLATE_NOOP("Schema", "Layouts"),
                 QT_TRANSLATE_NOOP("Schema", "Comma-separated, like us,de. The first one decides how shortcuts are read."), T, "us")
         << hypr("keyboard", layout, "input:kb_variant", QT_TRANSLATE_NOOP("Schema", "Variants"),
                 QT_TRANSLATE_NOOP("Schema", "One per layout, like intl. Leave empty for the standard one."), T, "")
         << hypr("keyboard", layout, "input:kb_options", QT_TRANSLATE_NOOP("Schema", "Options"),
                 QT_TRANSLATE_NOOP("Schema", "XKB options, comma-separated. altwin:swap_alt_win puts Super where the Mac Command key is; ctrl:nocaps turns Caps Lock into Ctrl. Keep omarchy:shift_caps_compose for Omarchy's compose key."), T, "")
         << hypr("keyboard", QT_TRANSLATE_NOOP("Schema", "Shortcuts"), "binds:workspace_back_and_forth",
                 QT_TRANSLATE_NOOP("Schema", "Pressing the current workspace's key goes back"), "", B, false);

    // Windows.
    const char *arrange = QT_TRANSLATE_NOOP("Schema", "Arrangement");
    list << choices(omarchy("windows", arrange, "workspace.layout", QT_TRANSLATE_NOOP("Schema", "New workspaces"),
                            QT_TRANSLATE_NOOP("Schema", "Floating gives every window a title bar, shadows and the dock, like macOS."), C, "dwindle",
                            {"omarchy", "hyprland", "workspace", "layout", "default"},
                            {"omarchy", "hyprland", "workspace", "layout", "default", "%1"}),
                    {{"dwindle", QT_TRANSLATE_NOOP("Schema", "Tiling")}, {"scrolling", QT_TRANSLATE_NOOP("Schema", "Scrolling columns")},
                     {"floating", QT_TRANSLATE_NOOP("Schema", "Floating (like macOS)")}})
         << hypr("windows", arrange, "general:resize_on_border", QT_TRANSLATE_NOOP("Schema", "Resize by dragging edges"), "", B, false)
         << hypr("windows", arrange, "misc:focus_on_activate", QT_TRANSLATE_NOOP("Schema", "Let apps bring themselves to the front"), "", B, false);

    const char *shape = QT_TRANSLATE_NOOP("Schema", "Shape");
    list << range(hypr("windows", shape, "decoration:rounding", QT_TRANSLATE_NOOP("Schema", "Corner radius"),
                       QT_TRANSLATE_NOOP("Schema", "macOS windows use about 10."), I, 0), 0, 30, 1, "px")
         << range(hypr("windows", shape, "decoration:rounding_power", QT_TRANSLATE_NOOP("Schema", "Corner smoothness"),
                       QT_TRANSLATE_NOOP("Schema", "2 is a plain circle; higher values give Apple's smoother squircle corners."), F, 2.0), 1, 10, 0.1)
         << range(hypr("windows", shape, "general:gaps_in", QT_TRANSLATE_NOOP("Schema", "Space between windows"), "", I, 5), 0, 40, 1, "px")
         << range(hypr("windows", shape, "general:gaps_out", QT_TRANSLATE_NOOP("Schema", "Space at screen edges"), "", I, 10), 0, 60, 1, "px")
         << range(hypr("windows", shape, "general:border_size", QT_TRANSLATE_NOOP("Schema", "Border width"), "", I, 2), 0, 10, 1, "px");

    const char *see = QT_TRANSLATE_NOOP("Schema", "Transparency");
    list << range(hypr("windows", see, "decoration:active_opacity", QT_TRANSLATE_NOOP("Schema", "Focused window"), "", F, 1.0), 0.3, 1, 0.01)
         << range(hypr("windows", see, "decoration:inactive_opacity", QT_TRANSLATE_NOOP("Schema", "Other windows"), "", F, 1.0), 0.3, 1, 0.01)
         << hypr("windows", see, "decoration:dim_inactive", QT_TRANSLATE_NOOP("Schema", "Dim other windows"), "", B, false)
         << range(hypr("windows", see, "decoration:dim_strength", QT_TRANSLATE_NOOP("Schema", "How much to dim"), "", F, 0.5), 0, 1, 0.01);

    // Effects.
    const char *blur = QT_TRANSLATE_NOOP("Schema", "Blur");
    list << hypr("effects", blur, "decoration:blur:enabled", QT_TRANSLATE_NOOP("Schema", "Blur behind see-through windows"), "", B, true)
         << range(hypr("effects", blur, "decoration:blur:size", QT_TRANSLATE_NOOP("Schema", "Blur size"), "", I, 8), 1, 20, 1)
         << range(hypr("effects", blur, "decoration:blur:passes", QT_TRANSLATE_NOOP("Schema", "Blur passes"),
                       QT_TRANSLATE_NOOP("Schema", "More is smoother and costs more battery."), I, 1), 1, 6, 1);
    const char *shadow = QT_TRANSLATE_NOOP("Schema", "Shadows and motion");
    list << hypr("effects", shadow, "decoration:shadow:enabled", QT_TRANSLATE_NOOP("Schema", "Window shadows"), "", B, true)
         << range(hypr("effects", shadow, "decoration:shadow:range", QT_TRANSLATE_NOOP("Schema", "Shadow size"), "", I, 4), 0, 60, 1, "px")
         << hypr("effects", shadow, "animations:enabled", QT_TRANSLATE_NOOP("Schema", "Animations"), "", B, true);

    // Dock and menu bar, both owned by the Omarchy shell.
    const char *dock = QT_TRANSLATE_NOOP("Schema", "Dock");
    list << choices(omarchy("dock", dock, "dock.position", QT_TRANSLATE_NOOP("Schema", "Position on screen"),
                            QT_TRANSLATE_NOOP("Schema", "The dock shows on floating workspaces."), C, "bottom",
                            {"omarchy", "dock", "position"}, {"omarchy", "dock", "position", "%1"}),
                    {{"bottom", QT_TRANSLATE_NOOP("Schema", "Bottom")}, {"left", QT_TRANSLATE_NOOP("Schema", "Left")},
                     {"right", QT_TRANSLATE_NOOP("Schema", "Right")}, {"top", QT_TRANSLATE_NOOP("Schema", "Top")}})
         << omarchy("dock", dock, "dock.autohide", QT_TRANSLATE_NOOP("Schema", "Hide the dock until the pointer reaches it"), "", B, false,
                    {"omarchy", "dock", "autohide"}, {"omarchy", "dock", "autohide", "%1"});

    const char *bar = QT_TRANSLATE_NOOP("Schema", "Menu bar");
    list << choices(omarchy("dock", bar, "bar.position", QT_TRANSLATE_NOOP("Schema", "Position on screen"),
                            QT_TRANSLATE_NOOP("Schema", "macOS keeps it at the top."), C, "top",
                            {"@shell", "bar.position"}, {"omarchy", "bar", "position", "%1"}),
                    {{"top", QT_TRANSLATE_NOOP("Schema", "Top")}, {"bottom", QT_TRANSLATE_NOOP("Schema", "Bottom")},
                     {"left", QT_TRANSLATE_NOOP("Schema", "Left")}, {"right", QT_TRANSLATE_NOOP("Schema", "Right")}})
         << choices(omarchy("dock", bar, "bar.background", QT_TRANSLATE_NOOP("Schema", "Background"), "", C, "opaque",
                            {"omarchy", "bar", "background"}, {"omarchy", "bar", "background", "%1"}),
                    {{"opaque", QT_TRANSLATE_NOOP("Schema", "Solid")}, {"glassy", QT_TRANSLATE_NOOP("Schema", "Glass (blurred)")},
                     {"none", QT_TRANSLATE_NOOP("Schema", "None")}})
         << omarchy("dock", bar, "bar.clock", QT_TRANSLATE_NOOP("Schema", "Clock format"),
                    QT_TRANSLATE_NOOP("Schema", "ddd d MMM  HH:mm shows Tue 1 Dec  14:05, like macOS. h:mm AP gives a 12-hour clock."), T, "dddd HH:mm",
                    {"omarchy", "bar", "get", "omarchy.clock", "format"}, {"omarchy", "bar", "set", "omarchy.clock", "format", "%1"});

    // Appearance of GTK apps and the pointer.
    const char *apps = QT_TRANSLATE_NOOP("Schema", "Apps");
    list << choices(gnome("appearance", apps, "gtk.buttons", QT_TRANSLATE_NOOP("Schema", "Window buttons in apps"),
                          QT_TRANSLATE_NOOP("Schema", "For apps that draw their own title bar, like Files."), C, "appmenu:close",
                          "org.gnome.desktop.wm.preferences", "button-layout"),
                    {{"close,minimize,maximize:", QT_TRANSLATE_NOOP("Schema", "Left: close, minimize, maximize (macOS)")},
                     {"appmenu:minimize,maximize,close", QT_TRANSLATE_NOOP("Schema", "Right: minimize, maximize, close")},
                     {"appmenu:close", QT_TRANSLATE_NOOP("Schema", "Right: close only (Omarchy)")}})
         << choices(gnome("appearance", apps, "gtk.scheme", QT_TRANSLATE_NOOP("Schema", "Apps prefer"),
                          QT_TRANSLATE_NOOP("Schema", "Omarchy themes set this too, so a theme change may switch it back."), C, "prefer-dark",
                          "org.gnome.desktop.interface", "color-scheme"),
                    {{"prefer-dark", QT_TRANSLATE_NOOP("Schema", "Dark")}, {"prefer-light", QT_TRANSLATE_NOOP("Schema", "Light")},
                     {"default", QT_TRANSLATE_NOOP("Schema", "App default")}})
         << gnome("appearance", apps, "gtk.font", QT_TRANSLATE_NOOP("Schema", "Interface font"),
                  QT_TRANSLATE_NOOP("Schema", "Name and size, like Inter 11. Install the font first."), T, "Adwaita Sans 11",
                  "org.gnome.desktop.interface", "font-name")
         << gnome("appearance", apps, "gtk.icons", QT_TRANSLATE_NOOP("Schema", "Icon theme"),
                  QT_TRANSLATE_NOOP("Schema", "A folder name in /usr/share/icons, like WhiteSur-dark."), T, "Adwaita",
                  "org.gnome.desktop.interface", "icon-theme");
    const char *cursor = QT_TRANSLATE_NOOP("Schema", "Pointer");
    list << range(hypr("appearance", cursor, "cursor:inactive_timeout", QT_TRANSLATE_NOOP("Schema", "Hide the pointer when still"),
                       QT_TRANSLATE_NOOP("Schema", "Seconds. 0 never hides it."), F, 0.0), 0, 30, 0.5, "s")
         << hypr("appearance", cursor, "cursor:hide_on_key_press", QT_TRANSLATE_NOOP("Schema", "Hide the pointer while typing"), "", B, false);

    return list;
}

} // namespace

const QList<Setting> &settings() {
    static const QList<Setting> list = build();
    return list;
}

const QList<Page> &pages() {
    static const QList<Page> list = {
        {"controls", QT_TRANSLATE_NOOP("Schema", "Controls"), QStringLiteral("\uf11b"), "#5856d6", true},
        {"network", QT_TRANSLATE_NOOP("Schema", "Wi-Fi & Hotspot"), QStringLiteral("\uf1eb"), "#0a84ff", true},
        {"trackpad", QT_TRANSLATE_NOOP("Schema", "Trackpad & Mouse"), QStringLiteral("\uf25a"), "#5e5ce6", false},
        {"keyboard", QT_TRANSLATE_NOOP("Schema", "Keyboard"), QStringLiteral("\uf11c"), "#8e8e93", false},
        {"windows", QT_TRANSLATE_NOOP("Schema", "Windows"), QStringLiteral("\uf2d2"), "#30b0c7", false},
        {"effects", QT_TRANSLATE_NOOP("Schema", "Effects"), QStringLiteral("\uf0d0"), "#bf5af2", false},
        {"dock", QT_TRANSLATE_NOOP("Schema", "Dock & Menu Bar"), QStringLiteral("\uf009"), "#ff9f0a", false},
        {"appearance", QT_TRANSLATE_NOOP("Schema", "Appearance"), QStringLiteral("\uf1fc"), "#ff375f", false},
        {"lock", QT_TRANSLATE_NOOP("Schema", "Lock Screen"), QStringLiteral("\uf023"), "#ff9500", true},
        {"startup", QT_TRANSLATE_NOOP("Schema", "Startup Apps"), QStringLiteral("\uf135"), "#30d158", true},
        {"advanced", QT_TRANSLATE_NOOP("Schema", "Advanced"), QStringLiteral("\uf1de"), "#636366", true},
    };
    return list;
}

const Setting *find(const QString &id) {
    for (const auto &s : settings())
        if (s.id == id)
            return &s;
    return nullptr;
}

QVariantMap toQml(const Setting &s) {
    static const char *kinds[] = {"bool", "int", "float", "choice", "text"};
    QVariantList choiceList;
    for (const auto &c : s.choices)
        choiceList << QVariantMap{{"value", c.value}, {"label", tr(c.label)}};
    return {
        {"id", s.id},
        {"label", tr(s.label)},
        {"help", tr(s.help)},
        {"kind", kinds[int(s.kind)]},
        {"min", s.min},
        {"max", s.max},
        {"step", s.step},
        {"unit", QString::fromUtf8(s.unit)},
        {"choices", choiceList},
        {"hypr", s.target == Target::Hypr},
    };
}

QVariantList pagesForQml() {
    QVariantList out;
    for (const auto &page : pages()) {
        QVariantList sections;
        QString current;
        QVariantList rows;
        auto flush = [&] {
            if (!rows.isEmpty())
                sections << QVariantMap{{"title", tr(current.toUtf8().constData())}, {"settings", rows}};
            rows.clear();
        };
        for (const auto &s : settings()) {
            if (s.page != page.id)
                continue;
            if (QString::fromUtf8(s.section) != current) {
                flush();
                current = QString::fromUtf8(s.section);
            }
            rows << toQml(s);
        }
        flush();
        out << QVariantMap{{"id", page.id}, {"title", tr(page.title)}, {"icon", page.icon},
                           {"color", page.color}, {"custom", page.custom}, {"sections", sections}};
    }
    return out;
}

QVariant coerce(const Setting &s, const QVariant &value) {
    const QString text = value.toString().trimmed();
    switch (s.kind) {
    case Kind::Bool: {
        if (value.typeId() == QMetaType::Bool)
            return value.toBool();
        const QString t = text.toLower();
        if (t == "true" || t == "1" || t == "on" || t == "yes")
            return true;
        if (t == "false" || t == "0" || t == "off" || t == "no")
            return false;
        return {};
    }
    case Kind::Int: {
        bool ok = false;
        const double d = text.toDouble(&ok);
        if (!ok || d < s.min || d > s.max)
            return {};
        return qRound(d);
    }
    case Kind::Float: {
        bool ok = false;
        const double d = text.toDouble(&ok);
        if (!ok || d < s.min - 1e-9 || d > s.max + 1e-9)
            return {};
        // Rounded to the slider's step, so 0.30000000004 never reaches a file.
        return qRound(d / s.step) * s.step;
    }
    case Kind::Choice:
        for (const auto &c : s.choices)
            if (c.value == text)
                return c.value;
        return {};
    case Kind::Text:
        if (text.contains('\n'))
            return {};
        return text;
    }
    return {};
}

} // namespace Schema
