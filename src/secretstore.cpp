// SPDX-FileCopyrightText: 2026 Gautier LABARRE
// SPDX-License-Identifier: GPL-3.0-or-later

#include "secretstore.h"

#include <QDebug>
#include <QFile>
#include <QSettings>
#include <QStandardPaths>
#include <QTimer>

#ifdef HAVE_QTKEYCHAIN
#include <qt6keychain/keychain.h>
#endif

static const QString kSettingsKey = QStringLiteral("rpc/password");
#ifdef HAVE_QTKEYCHAIN
static const QString kService = QStringLiteral("rivage");
static const QString kKey = QStringLiteral("rpc-password");
#endif

SecretStore::SecretStore(QObject *parent) : QObject(parent)
{
#ifdef HAVE_QTKEYCHAIN
    // Tests never touch the user's real secret store
    m_keychain = !QStandardPaths::isTestModeEnabled();
#endif
}

void SecretStore::restrictSettingsFile()
{
    QSettings s;
    s.sync();
    const QString path = s.fileName();
    if (QFile::exists(path) && !QFile::setPermissions(path, QFile::ReadOwner | QFile::WriteOwner))
        qWarning() << "Rivage: cannot restrict the permissions of" << path;
}

void SecretStore::load()
{
    restrictSettingsFile();
    const QString inFile = QSettings().value(kSettingsKey).toString();
    if (inFile.isEmpty())
        removeFromFile();   // an empty "password=" line left by an older version

#ifdef HAVE_QTKEYCHAIN
    if (m_keychain) {
        auto *job = new QKeychain::ReadPasswordJob(kService, this);
        job->setKey(kKey);
        connect(job, &QKeychain::Job::finished, this, [this, job, inFile] {
            job->deleteLater();
            switch (job->error()) {
            case QKeychain::NoError:
                removeFromFile();   // the secret store wins: a copy in the file can only be older
                emit loaded(job->textData());
                return;
            case QKeychain::EntryNotFound:
                if (!inFile.isEmpty())
                    store(inFile);   // first run with a secret store: move the password out of the file
                emit loaded(inFile);
                return;
            default:
                qWarning() << "Rivage: secret store unavailable, the password stays in the settings file:"
                           << job->errorString();
                m_keychain = false;
                emit loaded(inFile);
                return;
            }
        });
        job->start();
        return;
    }
#endif
    QTimer::singleShot(0, this, [this, inFile] { emit loaded(inFile); });
}

void SecretStore::store(const QString &password)
{
#ifdef HAVE_QTKEYCHAIN
    if (m_keychain) {
        QKeychain::Job *job;
        if (password.isEmpty()) {
            job = new QKeychain::DeletePasswordJob(kService, this);
        } else {
            auto *write = new QKeychain::WritePasswordJob(kService, this);
            write->setTextData(password);
            job = write;
        }
        job->setKey(kKey);
        connect(job, &QKeychain::Job::finished, this, [this, job, password] {
            job->deleteLater();
            if (job->error() == QKeychain::NoError || job->error() == QKeychain::EntryNotFound) {
                removeFromFile();
                return;
            }
            qWarning() << "Rivage: cannot write to the secret store, the password goes to the settings file:"
                       << job->errorString();
            m_keychain = false;
            storeInFile(password);
        });
        job->start();
        return;
    }
#endif
    storeInFile(password);
}

void SecretStore::storeInFile(const QString &password)
{
    QSettings s;
    if (password.isEmpty())
        s.remove(kSettingsKey);
    else
        s.setValue(kSettingsKey, password);
    restrictSettingsFile();
}

void SecretStore::removeFromFile()
{
    QSettings s;
    if (!s.contains(kSettingsKey))
        return;
    s.remove(kSettingsKey);
    s.sync();
}
