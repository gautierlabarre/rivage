// SPDX-FileCopyrightText: 2026 Gautier LABARRE
// SPDX-License-Identifier: GPL-3.0-or-later

#include <QDir>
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

// Arguments de la ligne de commande -> éléments à ajouter. Un fichier devient une URL absolue ici, pendant qu'on
// connaît encore le dossier courant du lancement (une instance déjà ouverte n'a pas le même).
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
    app.setWindowIcon(QIcon(QStringLiteral(":/icons/rivage.png")));

    // Une seule fenêtre : si Rivage tourne déjà, il reçoit nos arguments et on s'arrête là
    const QStringList items = itemsFromArguments(app.arguments().mid(1));
    SingleInstance single;
    if (!single.claim(items))
        return 0;

    // Langue : celle du système par défaut, modifiable dans les réglages (installée avant de charger le QML)
    Language language;

    // Style "Basic" : aucun habillage imposé, tout le look vient de Theme.qml
    QQuickStyle::setStyle("Basic");

    qmlRegisterType<TorrentFilter>("Rivage.Backend", 1, 0, "TorrentFilter");
    qmlRegisterUncreatableType<TorrentModel>("Rivage.Backend", 1, 0, "TorrentModel", "fourni par le client");
    qmlRegisterUncreatableType<Formatter>("Rivage.Backend", 1, 0, "Formatter", "fourni par le client");

    KdeColors kdeColors;
    qmlRegisterSingletonInstance("Rivage.Backend", 1, 0, "KdeColors", &kdeColors);

    TransmissionClient client;

    QQmlApplicationEngine engine;
#ifdef RIVAGE_DEV_QML_DIR
    // Développement uniquement (option CMake RIVAGE_DEV_QML_DIR) : RIVAGE_QML_DIR contient un dossier « Rivage/ »
    // avec les .qml du disque ; il passe avant le module embarqué, donc pas besoin de recompiler.
    // Jamais dans un binaire distribué : cette variable permettrait de remplacer toute l'interface.
    const QString devQmlDir = qEnvironmentVariable("RIVAGE_QML_DIR");
    if (!devQmlDir.isEmpty())
        engine.addImportPath(devQmlDir);
#endif
    engine.rootContext()->setContextProperty("transmission", &client);
    engine.rootContext()->setContextProperty("appLanguage", &language);
    // Changement de langue dans les réglages : textes QML (qsTr), puis formats et messages venant du client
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

    // Ouvert avec un .torrent ou un magnet (double-clic, navigateur) : on l'ajoute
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

    // Un autre lancement : on ajoute ce qu'il apporte et on ramène la fenêtre (le compositeur peut se contenter
    // de la signaler dans la barre des tâches s'il refuse de lui donner le focus)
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
