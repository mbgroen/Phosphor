#pragma once

#include <QObject>
#include <QString>

// Passwords live in the operating system's credential store:
// macOS Keychain, Windows Credential Manager, or Secret Service on Linux.
// They are never written to Phosphor's own files.
class Credentials : public QObject
{
    Q_OBJECT
public:
    explicit Credentials(QObject *parent = nullptr);

    Q_INVOKABLE void setPassword(const QString &connectionId, const QString &password);
    Q_INVOKABLE void removePassword(const QString &connectionId);
    Q_INVOKABLE bool hasPassword(const QString &connectionId) const;

    // Blocking read (spins a local event loop); used when a session starts.
    QString password(const QString &connectionId) const;
};
