#include "ConnectionTransfer.h"

#include "ConnectionStore.h"
#include "Credentials.h"

#include <QCoreApplication>
#include <algorithm>
#include <cmath>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QSet>
#include <QUuid>

#include <openssl/evp.h>
#include <openssl/rand.h>
#include <sodium.h>

namespace {

constexpr auto kFormat = "phosphor-connections";
constexpr int kVersion = 1;
// The file password becomes the AES key with Argon2id (RFC 9106): 3 passes
// over 64 MiB. Memory-hard, so guessing it on graphics cards is slow and
// costly. About a quarter of a second, once per export or import.
constexpr unsigned long long kArgonOps = 3;
constexpr size_t kArgonMem = size_t(64) << 20;
// Limits for what a file may ask for, so a crafted file can't stall the app.
constexpr unsigned long long kArgonMaxOps = 20;
constexpr size_t kArgonMaxMem = size_t(1) << 30;
// Files from Phosphor 0.1.7 used PBKDF2-HMAC-SHA256; they still open.
constexpr int kPbkdf2Iterations = 600000;
constexpr int kSaltSize = 16;
constexpr int kIvSize = 12;
constexpr int kTagSize = 16;

bool sodiumReady()
{
    static const bool ok = sodium_init() >= 0;
    return ok;
}

bool pbkdf2Key(const QString &passphrase, const QByteArray &salt, int iterations, unsigned char key[32])
{
    QByteArray pass = passphrase.toUtf8();
    const bool ok = PKCS5_PBKDF2_HMAC(pass.constData(), int(pass.size()),
                                      reinterpret_cast<const unsigned char *>(salt.constData()), int(salt.size()),
                                      iterations, EVP_sha256(), 32, key)
        == 1;
    OPENSSL_cleanse(pass.data(), size_t(pass.size()));
    return ok;
}

bool argon2idKey(const QString &passphrase, const QByteArray &salt, unsigned long long ops, size_t mem,
                 unsigned char key[32])
{
    if (!sodiumReady() || salt.size() != crypto_pwhash_SALTBYTES || ops < crypto_pwhash_OPSLIMIT_MIN
        || mem < crypto_pwhash_MEMLIMIT_MIN)
        return false;
    QByteArray pass = passphrase.toUtf8();
    const bool ok = crypto_pwhash(key, 32, pass.constData(), size_t(pass.size()),
                                  reinterpret_cast<const unsigned char *>(salt.constData()), ops, mem,
                                  crypto_pwhash_ALG_ARGON2ID13)
        == 0;
    sodium_memzero(pass.data(), size_t(pass.size()));
    return ok;
}

QVariantMap seal(const QByteArray &plain, const QString &passphrase, bool pbkdf2)
{
    QByteArray salt(kSaltSize, Qt::Uninitialized), iv(kIvSize, Qt::Uninitialized);
    if (RAND_bytes(reinterpret_cast<unsigned char *>(salt.data()), kSaltSize) != 1
        || RAND_bytes(reinterpret_cast<unsigned char *>(iv.data()), kIvSize) != 1)
        return {};
    unsigned char key[32];
    if (pbkdf2 ? !pbkdf2Key(passphrase, salt, kPbkdf2Iterations, key)
               : !argon2idKey(passphrase, salt, kArgonOps, kArgonMem, key))
        return {};

    QByteArray out(plain.size() + 16, Qt::Uninitialized), tag(kTagSize, Qt::Uninitialized);
    int len = 0, total = 0;
    EVP_CIPHER_CTX *ctx = EVP_CIPHER_CTX_new();
    bool ok = ctx && EVP_EncryptInit_ex(ctx, EVP_aes_256_gcm(), nullptr, nullptr, nullptr) == 1
              && EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_SET_IVLEN, kIvSize, nullptr) == 1
              && EVP_EncryptInit_ex(ctx, nullptr, nullptr, key, reinterpret_cast<const unsigned char *>(iv.constData())) == 1
              && EVP_EncryptUpdate(ctx, reinterpret_cast<unsigned char *>(out.data()), &len,
                                   reinterpret_cast<const unsigned char *>(plain.constData()), int(plain.size()))
                     == 1;
    total = len;
    ok = ok && EVP_EncryptFinal_ex(ctx, reinterpret_cast<unsigned char *>(out.data()) + total, &len) == 1;
    total += len;
    ok = ok && EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_GET_TAG, kTagSize, tag.data()) == 1;
    EVP_CIPHER_CTX_free(ctx);
    OPENSSL_cleanse(key, sizeof key);
    if (!ok) return {};
    out.truncate(total);
    QVariantMap sealed{
        {"cipher", "aes-256-gcm"},
        {"salt", QString::fromLatin1(salt.toBase64())},
        {"iv", QString::fromLatin1(iv.toBase64())},
        {"tag", QString::fromLatin1(tag.toBase64())},
        {"data", QString::fromLatin1(out.toBase64())},
    };
    if (pbkdf2) {
        sealed["kdf"] = "pbkdf2-sha256";
        sealed["iterations"] = kPbkdf2Iterations;
    } else {
        sealed["kdf"] = "argon2id";
        sealed["passes"] = double(kArgonOps);
        sealed["memoryKiB"] = double(kArgonMem >> 10);
    }
    return sealed;
}

// What a connection looks like in the file: nothing that only makes sense on
// this computer, and no user name in a path.
QVariantMap forFile(QVariantMap c)
{
    c.remove("lastConnected");
    c.remove("password");
    QVariantMap rdp = c.value("rdp").toMap();
    if (rdp.contains("sharedFolder")) {
        rdp["sharedFolder"] = QString();
        c["rdp"] = rdp;
    }
    QVariantMap ssh = c.value("ssh").toMap();
    const QString key = ssh.value("identityFile").toString();
    const QString home = QDir::homePath() + QLatin1Char('/');
    if (key.startsWith(home)) {
        ssh["identityFile"] = QStringLiteral("~/") + key.mid(home.size());
        c["ssh"] = ssh;
    }
    return c;
}

QString safeFileName(QString name)
{
    static const QString bad = QStringLiteral("/\\:*?\"<>|");
    for (QChar &ch : name)
        if (bad.contains(ch)) ch = QLatin1Char('-');
    return name.trimmed();
}

} // namespace

ConnectionTransfer::ConnectionTransfer(ConnectionStore *store, Credentials *credentials, QObject *parent)
    : QObject(parent)
    , m_store(store)
    , m_credentials(credentials)
{
}

QStringList ConnectionTransfer::withJumpHosts(const QStringList &ids) const
{
    QStringList out;
    QStringList queue = ids;
    while (!queue.isEmpty()) {
        const QString id = queue.takeFirst();
        if (out.contains(id)) continue;
        const QVariantMap c = m_store->get(id);
        if (c.isEmpty()) continue;
        out << id;
        const QString via = c.value("via").toString();
        if (!via.isEmpty()) queue << via;
    }
    return out;
}

int ConnectionTransfer::savedPasswordCount(const QStringList &ids) const
{
    int n = 0;
    for (const QString &id : withJumpHosts(ids))
        if (m_credentials->hasSavedPassword(id)) ++n;
    return n;
}

QString ConnectionTransfer::suggestedName(const QStringList &ids) const
{
    QSet<QString> groups;
    for (const QString &id : ids) groups.insert(m_store->get(id).value("group").toString().trimmed());
    if (ids.size() == 1) return safeFileName(m_store->get(ids.first()).value("name").toString()) + QStringLiteral(".phr");
    if (groups.size() == 1 && !groups.begin()->isEmpty()) return safeFileName(*groups.begin()) + QStringLiteral(".phr");
    return tr("Phosphor connections") + QStringLiteral(".phr");
}

QByteArray ConnectionTransfer::encode(const QList<QVariantMap> &connections, const QHash<QString, QString> &passwords,
                                      const QString &passphrase, bool pbkdf2)
{
    QJsonArray arr;
    for (const QVariantMap &c : connections) arr.append(QJsonObject::fromVariantMap(forFile(c)));
    QJsonObject root{
        {"format", kFormat},
        {"version", kVersion},
        {"app", QStringLiteral("Phosphor %1").arg(QCoreApplication::applicationVersion())},
        {"exported", QDateTime::currentDateTimeUtc().toString(Qt::ISODate)},
        {"connections", arr},
    };
    if (!passphrase.isEmpty() && !passwords.isEmpty()) {
        QJsonObject plain;
        for (auto it = passwords.cbegin(); it != passwords.cend(); ++it) plain.insert(it.key(), it.value());
        const QVariantMap sealed = seal(QJsonDocument(plain).toJson(QJsonDocument::Compact), passphrase, pbkdf2);
        if (sealed.isEmpty()) return {};
        root.insert("passwords", QJsonObject::fromVariantMap(sealed));
    }
    return QJsonDocument(root).toJson();
}

QString ConnectionTransfer::exportFile(const QStringList &ids, const QUrl &file, const QString &passphrase)
{
    const QStringList all = withJumpHosts(ids);
    if (all.isEmpty()) return tr("Choose at least one connection.");
    QList<QVariantMap> connections;
    QHash<QString, QString> passwords;
    for (const QString &id : all) {
        connections << m_store->get(id);
        if (!passphrase.isEmpty() && m_credentials->hasSavedPassword(id)) {
            const QString pw = m_credentials->password(id);
            if (!pw.isEmpty()) passwords.insert(id, pw);
        }
    }
    const QByteArray data = encode(connections, passwords, passphrase);
    if (data.isEmpty()) return tr("The passwords couldn't be encrypted.");
    QSaveFile f(file.toLocalFile());
    if (!f.open(QIODevice::WriteOnly) || f.write(data) != data.size() || !f.commit())
        return tr("Couldn't save %1: %2").arg(QFileInfo(file.toLocalFile()).fileName(), f.errorString());
    return {};
}

bool ConnectionTransfer::decryptPasswords(const QVariantMap &sealed, const QString &passphrase,
                                          QHash<QString, QString> *passwords)
{
    if (sealed.value("cipher").toString() != QLatin1String("aes-256-gcm")) return false;
    const QString kdf = sealed.value("kdf").toString();
    const QByteArray salt = QByteArray::fromBase64(sealed.value("salt").toString().toLatin1());
    const QByteArray iv = QByteArray::fromBase64(sealed.value("iv").toString().toLatin1());
    QByteArray tag = QByteArray::fromBase64(sealed.value("tag").toString().toLatin1());
    const QByteArray data = QByteArray::fromBase64(sealed.value("data").toString().toLatin1());
    if (salt.isEmpty() || iv.size() != kIvSize || tag.size() != kTagSize) return false;
    unsigned char key[32];
    if (kdf == QLatin1String("argon2id")) {
        const double ops = sealed.value("passes").toDouble(), kib = sealed.value("memoryKiB").toDouble();
        if (ops < 1 || ops > kArgonMaxOps || kib < 8 || kib * 1024 > double(kArgonMaxMem)) return false;
        if (!argon2idKey(passphrase, salt, (unsigned long long)ops, size_t(kib) << 10, key)) return false;
    } else if (kdf == QLatin1String("pbkdf2-sha256")) {
        const int iterations = sealed.value("iterations").toInt();
        if (iterations < 1000 || iterations > 10000000) return false;
        if (!pbkdf2Key(passphrase, salt, iterations, key)) return false;
    } else {
        return false;
    }

    QByteArray plain(data.size() + 16, Qt::Uninitialized);
    int len = 0, total = 0;
    EVP_CIPHER_CTX *ctx = EVP_CIPHER_CTX_new();
    bool ok = ctx && EVP_DecryptInit_ex(ctx, EVP_aes_256_gcm(), nullptr, nullptr, nullptr) == 1
              && EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_SET_IVLEN, kIvSize, nullptr) == 1
              && EVP_DecryptInit_ex(ctx, nullptr, nullptr, key, reinterpret_cast<const unsigned char *>(iv.constData())) == 1
              && EVP_DecryptUpdate(ctx, reinterpret_cast<unsigned char *>(plain.data()), &len,
                                   reinterpret_cast<const unsigned char *>(data.constData()), int(data.size()))
                     == 1;
    total = len;
    ok = ok && EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_SET_TAG, kTagSize, tag.data()) == 1;
    // Fails when the password is wrong (or the file was changed).
    ok = ok && EVP_DecryptFinal_ex(ctx, reinterpret_cast<unsigned char *>(plain.data()) + total, &len) == 1;
    total += len;
    EVP_CIPHER_CTX_free(ctx);
    OPENSSL_cleanse(key, sizeof key);
    if (!ok) return false;
    plain.truncate(total);
    const QJsonObject obj = QJsonDocument::fromJson(plain).object();
    passwords->clear();
    for (auto it = obj.begin(); it != obj.end(); ++it) passwords->insert(it.key(), it.value().toString());
    OPENSSL_cleanse(plain.data(), size_t(plain.size()));
    return true;
}

QVariantMap ConnectionTransfer::readFile(const QUrl &file)
{
    clear();
    const QString path = file.isLocalFile() ? file.toLocalFile() : file.toString();
    const QString fileName = QFileInfo(path).fileName();
    auto fail = [&](const QString &why) { return QVariantMap{{"error", why}, {"fileName", fileName}}; };

    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return fail(tr("Couldn't open %1: %2").arg(fileName, f.errorString()));
    if (f.size() > 16 * 1024 * 1024) return fail(tr("%1 is too large to be a Phosphor connections file.").arg(fileName));
    QJsonParseError parseError;
    const QJsonObject root = QJsonDocument::fromJson(f.readAll(), &parseError).object();
    if (parseError.error != QJsonParseError::NoError || root.value("format").toString() != QLatin1String(kFormat))
        return fail(tr("%1 isn't a Phosphor connections file.").arg(fileName));
    if (root.value("version").toInt() > kVersion)
        return fail(tr("%1 was made by a newer version of Phosphor. Update Phosphor to import it.").arg(fileName));

    QHash<QString, QString> names;
    for (const QJsonValue &v : root.value("connections").toArray()) {
        QVariantMap c = v.toObject().toVariantMap();
        if (c.value("id").toString().isEmpty()) c["id"] = QUuid::createUuid().toString(QUuid::WithoutBraces);
        if (c.value("host").toString().isEmpty() && c.value("name").toString().isEmpty()) continue;
        names.insert(c.value("id").toString(), c.value("name").toString());
        m_read << c;
    }
    if (m_read.isEmpty()) return fail(tr("%1 has no connections in it.").arg(fileName));
    m_sealed = root.value("passwords").toObject().toVariantMap();

    QVariantList items;
    for (const QVariantMap &c : std::as_const(m_read)) {
        const QString id = c.value("id").toString();
        // The same connection imported before keeps its id; otherwise look
        // for one to the same place.
        QString match = m_store->get(id).isEmpty() ? m_store->findMatching(c) : id;
        const QVariantMap existing = m_store->get(match);
        const QString via = c.value("via").toString();
        items.append(QVariantMap{
            {"id", id},
            {"name", c.value("name")},
            {"proto", c.value("proto")},
            {"host", c.value("host")},
            {"port", c.value("port")},
            {"username", c.value("username")},
            {"group", c.value("group").toString().trimmed()},
            {"os", c.value("os")},
            {"via", via},
            {"viaName", via.isEmpty() ? QString() : names.value(via, m_store->get(via).value("name").toString())},
            {"matchId", match},
            {"matchName", existing.value("name")},
        });
    }
    return {{"error", QString()}, {"fileName", fileName}, {"hasPasswords", !m_sealed.isEmpty()}, {"items", items}};
}

bool ConnectionTransfer::unlock(const QString &passphrase)
{
    if (m_sealed.isEmpty()) return false;
    return decryptPasswords(m_sealed, passphrase, &m_passwords);
}

QVariantMap ConnectionTransfer::importSelected(const QVariantMap &choices)
{
    QSet<QString> groupsBefore;
    for (const QVariant &g : m_store->groups()) groupsBefore.insert(g.toMap().value("name").toString());

    // Where each connection in the file ends up here, for jump host links.
    QHash<QString, QString> idFor;
    QList<QPair<QString, QVariantMap>> toSave; // (id in the file, connection)
    for (const QVariantMap &c : std::as_const(m_read)) {
        const QString fileId = c.value("id").toString();
        const QString choice = choices.value(fileId).toString();
        const QString match = m_store->get(fileId).isEmpty() ? m_store->findMatching(c) : fileId;
        if (choice == QLatin1String("replace") && !match.isEmpty()) {
            idFor.insert(fileId, match);
            toSave.append({fileId, c});
        } else if (choice == QLatin1String("add")) {
            // Keep the file's id while it's free, so importing the same file
            // again finds these.
            idFor.insert(fileId, m_store->get(fileId).isEmpty() ? fileId : QUuid::createUuid().toString(QUuid::WithoutBraces));
            toSave.append({fileId, c});
        } else if (!match.isEmpty()) {
            idFor.insert(fileId, match); // skipped, but a link to it still works
        }
    }

    int imported = 0, passwords = 0;
    QSet<QString> groupsAfter;
    for (auto &[fileId, c] : toSave) {
        const QString id = idFor.value(fileId);
        c["id"] = id;
        c.remove("lastConnected");
        const QString via = c.value("via").toString();
        if (!via.isEmpty()) {
            if (idFor.contains(via)) c["via"] = idFor.value(via);
            else if (m_store->get(via).isEmpty()) c.remove("via");
        }
        m_store->save(c);
        ++imported;
        const QString group = c.value("group").toString().trimmed();
        if (!group.isEmpty() && !groupsBefore.contains(group)) groupsAfter.insert(group);
        const QString pw = m_passwords.value(fileId);
        if (!pw.isEmpty()) {
            m_credentials->setPassword(id, pw);
            ++passwords;
        }
    }
    clear();
    return {{"connections", imported}, {"groups", int(groupsAfter.size())}, {"passwords", passwords}};
}

QString ConnectionTransfer::suggestPassword() const
{
    // Five groups of four from letters and digits that can't be mistaken for
    // each other (no 0/O, 1/l/I): about 99 bits, easy to read out or type.
    static const char alphabet[] = "abcdefghjkmnpqrstuvwxyz23456789";
    constexpr uint32_t n = sizeof alphabet - 1;
    if (!sodiumReady()) return {};
    QString out;
    for (int i = 0; i < 20; ++i) {
        if (i && i % 4 == 0) out += QLatin1Char('-');
        out += QLatin1Char(alphabet[randombytes_uniform(n)]);
    }
    return out;
}

int ConnectionTransfer::passwordStrength(const QString &password) const
{
    if (password.size() < kMinPasswordLength) return 0;
    // A rough estimate: the size of the character set used, to the power of
    // the length, with repeats and runs ("aaaa", "1234", "abcd") counted once.
    bool lower = false, upper = false, digit = false, space = false, other = false;
    for (const QChar ch : password) {
        if (ch.isLower()) lower = true;
        else if (ch.isUpper()) upper = true;
        else if (ch.isDigit()) digit = true;
        else if (ch.isSpace()) space = true;   // between words: adds little
        else other = true;
    }
    const int pool = (lower ? 26 : 0) + (upper ? 26 : 0) + (digit ? 10 : 0) + (space ? 1 : 0) + (other ? 33 : 0);
    int effective = 0;
    for (int i = 0; i < password.size(); ++i) {
        const int step = i ? password.at(i).unicode() - password.at(i - 1).unicode() : 99;
        if (step == 0 || step == 1 || step == -1) continue;
        ++effective;
    }
    const double bits = effective * std::log2(double(std::max(pool, 2)));
    return bits < 50 ? 1 : bits < 90 ? 2 : 3;
}

void ConnectionTransfer::clear()
{
    m_read.clear();
    m_sealed.clear();
    for (QString &pw : m_passwords) pw.fill(QLatin1Char(' '));
    m_passwords.clear();
}
