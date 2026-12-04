#include "core/SshKeys.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QUrl>
#include <QtEndian>

#include <algorithm>

namespace {

constexpr qint64 kMaxKeySize = 64 * 1024;

QString tildePath(const QString &absolute)
{
    const QString home = QDir::homePath();
    if (absolute.startsWith(home + QLatin1Char('/')))
        return QStringLiteral("~") + absolute.mid(home.size());
    return QDir::toNativeSeparators(absolute);
}

QString expand(const QString &path)
{
    if (path == QLatin1String("~")) return QDir::homePath();
    if (path.startsWith(QLatin1String("~/"))) return QDir::homePath() + path.mid(1);
    return path;
}

// "ssh-ed25519" -> "Ed25519"
QString typeName(const QByteArray &algorithm)
{
    if (algorithm == "ssh-ed25519") return QStringLiteral("Ed25519");
    if (algorithm == "ssh-rsa") return QStringLiteral("RSA");
    if (algorithm.startsWith("ecdsa-sha2-")) return QStringLiteral("ECDSA");
    if (algorithm == "ssh-dss") return QStringLiteral("DSA");
    if (algorithm.startsWith("sk-")) return QStringLiteral("Security key");
    return QString::fromLatin1(algorithm);
}

// Reads one SSH string (uint32 length + bytes) from an OpenSSH key blob.
bool readString(const QByteArray &b, int &pos, QByteArray *out)
{
    if (pos + 4 > b.size()) return false;
    const quint32 n = qFromBigEndian<quint32>(b.constData() + pos);
    pos += 4;
    if (n > quint32(b.size() - pos)) return false;
    if (out) *out = b.mid(pos, int(n));
    pos += int(n);
    return true;
}

} // namespace

SshKeys::SshKeys(QObject *parent) : QObject(parent) {}

QVariantMap SshKeys::describe(const QString &absolutePath)
{
    QVariantMap r;
    QFile f(absolutePath);
    if (f.size() > kMaxKeySize || !f.open(QIODevice::ReadOnly)) return r;
    const QByteArray text = f.readAll();
    const QByteArray first = text.left(text.indexOf('\n')).trimmed();

    // A public key: "ssh-ed25519 AAAA... comment"
    const QList<QByteArray> words = first.split(' ');
    if (words.size() >= 2 && (words[0].startsWith("ssh-") || words[0].startsWith("ecdsa-") || words[0].startsWith("sk-"))
        && words[1].startsWith("AAAA")) {
        r[QStringLiteral("kind")] = QStringLiteral("public");
        r[QStringLiteral("type")] = typeName(words[0]);
        r[QStringLiteral("comment")] = QString::fromUtf8(words.mid(2).join(' '));
        return r;
    }
    if (first.startsWith("PuTTY-User-Key-File-")) {
        r[QStringLiteral("kind")] = QStringLiteral("putty");
        return r;
    }
    if (!first.startsWith("-----BEGIN ") || !first.contains("PRIVATE KEY-----")) return r;

    r[QStringLiteral("kind")] = QStringLiteral("private");
    bool encrypted = first.contains("ENCRYPTED") || text.contains("Proc-Type: 4,ENCRYPTED");
    QString type;
    if (first.contains("RSA")) type = QStringLiteral("RSA");
    else if (first.contains(" EC ")) type = QStringLiteral("ECDSA");
    else if (first.contains("DSA")) type = QStringLiteral("DSA");
    if (first.contains("OPENSSH")) {
        // openssh-key-v1: cipher, kdf, kdf options, key count, then the public
        // key (readable even when the private part is encrypted).
        QByteArray body;
        for (const QByteArray &line : text.split('\n'))
            if (!line.startsWith("-----")) body += line.trimmed();
        const QByteArray b = QByteArray::fromBase64(body);
        static const QByteArray magic("openssh-key-v1\0", 15);
        if (b.startsWith(magic)) {
            int pos = magic.size();
            QByteArray cipher, pub, algorithm;
            if (readString(b, pos, &cipher) && readString(b, pos, nullptr) && readString(b, pos, nullptr)
                && pos + 4 <= b.size()) {
                pos += 4; // number of keys
                encrypted = cipher != "none";
                int p = 0;
                if (readString(b, pos, &pub) && readString(pub, p, &algorithm)) type = typeName(algorithm);
            }
        }
    }
    r[QStringLiteral("type")] = type;
    r[QStringLiteral("encrypted")] = encrypted;
    return r;
}

QVariantMap SshKeys::inspect(const QString &file) const
{
    QVariantMap r;
    QString path = file.startsWith(QLatin1String("file:")) ? QUrl(file).toLocalFile() : expand(file.trimmed());
    QFileInfo info(path);
    if (!info.isFile()) {
        r[QStringLiteral("error")] = tr("There's no file at %1.").arg(tildePath(path));
        return r;
    }
    QVariantMap d = describe(info.absoluteFilePath());
    const QString kind = d.value(QStringLiteral("kind")).toString();

    if (kind == QLatin1String("public")) {
        // The public half: use the private key next to it.
        const QString priv = info.absoluteFilePath().chopped(info.suffix() == QLatin1String("pub") ? 4 : 0);
        const QVariantMap pd = priv != info.absoluteFilePath() ? describe(priv) : QVariantMap();
        if (pd.value(QStringLiteral("kind")).toString() != QLatin1String("private")) {
            r[QStringLiteral("error")] = tr("%1 is the public half of a key, the part you put on the server. "
                                            "Choose the private key, the file without .pub.").arg(info.fileName());
            return r;
        }
        const QString comment = d.value(QStringLiteral("comment")).toString();
        d = pd;
        d[QStringLiteral("comment")] = comment;
        info = QFileInfo(priv);
    } else if (kind == QLatin1String("putty")) {
        r[QStringLiteral("error")] = tr("%1 is a PuTTY key. Convert it first: in PuTTYgen, load it and choose "
                                        "Conversions → Export OpenSSH key.").arg(info.fileName());
        return r;
    } else if (kind != QLatin1String("private")) {
        r[QStringLiteral("error")] = tr("%1 isn't an SSH private key.").arg(info.fileName());
        return r;
    } else if (QFileInfo(info.absoluteFilePath() + QStringLiteral(".pub")).isFile()) {
        const QVariantMap pub = describe(info.absoluteFilePath() + QStringLiteral(".pub"));
        d[QStringLiteral("comment")] = pub.value(QStringLiteral("comment"));
        if (d.value(QStringLiteral("type")).toString().isEmpty()) d[QStringLiteral("type")] = pub.value(QStringLiteral("type"));
    }
    d.remove(QStringLiteral("kind"));
    d[QStringLiteral("ok")] = true;
    d[QStringLiteral("path")] = tildePath(info.absoluteFilePath());
    d[QStringLiteral("name")] = info.fileName();
    return d;
}

QVariantList SshKeys::list() const
{
    const QDir dir(QDir::homePath() + QStringLiteral("/.ssh"));
    QVariantList keys;
    const QStringList preferred{QStringLiteral("id_ed25519"), QStringLiteral("id_ecdsa"), QStringLiteral("id_rsa")};
    QStringList names = dir.entryList(QDir::Files | QDir::Readable, QDir::Name);
    std::stable_sort(names.begin(), names.end(), [&](const QString &a, const QString &b) {
        const int ia = preferred.indexOf(a), ib = preferred.indexOf(b);
        return (ia < 0 ? 99 : ia) < (ib < 0 ? 99 : ib);
    });
    for (const QString &name : names) {
        if (name.endsWith(QLatin1String(".pub"))) continue;
        const QString path = dir.absoluteFilePath(name);
        if (QFileInfo(path).size() > kMaxKeySize) continue;
        if (describe(path).value(QStringLiteral("kind")).toString() != QLatin1String("private")) continue;
        keys << inspect(path);
    }
    return keys;
}
