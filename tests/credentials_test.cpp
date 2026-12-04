// Checks password storage against the real credential store, under a test
// service name ("app.phosphor.test"), so real passwords are never touched.
// On macOS: passwords end up in one shared item, a password saved by an
// older version (an item of its own) moves into it, and the list of saved
// passwords is right. Cleans up after itself. Prints "ok" on success.

#include "core/Credentials.h"

#include <QCoreApplication>
#include <QEventLoop>
#include <QSettings>
#include <qt6keychain/keychain.h>
#include <cstdio>

namespace {
const QString kService = QStringLiteral("app.phosphor.test");
int failures = 0;
void check(bool ok, const char *what)
{
    if (!ok) { fprintf(stderr, "FAIL %s\n", what); ++failures; }
}
template <typename Job> Job &run(Job &job)
{
    job.setAutoDelete(false);
    QEventLoop loop;
    QObject::connect(&job, &QKeychain::Job::finished, &loop, &QEventLoop::quit);
    job.start();
    loop.exec();
    return job;
}
QKeychain::Error itemError(const QString &key)
{
    QKeychain::ReadPasswordJob job(kService);
    job.setKey(key);
    return run(job).error();
}
void writeItem(const QString &key, const QString &value)
{
    QKeychain::WritePasswordJob job(kService);
    job.setKey(key);
    job.setTextData(value);
    run(job);
}
void deleteItem(const QString &key)
{
    QKeychain::DeletePasswordJob job(kService);
    job.setKey(key);
    run(job);
}
} // namespace

int main(int argc, char **argv)
{
    qputenv("PHOSPHOR_TEST_KEYCHAIN_SERVICE", kService.toUtf8());
    QCoreApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("Phosphor"));
    app.setApplicationName(QStringLiteral("phosphor-credentials-test"));
    QSettings().clear();
    for (const char *k : {"passwords", "old-conn", "conn-a", "conn-b"}) deleteItem(QString::fromLatin1(k));

    // A password saved the old way, before this version.
    writeItem(QStringLiteral("old-conn"), QStringLiteral("old secret"));
    {
        Credentials c;
#ifdef Q_OS_MACOS
        check(c.hasSavedPassword(QStringLiteral("old-conn")), "an older password is listed as saved, without reading it");
#endif
        check(!c.hasSavedPassword(QStringLiteral("conn-a")), "nothing saved for a new connection");
        c.setPassword(QStringLiteral("conn-a"), QStringLiteral("secret a"));
        c.setPassword(QStringLiteral("conn-b"), QStringLiteral("secret b"));
        check(c.hasSavedPassword(QStringLiteral("conn-a")) && c.hasSavedPassword(QStringLiteral("conn-b")), "saved ones are listed");
        check(c.password(QStringLiteral("old-conn")) == QLatin1String("old secret"), "older password still readable");
    }
    {
        Credentials c; // a fresh start reads everything back
        check(c.password(QStringLiteral("conn-a")) == QLatin1String("secret a"), "password a after restart");
        check(c.password(QStringLiteral("conn-b")) == QLatin1String("secret b"), "password b after restart");
        check(c.password(QStringLiteral("old-conn")) == QLatin1String("old secret"), "older password after restart");
        c.removePassword(QStringLiteral("conn-a"));
        check(!c.hasSavedPassword(QStringLiteral("conn-a")) && c.password(QStringLiteral("conn-a")).isEmpty(), "removed");
        check(c.password(QStringLiteral("conn-b")) == QLatin1String("secret b"), "the other password survives a removal");
    }
#ifdef Q_OS_MACOS
    check(itemError(QStringLiteral("old-conn")) == QKeychain::EntryNotFound, "older item moved into the shared one");
    check(itemError(QStringLiteral("conn-b")) == QKeychain::EntryNotFound, "no item of its own on macOS");
    check(itemError(QStringLiteral("passwords")) == QKeychain::NoError, "one shared item");
#endif
    for (const char *k : {"passwords", "old-conn", "conn-a", "conn-b"}) deleteItem(QString::fromLatin1(k));
    QSettings().clear();
    if (failures) return 1;
    printf("ok\n");
    return 0;
}
