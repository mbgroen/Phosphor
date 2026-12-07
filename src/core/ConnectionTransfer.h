#pragma once

#include <QHash>
#include <QObject>
#include <QUrl>
#include <QVariantList>
#include <QVariantMap>

class ConnectionStore;
class Credentials;

// Moves connections from one computer to another in a .phr file.
// Exposed to QML as "Transfer".
//
// The file is JSON: the chosen connections with their settings and groups,
// plus, only when the user asks, their saved passwords encrypted with a
// password of the user's choice (AES-256-GCM, key from Argon2id; files
// from 0.1.7 used PBKDF2-SHA256 and still open).
// Things that only make sense on this computer stay out: previews, the
// session log, when it was last used, an RDP shared folder. A key file in
// the home folder is written as "~/…".
class ConnectionTransfer : public QObject
{
    Q_OBJECT
public:
    ConnectionTransfer(ConnectionStore *store, Credentials *credentials, QObject *parent = nullptr);

    // ---- export ----
    // The connections a jump host link pulls in as well: ids among `ids` plus
    // the saved connections they go through.
    Q_INVOKABLE QStringList withJumpHosts(const QStringList &ids) const;
    // How many of `ids` have a saved password (reading none of them).
    Q_INVOKABLE int savedPasswordCount(const QStringList &ids) const;
    // Writes the file. An empty passphrase leaves passwords out. Returns an
    // error message, or "" when done.
    Q_INVOKABLE QString exportFile(const QStringList &ids, const QUrl &file, const QString &passphrase);
    // "Lab.phr", "Phosphor connections.phr", …
    Q_INVOKABLE QString suggestedName(const QStringList &ids) const;
    // The shortest file password the export sheet accepts.
    static constexpr int kMinPasswordLength = 12;
    Q_INVOKABLE int minPasswordLength() const { return kMinPasswordLength; }
    // A strong random password, like "k7mq-x3vr-…" (five groups of four).
    Q_INVOKABLE QString suggestPassword() const;
    // 0 too short, 1 weak, 2 fair, 3 strong: a rough hint, not a guarantee.
    Q_INVOKABLE int passwordStrength(const QString &password) const;

    // ---- import ----
    // Reads a file and keeps it for importSelected(). Returns
    // {error, fileName, hasPasswords, items: [{id, name, proto, host, group,
    // os, via, viaName, matchId, matchName}]}; error is "" when it worked.
    Q_INVOKABLE QVariantMap readFile(const QUrl &file);
    // Decrypts the passwords in the file read last. False for a wrong password.
    Q_INVOKABLE bool unlock(const QString &passphrase);
    // Imports the file read last. `choices` maps a connection's id in the
    // file to "add", "replace" (the matching saved connection) or "skip".
    // Returns {connections, groups, passwords}.
    Q_INVOKABLE QVariantMap importSelected(const QVariantMap &choices);
    // Forgets the file read last (and its decrypted passwords).
    Q_INVOKABLE void clear();

    // A .phr file opened from Finder, Explorer or the command line.
    void openExternal(const QString &path) { emit fileOpened(QUrl::fromLocalFile(path)); }

    // The file format, for tests: build and parse without touching the
    // store or the keychain.
    // `pbkdf2` writes the 0.1.7 key derivation, to test that such files open.
    static QByteArray encode(const QList<QVariantMap> &connections, const QHash<QString, QString> &passwords,
                             const QString &passphrase, bool pbkdf2 = false);
    static bool decryptPasswords(const QVariantMap &sealed, const QString &passphrase,
                                 QHash<QString, QString> *passwords);

signals:
    void fileOpened(const QUrl &file);

private:
    ConnectionStore *m_store;
    Credentials *m_credentials;
    QList<QVariantMap> m_read;              // connections in the file read last
    QVariantMap m_sealed;                   // its encrypted passwords, if any
    QHash<QString, QString> m_passwords;    // decrypted, by id in the file
};
