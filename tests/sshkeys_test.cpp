// Checks the SSH key finder used by the connection editor's key picker.
// Makes a few keys with ssh-keygen in a temporary home folder, then checks
// what SshKeys lists and how it handles public keys and other files.
// Prints "ok" on success.

#include "core/SshKeys.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QTemporaryDir>
#include <cstdio>

namespace {
int failures = 0;
void check(bool ok, const char *what)
{
    if (!ok) { fprintf(stderr, "FAIL %s\n", what); ++failures; }
}
bool keygen(const QString &file, const QStringList &args)
{
    QProcess p;
    p.start(QStringLiteral("ssh-keygen"), args + QStringList{QStringLiteral("-q"), QStringLiteral("-C"), QStringLiteral("test@example"),
                                                             QStringLiteral("-f"), file});
    return p.waitForFinished(20000) && p.exitCode() == 0;
}
} // namespace

int main(int argc, char **argv)
{
    QTemporaryDir home;
    qputenv("HOME", home.path().toUtf8());
    QCoreApplication app(argc, argv);
    const QString ssh = home.path() + QStringLiteral("/.ssh");
    QDir().mkpath(ssh);
    check(keygen(ssh + "/id_ed25519", {"-t", "ed25519", "-N", ""}), "make ed25519 key");
    check(keygen(ssh + "/work_rsa", {"-t", "rsa", "-b", "2048", "-N", "secret phrase"}), "make encrypted rsa key");
    check(keygen(ssh + "/old_ecdsa", {"-t", "ecdsa", "-m", "PEM", "-N", ""}), "make PEM ecdsa key");
    QFile::copy(ssh + "/id_ed25519.pub", ssh + "/orphan.pub");
    for (const char *other : {"known_hosts", "config", "authorized_keys"}) {
        QFile f(ssh + "/" + other);
        f.open(QIODevice::WriteOnly);
        f.write("Host example\n  User me\n");
    }

    SshKeys keys;
    const QVariantList list = keys.list();
    QStringList names;
    for (const QVariant &v : list) names << v.toMap().value("name").toString();
    check(names == QStringList({"id_ed25519", "old_ecdsa", "work_rsa"}), "lists exactly the private keys, id_ed25519 first");

    const QVariantMap ed = keys.inspect("~/.ssh/id_ed25519");
    check(ed.value("ok").toBool() && ed.value("type") == "Ed25519" && !ed.value("encrypted").toBool()
          && ed.value("comment") == "test@example" && ed.value("path") == "~/.ssh/id_ed25519", "ed25519 details");
    const QVariantMap rsa = keys.inspect(ssh + "/work_rsa");
    check(rsa.value("type") == "RSA" && rsa.value("encrypted").toBool(), "encrypted rsa key");
    const QVariantMap ec = keys.inspect(ssh + "/old_ecdsa");
    check(ec.value("ok").toBool() && ec.value("type") == "ECDSA", "PEM ecdsa key");

    const QVariantMap pub = keys.inspect("file://" + ssh + "/id_ed25519.pub");
    check(pub.value("ok").toBool() && pub.value("path") == "~/.ssh/id_ed25519", "a .pub file is swapped for its private key");
    const QVariantMap orphan = keys.inspect(ssh + "/orphan.pub");
    check(!orphan.value("ok").toBool() && orphan.value("error").toString().contains("public half"), "a lone public key is refused");
    check(!keys.inspect(ssh + "/known_hosts").value("ok").toBool(), "known_hosts is refused");
    check(!keys.inspect(ssh + "/missing").value("ok").toBool(), "a missing file is refused");

    if (failures) return 1;
    printf("ok\n");
    return 0;
}
