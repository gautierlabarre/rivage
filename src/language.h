// SPDX-FileCopyrightText: 2026 Gautier LABARRE
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QLocale>
#include <QObject>
#include <QString>
#include <QTranslator>

// Interface language. Defaults to the system's (French if the system prefers it to English, English otherwise);
// the "ui/language" setting forces it. The change applies right away: `changed` is emitted once the
// translations are installed, and the caller refreshes the interface (QQmlEngine::retranslate…).
class Language : public QObject
{
    Q_OBJECT
    // "" = system language, otherwise a code from supportedLanguages()
    Q_PROPERTY(QString language READ language WRITE setLanguage NOTIFY changed)
    // Language actually in use ("fr" or "en")
    Q_PROPERTY(QString effective READ effective NOTIFY changed)

public:
    explicit Language(QObject *parent = nullptr);

    QString language() const { return m_language; }
    void setLanguage(const QString &language);
    QString effective() const { return m_effective; }

    static QStringList supportedLanguages();   // English (the source language) first
    // Language to use for this setting and this system: the first preferred system language we can display,
    // English otherwise
    static QString resolve(const QString &setting, const QLocale &system);

signals:
    void changed();

private:
    void apply();

    QString m_language;
    QString m_effective;
    QTranslator m_appTranslator;
    QTranslator m_qtTranslator;
};
