// SPDX-FileCopyrightText: 2026 Gautier LABARRE
// SPDX-License-Identifier: GPL-3.0-or-later

#include <QtTest>

#include "ignorerules.h"

class TstIgnoreRules : public QObject
{
    Q_OBJECT

private slots:
    void emptyPatterns()
    {
        QVERIFY(IgnoreRules(QString()).isEmpty());
        QVERIFY(IgnoreRules(QStringLiteral("  , ;")).isEmpty());
        QVERIFY(!IgnoreRules(QStringLiteral("*.nfo")).isEmpty());
    }

    void nameOnlyPatternMatchesAnywhereAndIgnoresCase()
    {
        const IgnoreRules rules(QStringLiteral("*.nfo"));
        const QStringList files{"Film/a.mkv", "Film/info.NFO", "Film/Extras/deep.nfo", "Film/b.srt"};
        QCOMPARE(rules.unwanted(files), (QList<int>{1, 2}));
    }

    void severalSeparators()
    {
        const IgnoreRules rules(QStringLiteral("*.nfo, *sample*;Thumbs.db  readme?.txt"));
        const QStringList files{"T/a.mkv", "T/b.nfo", "T/movie-SAMPLE.mkv", "T/Thumbs.db", "T/readme1.txt", "T/readme12.txt"};
        QCOMPARE(rules.unwanted(files), (QList<int>{1, 2, 3, 4}));
    }

    void pathPatternIgnoresTheRootFolder()
    {
        const IgnoreRules rules(QStringLiteral("Sample/*"));
        const QStringList files{"Film/a.mkv", "Film/Sample/s.mkv", "Film/Sample/deep/s2.mkv"};
        // « * » traverse les « / » : tout le sous-dossier Sample, mais pas le dossier racine « Film »
        QCOMPARE(rules.unwanted(files), (QList<int>{1, 2}));
        // Le nom du dossier racine du torrent n'est jamais pris pour un motif de chemin
        QCOMPARE(IgnoreRules(QStringLiteral("Film/*")).unwanted(files), QList<int>());
    }

    void singleFileTorrentHasNoRootFolder()
    {
        const IgnoreRules rules(QStringLiteral("*.nfo"));
        QCOMPARE(rules.unwanted({"movie.mkv", "movie.nfo"}), (QList<int>{1}));
    }

    void leavesEverythingAloneWhenAllWouldBeUnchecked()
    {
        // Un torrent qui ne contient qu'un .nfo : on n'y touche pas
        QCOMPARE(IgnoreRules(QStringLiteral("*.nfo")).unwanted({"only.nfo"}), QList<int>());
        QCOMPARE(IgnoreRules(QStringLiteral("*.nfo")).unwanted({"T/a.nfo", "T/b.NFO"}), QList<int>());
    }

    void nothingToDo()
    {
        QCOMPARE(IgnoreRules(QStringLiteral("*.nfo")).unwanted({"T/a.mkv"}), QList<int>());
        QCOMPARE(IgnoreRules(QStringLiteral("*.nfo")).unwanted({}), QList<int>());
    }
};

QTEST_MAIN(TstIgnoreRules)
#include "tst_ignorerules.moc"
