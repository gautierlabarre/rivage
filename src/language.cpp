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
    // uiLanguages() follows the user's order of preference (LANGUAGE=de:fr… gives French)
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

    // Numbers and dates: the system's if it speaks this language (fr_CA stays fr_CA), otherwise those of the chosen language
    QLocale::setDefault(QLocale::languageToCode(system.language()) == m_effective ? system : QLocale(m_effective));

    QCoreApplication::removeTranslator(&m_appTranslator);
    QCoreApplication::removeTranslator(&m_qtTranslator);
    // Source strings are in English; rivage_en only holds the plural forms
    if (m_appTranslator.load(QStringLiteral(":/i18n/rivage_") + m_effective))
        QCoreApplication::installTranslator(&m_appTranslator);
    // Strings from Qt itself (dialogs…), if installed
    if (m_qtTranslator.load(QLocale(m_effective), QStringLiteral("qt"), QStringLiteral("_"),
                            QLibraryInfo::path(QLibraryInfo::TranslationsPath)))
        QCoreApplication::installTranslator(&m_qtTranslator);

    emit changed();
}
