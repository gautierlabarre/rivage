// SPDX-FileCopyrightText: 2026 Gautier LABARRE
// SPDX-License-Identifier: GPL-3.0-or-later

#include "language.h"

#include <QCoreApplication>
#include <QLibraryInfo>
#include <QSettings>

Language::Language(QObject *parent) : QObject(parent)
{
    m_language = QSettings().value(QStringLiteral("ui/language")).toString();
    if (!supportedLanguages().contains(m_language))
        m_language.clear();
    apply();
}

QStringList Language::supportedLanguages()
{
    return {QStringLiteral("fr"), QStringLiteral("en")};
}

QString Language::resolve(const QString &setting, const QLocale &system)
{
    const QStringList supported = supportedLanguages();
    if (supported.contains(setting))
        return setting;
    // uiLanguages() suit l'ordre de préférence de l'utilisateur (LANGUAGE=de:fr… donne le français)
    for (const QString &name : system.uiLanguages()) {
        const QString code = QLocale::languageToCode(QLocale(name).language());
        if (supported.contains(code))
            return code;
    }
    return QStringLiteral("en");
}

void Language::setLanguage(const QString &language)
{
    const QString value = supportedLanguages().contains(language) ? language : QString();
    if (value == m_language)
        return;
    m_language = value;
    if (value.isEmpty())
        QSettings().remove(QStringLiteral("ui/language"));
    else
        QSettings().setValue(QStringLiteral("ui/language"), value);
    apply();
}

void Language::apply()
{
    const QLocale system = QLocale::system();
    m_effective = resolve(m_language, system);

    // Nombres et dates : ceux du système s'il parle cette langue (fr_CA reste fr_CA), sinon ceux de la langue choisie
    QLocale::setDefault(QLocale::languageToCode(system.language()) == m_effective ? system : QLocale(m_effective));

    QCoreApplication::removeTranslator(&m_appTranslator);
    QCoreApplication::removeTranslator(&m_qtTranslator);
    // Les sources sont en français ; rivage_fr ne contient que les formes du pluriel
    if (m_appTranslator.load(QStringLiteral(":/i18n/rivage_") + m_effective))
        QCoreApplication::installTranslator(&m_appTranslator);
    // Textes de Qt lui-même (boîtes de dialogue…), s'ils sont installés
    if (m_qtTranslator.load(QLocale(m_effective), QStringLiteral("qt"), QStringLiteral("_"),
                            QLibraryInfo::path(QLibraryInfo::TranslationsPath)))
        QCoreApplication::installTranslator(&m_qtTranslator);

    emit changed();
}
