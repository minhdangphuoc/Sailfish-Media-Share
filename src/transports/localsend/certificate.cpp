#include "certificate.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QLibrary>
#include <QSslCertificate>
#include <QSslKey>
#include <QUuid>

#include <fcntl.h>
#include <unistd.h>

namespace MediaShare {
namespace LocalSend {

namespace {

// Hand-written prototypes of the few libcrypto functions we call (opaque pointers), so no
// OpenSSL headers are needed. All of them exist unchanged in OpenSSL 1.1.x and 3.x.
struct Crypto {
    void *(*EVP_PKEY_new)();
    void (*EVP_PKEY_free)(void *);
    int (*EVP_PKEY_assign)(void *pkey, int type, void *key);
    void *(*EC_KEY_new_by_curve_name)(int nid);
    int (*EC_KEY_generate_key)(void *);
    void (*EC_KEY_free)(void *);
    void *(*X509_new)();
    void (*X509_free)(void *);
    int (*X509_set_version)(void *, long);
    void *(*X509_get_serialNumber)(void *);
    int (*ASN1_INTEGER_set)(void *, long);
    void *(*X509_getm_notBefore)(const void *);
    void *(*X509_getm_notAfter)(const void *);
    void *(*X509_gmtime_adj)(void *, long);
    void *(*X509_get_subject_name)(const void *);
    int (*X509_NAME_add_entry_by_txt)(void *, const char *, int, const unsigned char *, int, int, int);
    int (*X509_set_issuer_name)(void *, void *);
    int (*X509_set_pubkey)(void *, void *);
    int (*X509_sign)(void *, void *, const void *md);
    const void *(*EVP_sha256)();
    void *(*BIO_new)(const void *);
    const void *(*BIO_s_mem)();
    int (*BIO_free)(void *);
    long (*BIO_ctrl)(void *, int, long, void *);
    int (*PEM_write_bio_X509)(void *, void *);
    int (*PEM_write_bio_PrivateKey)(void *, void *, const void *, unsigned char *, int, void *, void *);
};

template <typename F> bool resolve(QLibrary &lib, const char *name, F *out)
{
    *out = reinterpret_cast<F>(lib.resolve(name));
    return *out != nullptr;
}

bool loadCrypto(Crypto *c)
{
    static QLibrary lib;
    if (!lib.isLoaded()) {
        for (const char *v : { "1.1", "3", "1.0.0", "" }) {
            lib.setFileNameAndVersion(QStringLiteral("crypto"), QString::fromLatin1(v));
            if (lib.load())
                break;
        }
    }
    if (!lib.isLoaded())
        return false;
    bool ok = true;
#define R(n) ok &= resolve(lib, #n, &c->n)
    R(EVP_PKEY_new); R(EVP_PKEY_free); R(EVP_PKEY_assign); R(EC_KEY_new_by_curve_name);
    R(EC_KEY_generate_key); R(EC_KEY_free); R(X509_new); R(X509_free); R(X509_set_version);
    R(X509_get_serialNumber); R(ASN1_INTEGER_set); R(X509_getm_notBefore); R(X509_getm_notAfter);
    R(X509_gmtime_adj); R(X509_get_subject_name); R(X509_NAME_add_entry_by_txt);
    R(X509_set_issuer_name); R(X509_set_pubkey); R(X509_sign); R(EVP_sha256); R(BIO_new);
    R(BIO_s_mem); R(BIO_free); R(BIO_ctrl); R(PEM_write_bio_X509); R(PEM_write_bio_PrivateKey);
#undef R
    return ok;
}

QByteArray drain(const Crypto &c, void *bio)
{
    char *p = nullptr;
    const long n = c.BIO_ctrl(bio, 3 /* BIO_CTRL_INFO */, 0, &p);
    return n > 0 && p ? QByteArray(p, int(n)) : QByteArray();
}

bool generate(QByteArray *certPem, QByteArray *keyPem, QString *error)
{
    Crypto c;
    if (!loadCrypto(&c)) {
        *error = QStringLiteral("libcrypto not available");
        return false;
    }
    constexpr int NID_prime256v1 = 415, EVP_PKEY_EC = 408, MBSTRING_UTF8 = 0x1000;
    void *pkey = c.EVP_PKEY_new();
    void *ec = c.EC_KEY_new_by_curve_name(NID_prime256v1);
    void *x = nullptr, *bio1 = nullptr, *bio2 = nullptr;
    bool ok = false;
    do {
        if (!pkey || !ec || c.EC_KEY_generate_key(ec) != 1)
            break;
        if (c.EVP_PKEY_assign(pkey, EVP_PKEY_EC, ec) != 1)
            break;
        ec = nullptr;                                   // owned by pkey now
        x = c.X509_new();
        if (!x || c.X509_set_version(x, 2) != 1)
            break;
        const QByteArray rnd = QUuid::createUuid().toRfc4122();
        quint32 serial = 0;
        // ASN1_INTEGER_set takes long, which is only 32 bits on the target device.
        for (int i = 0; i < 4; ++i)
            serial = (serial << 8) | quint8(rnd[i]);
        serial &= 0x7fffffffU;
        auto *sn = c.X509_get_serialNumber(x);
        auto *nb = c.X509_getm_notBefore(x);
        auto *na = c.X509_getm_notAfter(x);
        void *name = c.X509_get_subject_name(x);
        if (!sn || !nb || !na || !name)
            break;
        c.ASN1_INTEGER_set(sn, long(serial | 1));
        c.X509_gmtime_adj(nb, -86400L);
        c.X509_gmtime_adj(na, 10L * 365 * 86400);
        if (c.X509_NAME_add_entry_by_txt(name, "CN", MBSTRING_UTF8,
                                         reinterpret_cast<const unsigned char *>("MediaShare"),
                                         -1, -1, 0) != 1)
            break;
        if (c.X509_set_issuer_name(x, name) != 1 || c.X509_set_pubkey(x, pkey) != 1)
            break;
        if (c.X509_sign(x, pkey, c.EVP_sha256()) <= 0)
            break;
        bio1 = c.BIO_new(c.BIO_s_mem());
        bio2 = c.BIO_new(c.BIO_s_mem());
        if (!bio1 || !bio2 || c.PEM_write_bio_X509(bio1, x) != 1
            || c.PEM_write_bio_PrivateKey(bio2, pkey, nullptr, nullptr, 0, nullptr, nullptr) != 1)
            break;
        *certPem = drain(c, bio1);
        *keyPem = drain(c, bio2);
        ok = !certPem->isEmpty() && !keyPem->isEmpty();
    } while (false);
    if (bio1) c.BIO_free(bio1);
    if (bio2) c.BIO_free(bio2);
    if (x) c.X509_free(x);
    if (ec) c.EC_KEY_free(ec);
    if (pkey) c.EVP_PKEY_free(pkey);
    if (!ok)
        *error = QStringLiteral("certificate generation failed");
    return ok;
}

bool usable(const QByteArray &certPem, const QByteArray &keyPem)
{
    const QSslCertificate cert(certPem);
    const QSslKey key(keyPem, QSsl::Ec);
    return !cert.isNull() && !key.isNull()
        && cert.expiryDate() > QDateTime::currentDateTime().addDays(30)
        && cert.effectiveDate() < QDateTime::currentDateTime().addDays(1);
}

bool writePrivate(const QString &path, const QByteArray &data)
{
    QFile::remove(path);
    const QByteArray native = QFile::encodeName(path);
    const int fd = ::open(native.constData(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC | O_NOFOLLOW,
                          S_IRUSR | S_IWUSR);
    if (fd < 0)
        return false;
    QFile f;
    if (!f.open(fd, QIODevice::WriteOnly, QFileDevice::AutoCloseHandle)) {
        ::close(fd);
        return false;
    }
    return f.write(data) == data.size() && f.flush();
}

} // namespace

bool loadOrCreateIdentity(const QString &dir, QByteArray *certPem, QByteArray *keyPem,
                          QString *error)
{
    QString err;
    if (!QDir().mkpath(dir)) {
        if (error) *error = QStringLiteral("cannot create %1").arg(dir);
        return false;
    }
    QFile::setPermissions(dir, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    const QString certPath = dir + QStringLiteral("/cert.pem");
    const QString keyPath = dir + QStringLiteral("/key.pem");

    QFile cf(certPath), kf(keyPath);
    if (cf.open(QIODevice::ReadOnly) && kf.open(QIODevice::ReadOnly)) {
        const QByteArray c = cf.readAll(), k = kf.readAll();
        if (usable(c, k)) {
            kf.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
            *certPem = c;
            *keyPem = k;
            return true;
        }
    }
    cf.close();
    kf.close();
    if (!generate(certPem, keyPem, &err) || !usable(*certPem, *keyPem)) {
        if (error) *error = err.isEmpty() ? QStringLiteral("generated certificate unusable") : err;
        return false;
    }
    if (!writePrivate(keyPath, *keyPem) || !writePrivate(certPath, *certPem)) {
        if (error) *error = QStringLiteral("cannot write identity to %1").arg(dir);
        return false;
    }
    return true;
}

} // namespace LocalSend
} // namespace MediaShare
