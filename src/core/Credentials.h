#pragma once

#include <QHash>
#include <QObject>
#include <QString>

// Passwords live in the operating system's credential store:
// macOS Keychain, Windows Credential Manager, or Secret Service on Linux.
// They are never written to Phosphor's own files.
//
// On macOS all passwords share one Keychain item. The Keychain asks before
// a newly installed version of an app reads an item, once per item, so one
// item means one question after an update instead of one per connection.
// Passwords saved by older versions (one item per connection) move into it
// the first time they're used. Windows limits the size of one item, and
// neither Windows nor Linux asks per item, so there each connection keeps
// its own item.
class Credentials : public QObject
{
    Q_OBJECT
    // Changes whenever a password is saved or removed, so QML bindings on
    // hasSavedPassword() update.
    Q_PROPERTY(int revision READ revision NOTIFY changed)
public:
    explicit Credentials(QObject *parent = nullptr);

    Q_INVOKABLE void setPassword(const QString &connectionId, const QString &password);
    Q_INVOKABLE void removePassword(const QString &connectionId);
    Q_INVOKABLE bool hasPassword(const QString &connectionId) const;
    // Whether a password is saved, without reading it (reading can make the
    // macOS Keychain ask). Kept as a list of connection ids in the settings;
    // no passwords there.
    Q_INVOKABLE bool hasSavedPassword(const QString &connectionId) const;
    // "Keychain", "Credential Manager" or "keyring", for the interface.
    Q_INVOKABLE QString storeName() const;
    int revision() const { return m_revision; }

    // Blocking read (spins a local event loop); used when a session starts.
    QString password(const QString &connectionId) const;

signals:
    void changed();

private:
    void markSaved(const QString &connectionId, bool saved);
    QStringList savedIds() const;
    int m_revision = 0;
    // The shared item (macOS). Loaded once, on first use.
    bool loadShared() const;
    bool saveShared() const;
    mutable bool m_loaded = false;
    mutable QHash<QString, QString> m_shared;
};
