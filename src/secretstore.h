// SPDX-FileCopyrightText: 2026 Gautier LABARRE
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QObject>
#include <QString>

// Where the RPC password lives.
//
// With QtKeychain (HAVE_QTKEYCHAIN): in the desktop's secret store (KWallet, GNOME Keyring / Secret Service…).
// A password left in the settings file by an older version is moved there, then removed from the file.
// Without QtKeychain, or when no secret store answers: in the settings file, as "rpc/password".
//
// In every case the settings file is restricted to its owner (0600), since it holds the daemon address and the user
// name, and possibly the password.
class SecretStore : public QObject
{
    Q_OBJECT

public:
    explicit SecretStore(QObject *parent = nullptr);

    // Reads the password; `loaded` follows, always asynchronously (a secret store may have to ask the user first)
    void load();
    // Stores the password (an empty one removes it)
    void store(const QString &password);

    // Restricts the settings file to its owner (0600). Safe to call when the file does not exist yet.
    static void restrictSettingsFile();

    // Whether the secret store is used. False without QtKeychain, in tests, or after a secret store error.
    bool usesKeychain() const { return m_keychain; }

signals:
    void loaded(const QString &password);

private:
    void storeInFile(const QString &password);
    void removeFromFile();

    bool m_keychain = false;
};
