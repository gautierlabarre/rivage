#include <QDir>
#include <QGuiApplication>
#include <QUrl>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>

#include "kdecolors.h"
#include "torrentmodel.h"
#include "transmissionclient.h"

int main(int argc, char *argv[])
{
    // Sous KDE, suit le schéma de couleurs et les polices du bureau (comme Dolphin),
    // même si la variable n'a pas été héritée par le lanceur.
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORMTHEME")
        && qEnvironmentVariable("XDG_CURRENT_DESKTOP").contains(QLatin1String("KDE"), Qt::CaseInsensitive))
        qputenv("QT_QPA_PLATFORMTHEME", "kde");

    QGuiApplication app(argc, argv);
    app.setOrganizationName("rivage");
    app.setApplicationName("rivage");
    app.setApplicationDisplayName("Rivage");
    app.setDesktopFileName("rivage");

    // Style "Basic" : aucun habillage imposé, tout le look vient de Theme.qml
    QQuickStyle::setStyle("Basic");

    qmlRegisterType<TorrentFilter>("Rivage.Backend", 1, 0, "TorrentFilter");
    qmlRegisterUncreatableType<TorrentModel>("Rivage.Backend", 1, 0, "TorrentModel", "fourni par le client");

    KdeColors kdeColors;
    qmlRegisterSingletonInstance("Rivage.Backend", 1, 0, "KdeColors", &kdeColors);

    TransmissionClient client;

    QQmlApplicationEngine engine;
    // Mode développement (voir ~/bin/rivage-dev) : RIVAGE_QML_DIR contient un dossier « Rivage/ »
    // avec les .qml du disque ; il passe avant le module embarqué, donc pas besoin de recompiler.
    const QString devQmlDir = qEnvironmentVariable("RIVAGE_QML_DIR");
    if (!devQmlDir.isEmpty())
        engine.addImportPath(devQmlDir);
    engine.rootContext()->setContextProperty("transmission", &client);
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

    // Ouvert avec un .torrent ou un magnet (double-clic, navigateur) : on l'ajoute
    for (const QString &arg : app.arguments().mid(1)) {
        if (arg.startsWith(QLatin1String("magnet:")) || arg.startsWith(QLatin1String("http")))
            client.addMagnet(arg);
        else
            client.addTorrentFile(QUrl::fromUserInput(arg, QDir::currentPath(), QUrl::AssumeLocalFile));
    }

    return app.exec();
}
