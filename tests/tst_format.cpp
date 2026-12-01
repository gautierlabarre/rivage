// SPDX-FileCopyrightText: 2026 Gautier LABARRE
// SPDX-License-Identifier: GPL-3.0-or-later

#include <QtTest>

#include "transmissionclient.h"

class TstFormat : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase() { QLocale::setDefault(QLocale(QLocale::English)); }   // « . » comme séparateur décimal

    void bytesAreDecimalLikeTransmission()
    {
        QCOMPARE(TransmissionClient::formatBytes(0), QStringLiteral("0 o"));
        QCOMPARE(TransmissionClient::formatBytes(999), QStringLiteral("999 o"));
        QCOMPARE(TransmissionClient::formatBytes(1000), QStringLiteral("1.0 ko"));
        QCOMPARE(TransmissionClient::formatBytes(1500000), QStringLiteral("1.5 Mo"));
        QCOMPARE(TransmissionClient::formatBytes(2000000000), QStringLiteral("2.0 Go"));
        QCOMPARE(TransmissionClient::formatBytes(1000000000000), QStringLiteral("1.0 To"));
        // Pas d unité au-delà du To
        QCOMPARE(TransmissionClient::formatBytes(500000000000000), QStringLiteral("500.0 To"));
    }

    void binaryBytesForPieceSizes()
    {
        QCOMPARE(TransmissionClient::formatBytesBinary(16384), QStringLiteral("16.0 Kio"));
        QCOMPARE(TransmissionClient::formatBytesBinary(262144), QStringLiteral("256.0 Kio"));
        QCOMPARE(TransmissionClient::formatBytesBinary(4 * 1024 * 1024), QStringLiteral("4.0 Mio"));
    }

    void speed()
    {
        QCOMPARE(TransmissionClient::formatSpeed(0), QStringLiteral("—"));
        QCOMPARE(TransmissionClient::formatSpeed(-5), QStringLiteral("—"));
        QCOMPARE(TransmissionClient::formatSpeed(2000), QStringLiteral("2.0 ko/s"));
    }

    void eta()
    {
        QCOMPARE(TransmissionClient::formatEta(-1), QString());   // inconnu
        QCOMPARE(TransmissionClient::formatEta(45), QStringLiteral("45 s"));
        QCOMPARE(TransmissionClient::formatEta(125), QStringLiteral("2 min"));
        QCOMPARE(TransmissionClient::formatEta(3700), QStringLiteral("1 h 01"));
        QCOMPARE(TransmissionClient::formatEta(90000), QStringLiteral("1 j"));
    }
};

QTEST_MAIN(TstFormat)
#include "tst_format.moc"
