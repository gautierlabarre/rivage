// SPDX-FileCopyrightText: 2026 Gautier LABARRE
// SPDX-License-Identifier: GPL-3.0-or-later

#include <QtTest>

#include "language.h"

// Choice of the interface language: the setting if there is one, otherwise the preferred system language we can
// display, English otherwise
class TstLanguage : public QObject
{
    Q_OBJECT

private slots:
    void explicitSettingWins()
    {
        QCOMPARE(Language::resolve("en", QLocale("fr_FR")), QStringLiteral("en"));
        QCOMPARE(Language::resolve("fr", QLocale("de_DE")), QStringLiteral("fr"));
    }

    void followsTheSystem()
    {
        QCOMPARE(Language::resolve(QString(), QLocale("fr_FR")), QStringLiteral("fr"));
        QCOMPARE(Language::resolve(QString(), QLocale("fr_CA")), QStringLiteral("fr"));
        QCOMPARE(Language::resolve(QString(), QLocale("en_GB")), QStringLiteral("en"));
    }

    void unsupportedSystemLanguageFallsBackToEnglish()
    {
        QCOMPARE(Language::resolve(QString(), QLocale("de_DE")), QStringLiteral("en"));
        QCOMPARE(Language::resolve(QString(), QLocale("ja_JP")), QStringLiteral("en"));
    }

    void unknownSettingIsIgnored()
    {
        QCOMPARE(Language::resolve("xx", QLocale("fr_FR")), QStringLiteral("fr"));
    }
};

QTEST_GUILESS_MAIN(TstLanguage)
#include "tst_language.moc"
