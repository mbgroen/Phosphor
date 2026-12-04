#pragma once

#include <QObject>
#include <QVariantMap>

// Finds and checks SSH private keys, so the connection editor can offer a
// list of the keys in ~/.ssh instead of asking for a path.
//
// Only private keys are offered: picking the public half (id_ed25519.pub) is
// a common mix-up, so a .pub file is swapped for its private key when that
// sits next to it, and refused with an explanation when it doesn't.
class SshKeys : public QObject
{
    Q_OBJECT
public:
    explicit SshKeys(QObject *parent = nullptr);

    // The private keys in ~/.ssh, most common names first:
    // [{path: "~/.ssh/id_ed25519", name, type: "Ed25519", comment, encrypted}]
    Q_INVOKABLE QVariantList list() const;

    // Checks a file the user picked (a path, "~/..." or a file:// URL).
    // Returns the fields of list() plus ok, or ok=false and error.
    Q_INVOKABLE QVariantMap inspect(const QString &file) const;

    // For tests: what a file holds, from its contents.
    static QVariantMap describe(const QString &absolutePath);
};
