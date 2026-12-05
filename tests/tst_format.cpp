// SPDX-FileCopyrightText: 2026 Gautier LABARRE
// SPDX-License-Identifier: GPL-3.0-or-later

#include <QtTest>

#include "transmissionclient.h"

class TstFormat : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase() { QLocale::setDefault(QLocale(QLocale::English)); }   // "." as the decimal separator

    void bytesAreDecimalLikeTransmission()
    {
        QCOMPARE(TransmissionClient::formatBytes(0), QStringLiteral("0 B"));
        QCOMPARE(TransmissionClient::formatBytes(999), QStringLiteral("999 B"));
        QCOMPARE(TransmissionClient::formatBytes(1000), QStringLiteral("1.0 kB"));
        QCOMPARE(TransmissionClient::formatBytes(1500000), QStringLiteral("1.5 MB"));
        QCOMPARE(TransmissionClient::formatBytes(2000000000), QStringLiteral("2.0 GB"));
        QCOMPARE(TransmissionClient::formatBytes(1000000000000), QStringLiteral("1.0 TB"));
        // No unit beyond TB
        QCOMPARE(TransmissionClient::formatBytes(500000000000000), QStringLiteral("500.0 TB"));
    }

    void binaryBytesForPieceSizes()
    {
        QCOMPARE(TransmissionClient::formatBytesBinary(16384), QStringLiteral("16.0 KiB"));
        QCOMPARE(TransmissionClient::formatBytesBinary(262144), QStringLiteral("256.0 KiB"));
        QCOMPARE(TransmissionClient::formatBytesBinary(4 * 1024 * 1024), QStringLiteral("4.0 MiB"));
    }

    void speed()
    {
        QCOMPARE(TransmissionClient::formatSpeed(0), QStringLiteral("—"));
        QCOMPARE(TransmissionClient::formatSpeed(-5), QStringLiteral("—"));
        QCOMPARE(TransmissionClient::formatSpeed(2000), QStringLiteral("2.0 kB/s"));
    }

    void eta()
    {
        QCOMPARE(TransmissionClient::formatEta(-1), QString());   // unknown
        QCOMPARE(TransmissionClient::formatEta(45), QStringLiteral("45 s"));
        QCOMPARE(TransmissionClient::formatEta(125), QStringLiteral("2 min"));
        QCOMPARE(TransmissionClient::formatEta(3700), QStringLiteral("1 h 01"));
        QCOMPARE(TransmissionClient::formatEta(90000), QStringLiteral("1 d"));
    }
};

QTEST_MAIN(TstFormat)
#include "tst_format.moc"
