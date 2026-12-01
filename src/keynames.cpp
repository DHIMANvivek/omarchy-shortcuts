#include "keynames.h"

#include <QHash>
#include <QSet>
#include <xkbcommon/xkbcommon.h>

#include "luagen.h"

namespace KeyNames {

namespace {

struct Keymap {
    xkb_context *context = nullptr;
    xkb_keymap *keymap = nullptr;
    xkb_state *state = nullptr;
    QHash<xkb_keysym_t, xkb_keysym_t> base; // Shifted symbol -> the key's own.
    ~Keymap() {
        if (state) xkb_state_unref(state);
        if (keymap) xkb_keymap_unref(keymap);
        if (context) xkb_context_unref(context);
    }
};

// One keymap per layout, built once: compiling a keymap takes a few milliseconds.
Keymap *keymapFor(const QString &layout, const QString &variant) {
    static QHash<QString, Keymap *> cache;
    const QString key = layout + "|" + variant;
    if (auto *found = cache.value(key))
        return found;
    auto *k = new Keymap;
    k->context = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
    if (k->context) {
        const QByteArray l = layout.toUtf8(), v = variant.toUtf8();
        xkb_rule_names names{nullptr, nullptr, l.isEmpty() ? nullptr : l.constData(),
                             v.isEmpty() ? nullptr : v.constData(), nullptr};
        k->keymap = xkb_keymap_new_from_names(k->context, &names, XKB_KEYMAP_COMPILE_NO_FLAGS);
        if (k->keymap) {
            k->state = xkb_state_new(k->keymap);
            // What Shift types on each key, back to the key's unshifted symbol.
            for (xkb_keycode_t code = xkb_keymap_min_keycode(k->keymap); code <= xkb_keymap_max_keycode(k->keymap); ++code) {
                const xkb_keysym_t *plain = nullptr, *shifted = nullptr;
                if (xkb_keymap_key_get_syms_by_level(k->keymap, code, 0, 0, &plain) < 1
                    || xkb_keymap_key_get_syms_by_level(k->keymap, code, 0, 1, &shifted) < 1)
                    continue;
                if (shifted[0] != plain[0] && !k->base.contains(shifted[0]))
                    k->base.insert(shifted[0], plain[0]);
            }
        }
    }
    cache.insert(key, k);
    return k;
}

Keymap *keymapOf(const QString &layout, const QString &variant) {
    const QString first = layout.section(',', 0, 0).trimmed();
    return keymapFor(first.isEmpty() ? "us" : first, variant.section(',', 0, 0).trimmed());
}

// "Return" -> "RETURN", "s" -> "S", modifiers -> nothing: names written the
// way Omarchy writes its own bindings.
QString nameOf(xkb_keysym_t sym) {
    char name[64];
    if (sym == XKB_KEY_NoSymbol || xkb_keysym_get_name(sym, name, sizeof name) <= 0)
        return {};
    QString out = QString::fromLatin1(name);

    static const QSet<QString> modifiers{"Shift_L", "Shift_R", "Control_L", "Control_R", "Alt_L", "Alt_R",
                                         "Super_L", "Super_R", "Meta_L", "Meta_R", "Hyper_L", "Hyper_R",
                                         "ISO_Level3_Shift", "Caps_Lock", "Num_Lock"};
    if (modifiers.contains(out))
        return {};
    // Spelled the way Omarchy writes its own bindings, so they read alike.
    static const QSet<QString> upper{"Return", "space", "Tab", "Escape", "BackSpace", "Left", "Right", "Up", "Down", "Print"};
    if (out.size() == 1 || upper.contains(out))
        out = out.toUpper();
    return out;
}

} // namespace

QString fromScanCode(quint32 scanCode, const QString &layout, const QString &variant) {
    Keymap *k = keymapOf(layout, variant);
    if (!k->state || scanCode == 0)
        return {};
    // No modifiers are pressed in this state, so this is the key's base symbol.
    const xkb_keysym_t sym = xkb_state_key_get_one_sym(k->state, scanCode);
    if (sym == XKB_KEY_NoSymbol)
        return QStringLiteral("code:%1").arg(scanCode);
    const QString name = nameOf(sym);
    return name;
}

QString fromKeysym(quint32 keysym, const QString &layout, const QString &variant) {
    if (keysym == 0)
        return {};
    Keymap *k = keymapOf(layout, variant);
    xkb_keysym_t sym = keysym;
    if (k->base.contains(sym))
        sym = k->base.value(sym);
    else
        sym = xkb_keysym_to_lower(sym);
    return nameOf(sym);
}

QString combine(int qtModifiers, const QString &key) {
    if (key.isEmpty())
        return {};
    QStringList parts;
    if (qtModifiers & Qt::MetaModifier) parts << "SUPER";
    if (qtModifiers & Qt::ControlModifier) parts << "CTRL";
    if (qtModifiers & Qt::AltModifier) parts << "ALT";
    if (qtModifiers & Qt::ShiftModifier) parts << "SHIFT";
    parts << key;
    return LuaGen::canonicalKeys(parts.join(" + "));
}

} // namespace KeyNames
