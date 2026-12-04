#include "Credentials.h"

#include <QEventLoop>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>
#include <qt6keychain/keychain.h>

#ifdef Q_OS_MACOS
#include <Security/Security.h>
#endif

namespace {

// Tests use their own service, so they never touch real passwords. Looked
// up on each use (not at program start, before a test has set it).
QString service()
{
    return qEnvironmentVariableIsSet("PHOSPHOR_TEST_KEYCHAIN_SERVICE")
        ? qEnvironmentVariable("PHOSPHOR_TEST_KEYCHAIN_SERVICE")
        : QStringLiteral("app.phosphor.connection");
}
#ifdef Q_OS_MACOS
constexpr bool kShared = true;
#else
constexpr bool kShared = false;
#endif
const QString kSharedKey = QStringLiteral("passwords"); // never a connection id (those are UUIDs)
const QString kIndexKey = QStringLiteral("credentials/saved");

#ifdef Q_OS_MACOS
// The connections that have a Keychain item of their own (saved by older
// versions). Reads only the items' names, which the Keychain gives without
// asking.
QStringList legacyItems()
{
    QStringList ids;
    const QByteArray name = service().toUtf8();
    CFStringRef svc = CFStringCreateWithBytes(nullptr, reinterpret_cast<const UInt8 *>(name.constData()),
                                              name.size(), kCFStringEncodingUTF8, false);
    const void *keys[] = {kSecClass, kSecAttrService, kSecReturnAttributes, kSecMatchLimit};
    const void *values[] = {kSecClassGenericPassword, svc, kCFBooleanTrue, kSecMatchLimitAll};
    CFDictionaryRef query = CFDictionaryCreate(nullptr, keys, values, 4, &kCFTypeDictionaryKeyCallBacks,
                                               &kCFTypeDictionaryValueCallBacks);
    CFTypeRef result = nullptr;
    if (SecItemCopyMatching(query, &result) == errSecSuccess && result && CFGetTypeID(result) == CFArrayGetTypeID()) {
        const auto array = static_cast<CFArrayRef>(result);
        for (CFIndex i = 0; i < CFArrayGetCount(array); ++i) {
            const auto item = static_cast<CFDictionaryRef>(CFArrayGetValueAtIndex(array, i));
            const auto account = static_cast<CFStringRef>(CFDictionaryGetValue(item, kSecAttrAccount));
            if (!account || CFGetTypeID(account) != CFStringGetTypeID()) continue;
            char buf[256];
            if (CFStringGetCString(account, buf, sizeof buf, kCFStringEncodingUTF8)) {
                const QString id = QString::fromUtf8(buf);
                if (id != kSharedKey) ids << id;
            }
        }
    }
    if (result) CFRelease(result);
    CFRelease(query);
    CFRelease(svc);
    return ids;
}
#endif

// Runs a keychain job to the end.
void run(QKeychain::Job &job)
{
    job.setAutoDelete(false);
    QEventLoop loop;
    QObject::connect(&job, &QKeychain::Job::finished, &loop, &QEventLoop::quit);
    job.start();
    loop.exec();
}

QString readItem(const QString &key, QKeychain::Error *error = nullptr)
{
    QKeychain::ReadPasswordJob job(service());
    job.setKey(key);
    run(job);
    if (error) *error = job.error();
    return job.error() == QKeychain::NoError ? job.textData() : QString();
}

bool writeItem(const QString &key, const QString &value)
{
    QKeychain::WritePasswordJob job(service());
    job.setKey(key);
    job.setTextData(value);
    run(job);
    return job.error() == QKeychain::NoError;
}

void deleteItem(const QString &key)
{
    auto *job = new QKeychain::DeletePasswordJob(service());
    job->setAutoDelete(true);
    job->setKey(key);
    job->start();
}

} // namespace

Credentials::Credentials(QObject *parent)
    : QObject(parent)
{
#ifdef Q_OS_MACOS
    // First run of a version with the list: start it from the items that
    // older versions saved.
    QSettings settings;
    if (!settings.contains(kIndexKey)) settings.setValue(kIndexKey, legacyItems());
#endif
}

QStringList Credentials::savedIds() const
{
    return QSettings().value(kIndexKey).toStringList();
}

void Credentials::markSaved(const QString &connectionId, bool saved)
{
    QStringList ids = savedIds();
    if (saved == ids.contains(connectionId)) return;
    if (saved) ids << connectionId;
    else ids.removeAll(connectionId);
    QSettings().setValue(kIndexKey, ids);
    ++m_revision;
    emit changed();
}

bool Credentials::hasSavedPassword(const QString &connectionId) const
{
    if (connectionId.isEmpty()) return false;
    if (savedIds().contains(connectionId)) return true;
    // Windows and Linux don't ask before reading, so look for passwords
    // saved before the list existed.
    if (!kShared && !password(connectionId).isEmpty()) {
        const_cast<Credentials *>(this)->markSaved(connectionId, true);
        return true;
    }
    return false;
}

QString Credentials::storeName() const
{
#if defined(Q_OS_MACOS)
    return tr("Keychain");
#elif defined(Q_OS_WIN)
    return tr("Credential Manager");
#else
    return tr("keyring");
#endif
}

bool Credentials::loadShared() const
{
    if (m_loaded) return true;
    QKeychain::Error error = QKeychain::NoError;
    const QString json = readItem(kSharedKey, &error);
    if (error == QKeychain::EntryNotFound) {
        m_loaded = true; // nothing saved yet
        return true;
    }
    if (error != QKeychain::NoError) return false; // refused or failed: try again next time
    const QJsonObject o = QJsonDocument::fromJson(json.toUtf8()).object();
    for (auto it = o.begin(); it != o.end(); ++it) m_shared.insert(it.key(), it.value().toString());
    m_loaded = true;
    return true;
}

bool Credentials::saveShared() const
{
    QJsonObject o;
    for (auto it = m_shared.cbegin(); it != m_shared.cend(); ++it) o.insert(it.key(), it.value());
    return writeItem(kSharedKey, QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact)));
}

void Credentials::setPassword(const QString &connectionId, const QString &password)
{
    if (password.isEmpty()) {
        removePassword(connectionId);
        return;
    }
    // Without the shared item loaded, saving it would drop the other
    // passwords, so fall back to an item of its own.
    if (kShared && loadShared()) {
        m_shared.insert(connectionId, password);
        if (saveShared()) {
            deleteItem(connectionId); // an older copy, if any
            markSaved(connectionId, true);
            return;
        }
    }
    if (writeItem(connectionId, password)) markSaved(connectionId, true);
}

void Credentials::removePassword(const QString &connectionId)
{
    if (kShared && loadShared() && m_shared.remove(connectionId)) saveShared();
    deleteItem(connectionId);
    markSaved(connectionId, false);
}

QString Credentials::password(const QString &connectionId) const
{
    if (!kShared) return readItem(connectionId);
    const bool shared = loadShared();
    if (shared && m_shared.contains(connectionId)) return m_shared.value(connectionId);
    // Saved by an older version: move it into the shared item.
    const QString pw = readItem(connectionId);
    if (shared && !pw.isEmpty()) {
        m_shared.insert(connectionId, pw);
        if (saveShared()) deleteItem(connectionId);
    }
    return pw;
}

bool Credentials::hasPassword(const QString &connectionId) const
{
    return !password(connectionId).isEmpty();
}
