#pragma once

// Loads OpenSSL's "default" and "legacy" providers for the whole run.
// Call once at startup, after the QCoreApplication exists and before any
// session starts (see OpenSsl.cpp for why).
void loadOpenSslProviders();
