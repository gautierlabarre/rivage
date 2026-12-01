// SPDX-FileCopyrightText: 2026 Gautier LABARRE
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QLocale>
#include <QObject>
#include <QString>
#include <QTranslator>

// Langue de l'interface. Par défaut celle du système (français si le système le préfère à l'anglais, anglais sinon) ;
// le réglage « ui/language » la force. Le changement s'applique tout de suite : `changed` est émis une fois les
// traductions installées, à l'appelant de rafraîchir l'interface (QQmlEngine::retranslate…).
class Language : public QObject
{
    Q_OBJECT
    // "" = langue du système, sinon un code de supportedLanguages()
    Q_PROPERTY(QString language READ language WRITE setLanguage NOTIFY changed)
    // Langue réellement utilisée ("fr" ou "en")
    Q_PROPERTY(QString effective READ effective NOTIFY changed)

public:
    explicit Language(QObject *parent = nullptr);

    QString language() const { return m_language; }
    void setLanguage(const QString &language);
    QString effective() const { return m_effective; }

    static QStringList supportedLanguages();   // le français (langue des sources) en premier
    // Langue à utiliser pour ce réglage, ce système : la première langue préférée du système qu'on sait afficher,
    // l'anglais à défaut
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
