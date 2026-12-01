// tweaks — macOS-style settings for Omarchy: every shortcut, gesture and
// desktop setting in one window, written to ~/.config/hypr/tweaks.lua.

#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickImageProvider>
#include <QQuickStyle>
#include <QUrl>

#include "backend.h"
#include "cli.h"
#include "theme.h"
#include "translator.h"

namespace {

// App icons for the dock and app pickers, by their theme name.
class IconProvider : public QQuickImageProvider {
public:
    IconProvider() : QQuickImageProvider(QQuickImageProvider::Pixmap) {}
    QPixmap requestPixmap(const QString &id, QSize *size, const QSize &requested) override {
        const int edge = requested.width() > 0 ? requested.width() : 48;
        QIcon icon = id.startsWith('/') ? QIcon(id) : QIcon::fromTheme(id);
        if (icon.isNull())
            icon = QIcon::fromTheme("application-x-executable");
        const QPixmap pixmap = icon.pixmap(edge, edge);
        if (size)
            *size = pixmap.size();
        return pixmap;
    }
};

} // namespace

int main(int argc, char *argv[]) {
    QStringList args;
    for (int i = 1; i < argc; ++i)
        args << QString::fromLocal8Bit(argv[i]);
    if (!args.isEmpty() && args.first() == "open")
        args.removeFirst();

    // Commands run without a display.
    const bool cli = Cli::handles(args);
    if (cli)
        qputenv("QT_QPA_PLATFORM", "offscreen");

    QGuiApplication app(argc, argv);
    app.setApplicationName("tweaks");
    app.setApplicationVersion(QStringLiteral(TWEAKS_VERSION));

    // Matches the window to tweaks.desktop, so the compositor (Wayland app_id)
    // and the launcher pick up the installed icon.
    app.setDesktopFileName("tweaks");
    app.setWindowIcon(QIcon::fromTheme("tweaks"));

    // Installed before anything is translated, and every qsTr() binding is
    // re-evaluated when the Omarchy language changes.
    Translator translator;
    app.installTranslator(&translator);

    if (cli)
        return Cli::run(args);

    QQuickStyle::setStyle("Material");

    Theme theme;
    Backend backend;

    QQmlApplicationEngine engine;
    engine.addImageProvider("icon", new IconProvider);
    QObject::connect(&translator, &Translator::changed, &engine, &QQmlEngine::retranslate);
    QObject::connect(&translator, &Translator::changed, &backend, &Backend::pagesChanged);
    engine.rootContext()->setContextProperty("translator", &translator);
    engine.rootContext()->setContextProperty("theme", &theme);
    engine.rootContext()->setContextProperty("backend", &backend);
    engine.load(QUrl("qrc:/Main.qml"));
    if (engine.rootObjects().isEmpty())
        return 1;

    return app.exec();
}
