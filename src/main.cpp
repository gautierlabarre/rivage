// SPDX-FileCopyrightText: 2026 Gautier LABARRE
// SPDX-License-Identifier: GPL-3.0-or-later

#include <QDir>
#include <cstdio>
#include <QGuiApplication>
#include <QIcon>
#include <QUrl>
#include <QWindow>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>

#include "kdecolors.h"
#include "language.h"
#include "singleinstance.h"
#include "torrentmodel.h"
#include "transmissionclient.h"

// Command-line arguments -> items to add. A file becomes an absolute URL here, while the working directory
// of this launch is still known (an instance that is already running has a different one).
static QStringList itemsFromArguments(const QStringList &args)
{
    QStringList items;
    for (const QString &arg : args) {
        if (arg.isEmpty())
            continue;
        if (arg.startsWith(QLatin1String("magnet:")) || arg.startsWith(QLatin1String("http://"))
            || arg.startsWith(QLatin1String("https://")))
            items << arg;
        else
            items << QUrl::fromUserInput(arg, QDir::currentPath(), QUrl::AssumeLocalFile).toString();
    }
    return items;
}

int main(int argc, char *argv[])
{
    // --version and --help need no display (and no running instance): answer before Qt starts
    for (int i = 1; i < argc; ++i) {
        const QByteArray arg(argv[i]);
        if (arg == "--version" || arg == "-v") {
            printf("Rivage %s\n", RIVAGE_VERSION);
            return 0;
        }
        if (arg == "--help" || arg == "-h") {
            printf("Usage: rivage [--version] [--help] [magnet-link | torrent-file | url]...\n"
                   "Desktop client for transmission-daemon. Items given on the command line are added to\n"
                   "the running window, or to a new one.\n");
            return 0;
        }
    }

    // On KDE, follow the desktop colour scheme and fonts (like Dolphin),
    // even if the launcher did not pass the variable on.
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORMTHEME")
        && qEnvironmentVariable("XDG_CURRENT_DESKTOP").contains(QLatin1String("KDE"), Qt::CaseInsensitive))
        qputenv("QT_QPA_PLATFORMTHEME", "kde");

    QGuiApplication app(argc, argv);
    app.setOrganizationName("rivage");
    app.setApplicationName("rivage");
    app.setApplicationVersion(QStringLiteral(RIVAGE_VERSION));
    app.setApplicationDisplayName("Rivage");
    app.setDesktopFileName(QStringLiteral(RIVAGE_APP_ID));
    app.setWindowIcon(QIcon(QStringLiteral(":/icons/rivage.png")));

    // A single window: if Rivage is already running, it receives our arguments and we stop here
    const QStringList items = itemsFromArguments(app.arguments().mid(1));
    SingleInstance single;
    if (!single.claim(items))
        return 0;

    // Language: the system's by default, can be changed in the settings (installed before loading the QML)
    Language language;

    // "Basic" style: no imposed look, everything comes from Theme.qml
    QQuickStyle::setStyle("Basic");

    qmlRegisterType<TorrentFilter>("Rivage.Backend", 1, 0, "TorrentFilter");
    qmlRegisterUncreatableType<TorrentModel>("Rivage.Backend", 1, 0, "TorrentModel", "provided by the client");
    qmlRegisterUncreatableType<Formatter>("Rivage.Backend", 1, 0, "Formatter", "provided by the client");

    KdeColors kdeColors;
    qmlRegisterSingletonInstance("Rivage.Backend", 1, 0, "KdeColors", &kdeColors);

    TransmissionClient client;

    QQmlApplicationEngine engine;
#ifdef RIVAGE_DEV_QML_DIR
    // Development only (RIVAGE_DEV_QML_DIR CMake option): RIVAGE_QML_DIR holds a "Rivage/" folder
    // with the .qml files from disk; it takes precedence over the embedded module, so no rebuild is needed.
    // Never in a distributed binary: this variable would allow replacing the whole interface.
    const QString devQmlDir = qEnvironmentVariable("RIVAGE_QML_DIR");
    if (!devQmlDir.isEmpty())
        engine.addImportPath(devQmlDir);
#endif
    engine.rootContext()->setContextProperty("transmission", &client);
    engine.rootContext()->setContextProperty("appLanguage", &language);
    // Language change in the settings: QML strings (qsTr), then formats and messages coming from the client
    QObject::connect(&language, &Language::changed, &engine, [&engine, &client] {
        engine.retranslate();
        client.retranslate();
    });
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed,
                     &app, [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.loadFromModule("Rivage", "Main");
#else
    engine.addImportPath(QStringLiteral("qrc:/"));
    engine.load(QUrl(QStringLiteral("qrc:/Rivage/Main.qml")));
    if (engine.rootObjects().isEmpty())
        return 1;
#endif

    // Opened with a .torrent or a magnet link (double-click, browser): add it
    const auto add = [&client](const QStringList &list) {
        for (const QString &item : list) {
            if (item.startsWith(QLatin1String("magnet:")) || item.startsWith(QLatin1String("http://"))
                || item.startsWith(QLatin1String("https://")))
                client.addMagnet(item, true);
            else
                client.addTorrentFile(QUrl(item), true);
        }
    };
    add(items);

    // Another launch: add what it brings and raise the window (the compositor may only
    // flag it in the task bar if it refuses to give it focus)
    QObject::connect(&single, &SingleInstance::received, &app, [&](const QStringList &list) {
        add(list);
        if (engine.rootObjects().isEmpty())
            return;
        if (auto *window = qobject_cast<QWindow *>(engine.rootObjects().first())) {
            window->setWindowStates(window->windowStates() & ~Qt::WindowMinimized);
            window->show();
            window->raise();
            window->requestActivate();
        }
    });

    return app.exec();
}
