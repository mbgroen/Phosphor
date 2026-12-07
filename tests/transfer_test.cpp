// The .phr file format: what goes in, what stays out, and the password
// encryption; then importing into a store of its own (Qt's test folders, a
// test keychain service), so your own connections and passwords are never
// touched.
//
//   cmake --build build --target phosphor-transfer-test && build/phosphor-transfer-test
//
// Prints "PASS" when every check holds.

#include "core/ConnectionStore.h"
#include "core/ConnectionTransfer.h"
#include "core/Credentials.h"

#include <QFile>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QUrl>
#include <QElapsedTimer>
#include <QRegularExpression>

#include <QCoreApplication>
#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <cstdio>

static int failures = 0;
static void check(bool ok, const char *what)
{
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) ++failures;
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    app.setApplicationVersion(QStringLiteral("test"));

    // --demo FILE: write a file with made-up connections (file password
    // "correct horse"), to try the import sheet with.
    if (argc == 3 && QByteArray(argv[1]) == "--demo") {
        const QList<QVariantMap> demo{
            {{"id", "d1"}, {"name", "Bastion"}, {"proto", "ssh"}, {"host", "bastion.example.com"}, {"group", "Lab"}, {"os", "linux"}},
            {{"id", "d2"}, {"name", "Linux desktop"}, {"proto", "rdp"}, {"host", "desktop.lab"}, {"via", "d1"}, {"group", "Lab"}, {"os", "linux"}},
            {{"id", "d3"}, {"name", "Build server"}, {"proto", "ssh"}, {"host", "build.lab"}, {"via", "d1"}, {"group", "Lab"}, {"os", "linux"}},
            {{"id", "d4"}, {"name", "Office PC"}, {"proto", "rdp"}, {"host", "office-pc.example.com"}, {"group", "Work"}, {"os", "windows"}},
            {{"id", "d5"}, {"name", "Router console"}, {"proto", "serial"}, {"host", "cu.usbserial-110"}},
        };
        QFile out(QString::fromLocal8Bit(argv[2]));
        if (!out.open(QIODevice::WriteOnly)) return 1;
        out.write(ConnectionTransfer::encode(demo, {{"d1", "demo"}}, QStringLiteral("correct horse")));
        return 0;
    }

    const QVariantMap jump{{"id", "j1"}, {"name", "Bastion"}, {"proto", "ssh"}, {"host", "bastion.example.com"},
                           {"lastConnected", "2026-12-01T10:00:00"},
                           {"ssh", QVariantMap{{"identityFile", QDir::homePath() + "/.ssh/id_ed25519"}}}};
    const QVariantMap rdp{{"id", "r1"}, {"name", "Desktop"}, {"proto", "rdp"}, {"host", "desktop.lab"}, {"via", "j1"},
                          {"group", "Lab"}, {"rdp", QVariantMap{{"sharedFolder", "/Users/someone/Shared"}, {"audio", false}}}};
    const QHash<QString, QString> passwords{{"j1", "jump secret"}, {"r1", "desktop secret ✓"}};

    // Without a passphrase: no passwords at all.
    {
        const QByteArray file = ConnectionTransfer::encode({jump, rdp}, passwords, QString());
        const QJsonObject root = QJsonDocument::fromJson(file).object();
        check(root.value("format").toString() == "phosphor-connections", "format name");
        check(root.value("version").toInt() == 1, "version");
        check(!root.contains("passwords"), "no passwords without a passphrase");
        check(!file.contains("secret"), "no password text in the file");
        const QJsonArray conns = root.value("connections").toArray();
        check(conns.size() == 2, "both connections");
        const QJsonObject j = conns.at(0).toObject(), r = conns.at(1).toObject();
        check(!j.contains("lastConnected"), "last used left out");
        check(j.value("ssh").toObject().value("identityFile").toString() == "~/.ssh/id_ed25519", "key path relative to home");
        check(!file.contains(QDir::homePath().toUtf8()), "no home folder path in the file");
        check(r.value("rdp").toObject().value("sharedFolder").toString().isEmpty(), "shared folder left out");
        check(r.value("rdp").toObject().value("audio").toBool() == false, "other settings kept");
        check(r.value("via").toString() == "j1" && r.value("group").toString() == "Lab", "jump host link and group kept");
    }

    // With a passphrase: encrypted, and only the right passphrase opens them.
    {
        const QByteArray file = ConnectionTransfer::encode({jump, rdp}, passwords, QStringLiteral("correct horse"));
        check(!file.contains("secret"), "passwords not readable in the file");
        const QVariantMap sealed = QJsonDocument::fromJson(file).object().value("passwords").toObject().toVariantMap();
        check(sealed.value("cipher").toString() == "aes-256-gcm", "AES-256-GCM");
        check(sealed.value("kdf").toString() == "argon2id" && sealed.value("passes").toInt() == 3
                  && sealed.value("memoryKiB").toInt() == 65536,
              "key from Argon2id, 3 passes over 64 MiB");
        QHash<QString, QString> out;
        check(!ConnectionTransfer::decryptPasswords(sealed, QStringLiteral("wrong"), &out), "wrong passphrase refused");
        check(ConnectionTransfer::decryptPasswords(sealed, QStringLiteral("correct horse"), &out), "right passphrase accepted");
        check(out == passwords, "passwords come back unchanged");

        QVariantMap tampered = sealed;
        QByteArray data = QByteArray::fromBase64(sealed.value("data").toString().toLatin1());
        data[0] = char(data[0] ^ 1);
        tampered["data"] = QString::fromLatin1(data.toBase64());
        check(!ConnectionTransfer::decryptPasswords(tampered, QStringLiteral("correct horse"), &out), "changed file refused");

        const QByteArray again = ConnectionTransfer::encode({jump, rdp}, passwords, QStringLiteral("correct horse"));
        check(QJsonDocument::fromJson(again).object().value("passwords").toObject().value("salt")
                  != QJsonDocument::fromJson(file).object().value("passwords").toObject().value("salt"),
              "fresh salt each time");
    }

    // Files from 0.1.7 (PBKDF2) still open; a file can't ask for absurd work.
    {
        const QByteArray old = ConnectionTransfer::encode({jump}, passwords, QStringLiteral("correct horse"), true);
        const QVariantMap sealed = QJsonDocument::fromJson(old).object().value("passwords").toObject().toVariantMap();
        check(sealed.value("kdf").toString() == "pbkdf2-sha256", "0.1.7 file written with PBKDF2");
        QHash<QString, QString> out;
        check(ConnectionTransfer::decryptPasswords(sealed, QStringLiteral("correct horse"), &out) && out == passwords,
              "0.1.7 file still opens");
        check(!ConnectionTransfer::decryptPasswords(sealed, QStringLiteral("wrong"), &out), "0.1.7 file, wrong password refused");

        QVariantMap greedy = QJsonDocument::fromJson(ConnectionTransfer::encode({jump}, passwords, QStringLiteral("correct horse")))
                                 .object().value("passwords").toObject().toVariantMap();
        greedy["memoryKiB"] = 64.0 * 1024 * 1024;   // 64 GiB
        QElapsedTimer t;
        t.start();
        check(!ConnectionTransfer::decryptPasswords(greedy, QStringLiteral("correct horse"), &out) && t.elapsed() < 100,
              "a file asking for 64 GiB is refused at once");
        greedy["memoryKiB"] = 65536.0;
        greedy["passes"] = 1000.0;
        check(!ConnectionTransfer::decryptPasswords(greedy, QStringLiteral("correct horse"), &out), "a file asking for 1000 passes is refused");
        greedy["kdf"] = "md5";
        check(!ConnectionTransfer::decryptPasswords(greedy, QStringLiteral("correct horse"), &out), "an unknown key derivation is refused");
    }

    // Suggested passwords and the strength hint.
    {
        ConnectionTransfer t(nullptr, nullptr);
        const QString a = t.suggestPassword(), b = t.suggestPassword();
        check(QRegularExpression("^[a-hj-km-np-z2-9]{4}(-[a-hj-km-np-z2-9]{4}){4}$").match(a).hasMatch(), "suggestion looks like xxxx-xxxx-xxxx-xxxx-xxxx");
        check(a != b, "a new suggestion every time");
        check(t.passwordStrength(a) == 3, "a suggestion is strong");
        check(t.passwordStrength("short pass") == 0, "under 12 characters: too short");
        check(t.passwordStrength("aaaaaaaaaaaaaaaa") == 1, "the same letter again: weak");
        check(t.passwordStrength("abcdefghijklmnop") == 1, "a run of letters: weak");
        check(t.passwordStrength("lighthouse ferry") == 2, "two lower-case words: fair");
        check(t.passwordStrength("harbour lighthouse") == 2, "two longer words: still fair");
        check(t.passwordStrength("Tr7#kq9!Lm2x") == 2, "12 random characters: fair");
        check(t.passwordStrength("correct horse battery staple") == 3, "four words: strong");
    }

    // Importing: duplicates, replace, keep both, jump host links, passwords.
    {
        qputenv("PHOSPHOR_TEST_KEYCHAIN_SERVICE", "app.phosphor.transfer-test");
        app.setOrganizationName(QStringLiteral("PhosphorTransferTest"));
        app.setApplicationName(QStringLiteral("PhosphorTransferTest"));
        QStandardPaths::setTestModeEnabled(true);
        QFile::remove(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/connections.json");

        ConnectionStore store;
        Credentials credentials;
        ConnectionTransfer transfer(&store, &credentials);
        // Already here: the same jump host (another id), and the same desktop.
        const QString ownJump = store.save({{"name", "My bastion"}, {"proto", "ssh"}, {"host", "bastion.example.com"}});
        const QString ownDesk = store.save({{"name", "Old desktop"}, {"proto", "rdp"}, {"host", "desktop.lab"}});
        const QVariantMap ssh{{"id", "s1"}, {"name", "Build"}, {"proto", "ssh"}, {"host", "build.lab"}, {"via", "j1"}, {"group", "Lab"}};
        const QVariantMap ssh2{{"id", "s2"}, {"name", "Build 2"}, {"proto", "ssh"}, {"host", "build2.lab"}, {"via", "j1"}};

        QTemporaryDir dir;
        const QString path = dir.filePath("Lab.phr");
        QFile f(path);
        if (!f.open(QIODevice::WriteOnly)) return 1;
        f.write(ConnectionTransfer::encode({jump, rdp, ssh, ssh2}, {{"s1", "build pw"}}, QStringLiteral("correct horse")));
        f.close();

        const QVariantMap read = transfer.readFile(QUrl::fromLocalFile(path));
        check(read.value("error").toString().isEmpty(), "file reads");
        check(read.value("hasPasswords").toBool(), "file says it has passwords");
        QHash<QString, QString> match;
        for (const QVariant &v : read.value("items").toList())
            match.insert(v.toMap().value("id").toString(), v.toMap().value("matchId").toString());
        check(match.value("j1") == ownJump, "jump host found as already here");
        check(match.value("r1") == ownDesk, "desktop found as already here");
        check(match.value("s1").isEmpty() && match.value("s2").isEmpty(), "new ones are new");
        check(!transfer.unlock(QStringLiteral("nope")), "wrong file password refused");
        check(transfer.unlock(QStringLiteral("correct horse")), "file password accepted");

        // Skip the jump host, replace the desktop, add one, skip the other.
        const QVariantMap r = transfer.importSelected({{"j1", "skip"}, {"r1", "replace"}, {"s1", "add"}, {"s2", "skip"}});
        check(r.value("connections").toInt() == 2, "two imported");
        check(r.value("groups").toInt() == 1, "one new group");
        check(r.value("passwords").toInt() == 1, "one password imported");
        check(store.count() == 3, "nothing doubled");
        const QVariantMap desk = store.get(ownDesk);
        check(desk.value("name").toString() == "Desktop", "desktop replaced in place");
        check(desk.value("via").toString() == ownJump, "its jump host points at the one already here");
        const QVariantMap build = store.get("s1");
        check(build.value("group").toString() == "Lab" && build.value("via").toString() == ownJump, "new one keeps group, linked");
        check(credentials.hasSavedPassword("s1") && credentials.password("s1") == "build pw", "password saved for it");
        credentials.removePassword("s1");

        // The same file again, "keep both": a copy with a new id.
        transfer.readFile(QUrl::fromLocalFile(path));
        const QVariantMap again = transfer.importSelected({{"s1", "add"}});
        check(again.value("connections").toInt() == 1 && store.count() == 4, "keep both adds a copy");
        check(again.value("passwords").toInt() == 0, "no passwords without the file password");

        // Not a connections file.
        QFile bad(dir.filePath("bad.phr"));
        if (!bad.open(QIODevice::WriteOnly)) return 1;
        bad.write("{\"hello\": 1}");
        bad.close();
        check(!transfer.readFile(QUrl::fromLocalFile(bad.fileName())).value("error").toString().isEmpty(), "other files refused");
        QFile::remove(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/connections.json");
    }

    printf("%s\n", failures ? "FAIL" : "PASS");
    return failures ? 1 : 0;
}
