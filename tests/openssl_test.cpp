// Checks that OpenSSL keeps working after libvncclient's VNC password check.
//
//   phosphor-openssl-test            with Phosphor's startup setup (should pass)
//   phosphor-openssl-test --without  without it (shows the old failure)
//
// libvncclient loads and unloads OpenSSL's providers around its DES step.
// When that was the first use of OpenSSL, new threads afterwards got no
// random numbers, and SSH failed with "PRNG error". Prints "ok" on success.

#include "core/OpenSsl.h"

#include <QCoreApplication>
#include <openssl/provider.h>
#include <openssl/rand.h>
#include <cstdio>
#include <cstring>
#include <thread>

extern "C" void rfbClientEncryptBytes(unsigned char *bytes, char *passwd);

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    const bool without = app.arguments().contains(QStringLiteral("--without"));
    if (!without) loadOpenSslProviders();

    int failures = 0;
    if (!without && !OSSL_PROVIDER_available(nullptr, "legacy")) {
        fprintf(stderr, "FAIL the legacy provider (DES, for VNC passwords) didn't load\n");
        ++failures;
    }

    unsigned char challenge[16] = {};
    char password[] = "secret";
    rfbClientEncryptBytes(challenge, password); // the VNC password check
    static const unsigned char expected[16] = {0}; // DES output can't be all zeros
    if (memcmp(challenge, expected, 16) == 0) {
        fprintf(stderr, "FAIL the VNC password check didn't encrypt anything\n");
        ++failures;
    }

    int rand = 0, priv = 0;
    std::thread([&] {
        unsigned char b[16];
        rand = RAND_bytes(b, sizeof b);
        priv = RAND_priv_bytes(b, sizeof b);
    }).join();
    if (rand != 1 || priv != 1) {
        fprintf(stderr, "FAIL no random numbers in a new thread after the VNC password check\n");
        ++failures;
    }
    if (failures) return 1;
    printf("ok\n");
    return 0;
}
