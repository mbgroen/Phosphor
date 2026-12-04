#include "core/OpenSsl.h"

#include <QCoreApplication>
#include <QDir>

#include <openssl/provider.h>

// Load OpenSSL's providers once, for the whole run, before any session starts.
//
// libvncclient loads the "default" and "legacy" providers around each VNC
// password check (DES lives in "legacy") and unloads them again afterwards.
// If that is the first use of OpenSSL in the process, the unload leaves no
// provider at all, and every later SSH, RDP or VNC connection fails
// ("PRNG error"). Holding our own reference keeps both loaded.
//
// The downloads carry the legacy module next to the program, so point
// OpenSSL there when it's present (a development build uses the system's).
void loadOpenSslProviders()
{
    const QString appDir = QCoreApplication::applicationDirPath();
    for (const QString &rel : {QStringLiteral("../PlugIns/ossl-modules"), QStringLiteral("ossl-modules"),
                               QStringLiteral("../lib/ossl-modules")}) {
        const QString dir = QDir(appDir).absoluteFilePath(rel);
        if (QDir(dir).exists()) {
            OSSL_PROVIDER_set_default_search_path(nullptr, QDir::toNativeSeparators(QDir::cleanPath(dir)).toUtf8().constData());
            break;
        }
    }
    if (!OSSL_PROVIDER_load(nullptr, "default"))
        qWarning("OpenSSL: couldn't load the default provider");
    if (!OSSL_PROVIDER_load(nullptr, "legacy"))
        qWarning("OpenSSL: couldn't load the legacy provider; VNC password sign-in won't work");
}

