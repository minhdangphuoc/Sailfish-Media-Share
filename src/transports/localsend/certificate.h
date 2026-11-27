#pragma once

#include <QByteArray>
#include <QString>

namespace MediaShare {
namespace LocalSend {

// Loads "<dir>/cert.pem" and "<dir>/key.pem", or generates a self-signed P-256 certificate
// (valid 10 years) with OpenSSL and stores it; the key file is mode 0600. A key or certificate
// that is missing, unreadable, mismatched or about to expire is regenerated.
// libcrypto is resolved at run time (the SDK target has no OpenSSL headers).
bool loadOrCreateIdentity(const QString &dir, QByteArray *certPem, QByteArray *keyPem,
                          QString *error = nullptr);

} // namespace LocalSend
} // namespace MediaShare
