#include "ukey2.h"
#include "pb.h"

#include <openssl/bn.h>
#include <openssl/crypto.h>
#include <openssl/ec.h>
#include <openssl/ecdh.h>
#include <openssl/evp.h>
#include <openssl/hmac.h>
#include <openssl/obj_mac.h>
#include <openssl/rand.h>
#include <openssl/sha.h>

#include <memory>

// EC_KEY is deprecated since OpenSSL 3.0 but is the one API that exists in both 1.1.1 (the
// Sailfish target) and 3.x, and the only one that gives affine coordinates in 1.1.1.
#if defined(__GNUC__)
#pragma GCC diagnostic ignored "-Wdeprecated-declarations"
#endif

namespace MediaShare {
namespace QuickShare {

namespace {

enum { Ukey2TypeAlert = 1, Ukey2TypeClientInit = 2, Ukey2TypeServerInit = 3, Ukey2TypeClientFinish = 4 };
enum { CipherP256Sha512 = 100 };
const char NextProtocol[] = "AES_256_CBC-HMAC_SHA256";

// SHA256("D2D"), fixed salt for the device-to-device keys.
const unsigned char D2DSalt[32] = {
    0x82, 0xAA, 0x55, 0xA0, 0xD3, 0x97, 0xF8, 0x83, 0x46, 0xCA, 0x1C, 0xEE, 0x8D, 0x39, 0x09, 0xB9,
    0x5F, 0x13, 0xFA, 0x7D, 0xEB, 0x1D, 0x4A, 0xB3, 0x83, 0x76, 0xB8, 0x25, 0x6D, 0xA8, 0x55, 0x10 };

QByteArray sha256(const QByteArray &d)
{
    unsigned char out[SHA256_DIGEST_LENGTH];
    SHA256(reinterpret_cast<const unsigned char *>(d.constData()), size_t(d.size()), out);
    return QByteArray(reinterpret_cast<char *>(out), SHA256_DIGEST_LENGTH);
}

QByteArray sha512(const QByteArray &d)
{
    unsigned char out[SHA512_DIGEST_LENGTH];
    SHA512(reinterpret_cast<const unsigned char *>(d.constData()), size_t(d.size()), out);
    return QByteArray(reinterpret_cast<char *>(out), SHA512_DIGEST_LENGTH);
}

QByteArray hmacSha256(const QByteArray &key, const QByteArray &data)
{
    unsigned char out[EVP_MAX_MD_SIZE];
    unsigned int len = 0;
    if (!HMAC(EVP_sha256(), key.constData(), key.size(),
              reinterpret_cast<const unsigned char *>(data.constData()), size_t(data.size()), out, &len))
        return QByteArray();
    return QByteArray(reinterpret_cast<char *>(out), int(len));
}

bool constTimeEqual(const QByteArray &a, const QByteArray &b)
{
    return a.size() == b.size() && CRYPTO_memcmp(a.constData(), b.constData(), size_t(a.size())) == 0;
}

QByteArray ukey2Message(int type, const QByteArray &data)
{
    PbWriter w;
    w.varint(1, quint64(type));
    w.bytes(2, data);
    return w.data();
}

bool parseUkey2Message(const QByteArray &frame, int *type, QByteArray *data)
{
    PbReader r(frame);
    bool haveType = false, haveData = false;
    while (r.next()) {
        if (r.field() == 1 && r.isVarint()) { *type = int(r.varint()); haveType = true; }
        else if (r.field() == 2 && r.isBytes()) { *data = r.bytes(); haveData = true; }
    }
    return r.ok() && haveType && haveData;
}

// Two's complement big-endian like Java's BigInteger.toByteArray(): a leading 0 if the top bit is set.
QByteArray signedBigEndian(const unsigned char *be32)
{
    QByteArray out;
    if (be32[0] & 0x80)
        out.append('\0');
    out.append(reinterpret_cast<const char *>(be32), 32);
    return out;
}

// Accepts any length after stripping leading zeros, up to 32 bytes.
bool padTo32(const QByteArray &in, unsigned char *out32)
{
    int skip = 0;
    while (skip < in.size() && in.at(skip) == 0)
        skip++;
    const int len = in.size() - skip;
    if (len > 32)
        return false;
    memset(out32, 0, 32);
    memcpy(out32 + 32 - len, in.constData() + skip, size_t(len));
    return true;
}

struct BnCtxDeleter { void operator()(BN_CTX *c) const { BN_CTX_free(c); } };
struct BnDeleter { void operator()(BIGNUM *b) const { BN_free(b); } };
struct PointDeleter { void operator()(EC_POINT *p) const { EC_POINT_free(p); } };
struct CipherCtxDeleter { void operator()(EVP_CIPHER_CTX *c) const { EVP_CIPHER_CTX_free(c); } };

bool aesCbc(bool encrypt, const QByteArray &key, const QByteArray &iv, const QByteArray &in, QByteArray *out)
{
    if (key.size() != 32 || iv.size() != 16)
        return false;
    std::unique_ptr<EVP_CIPHER_CTX, CipherCtxDeleter> ctx(EVP_CIPHER_CTX_new());
    if (!ctx)
        return false;
    if (EVP_CipherInit_ex(ctx.get(), EVP_aes_256_cbc(), nullptr,
                          reinterpret_cast<const unsigned char *>(key.constData()),
                          reinterpret_cast<const unsigned char *>(iv.constData()), encrypt ? 1 : 0) != 1)
        return false;
    out->resize(in.size() + 16);
    int n1 = 0, n2 = 0;
    if (EVP_CipherUpdate(ctx.get(), reinterpret_cast<unsigned char *>(out->data()), &n1,
                         reinterpret_cast<const unsigned char *>(in.constData()), in.size()) != 1)
        return false;
    if (EVP_CipherFinal_ex(ctx.get(), reinterpret_cast<unsigned char *>(out->data()) + n1, &n2) != 1)
        return false;
    out->resize(n1 + n2);
    return true;
}

} // namespace

QByteArray randomBytes(int n)
{
    QByteArray b(n, '\0');
    if (RAND_bytes(reinterpret_cast<unsigned char *>(b.data()), n) != 1)
        return QByteArray();
    return b;
}

// RFC 5869 with HMAC-SHA256.
QByteArray hkdfSha256(const QByteArray &ikm, const QByteArray &salt, const QByteArray &info, int length)
{
    const QByteArray prk = hmacSha256(salt.isEmpty() ? QByteArray(32, '\0') : salt, ikm);
    QByteArray okm, t;
    for (int i = 1; okm.size() < length && i < 256; ++i) {
        t = hmacSha256(prk, t + info + char(i));
        okm += t;
    }
    return okm.left(length);
}

// ---- SecureChannel ----

void SecureChannel::setKeys(const QByteArray &encKey, const QByteArray &sendHmacKey,
                            const QByteArray &decKey, const QByteArray &recvHmacKey)
{
    m_encKey = encKey;
    m_sendHmacKey = sendHmacKey;
    m_decKey = decKey;
    m_recvHmacKey = recvHmacKey;
    m_sendSeq = 0;
    m_recvSeq = 0;
}

QByteArray SecureChannel::encrypt(const QByteArray &plain)
{
    PbWriter d2d;
    d2d.bytes(1, plain);
    d2d.int32(2, ++m_sendSeq);

    const QByteArray iv = randomBytes(16);
    QByteArray body;
    if (iv.isEmpty() || !aesCbc(true, m_encKey, iv, d2d.data(), &body))
        return QByteArray();

    PbWriter meta;                       // GcmMetadata { type = DEVICE_TO_DEVICE_MESSAGE, version = 1 }
    meta.varint(1, 13);
    meta.varint(2, 1);
    PbWriter header;
    header.varint(1, 1);                 // HMAC_SHA256
    header.varint(2, 2);                 // AES_256_CBC
    header.bytes(5, iv);
    header.bytes(6, meta.data());
    PbWriter hab;
    hab.message(1, header);
    hab.bytes(2, body);

    PbWriter sm;
    sm.bytes(1, hab.data());
    sm.bytes(2, hmacSha256(m_sendHmacKey, hab.data()));
    return sm.data();
}

bool SecureChannel::decrypt(const QByteArray &secureMessage, QByteArray *plain)
{
    QByteArray hab, sig;
    {
        PbReader r(secureMessage);
        while (r.next()) {
            if (r.field() == 1 && r.isBytes()) hab = r.bytes();
            else if (r.field() == 2 && r.isBytes()) sig = r.bytes();
        }
        if (!r.ok() || hab.isEmpty() || sig.isEmpty())
            return false;
    }
    if (!constTimeEqual(hmacSha256(m_recvHmacKey, hab), sig))
        return false;
    QByteArray header, body;
    {
        PbReader r(hab);
        while (r.next()) {
            if (r.field() == 1 && r.isBytes()) header = r.bytes();
            else if (r.field() == 2 && r.isBytes()) body = r.bytes();
        }
        if (!r.ok() || header.isEmpty())
            return false;
    }
    QByteArray iv;
    int sigScheme = 1, encScheme = 2;
    {
        PbReader r(header);
        while (r.next()) {
            if (r.field() == 1) sigScheme = int(r.varint());
            else if (r.field() == 2) encScheme = int(r.varint());
            else if (r.field() == 5 && r.isBytes()) iv = r.bytes();
        }
        if (!r.ok() || sigScheme != 1 || encScheme != 2)
            return false;
    }
    QByteArray dec;
    if (body.isEmpty() || !aesCbc(false, m_decKey, iv, body, &dec))
        return false;
    QByteArray msg;
    qint32 seq = 0;
    bool haveMsg = false, haveSeq = false;
    {
        PbReader r(dec);
        while (r.next()) {
            if (r.field() == 1 && r.isBytes()) { msg = r.bytes(); haveMsg = true; }
            else if (r.field() == 2 && r.isVarint()) { seq = r.int32(); haveSeq = true; }
        }
        if (!r.ok() || !haveMsg || !haveSeq)
            return false;
    }
    if (seq != m_recvSeq + 1)
        return false;
    m_recvSeq = seq;
    *plain = msg;
    return true;
}

// ---- Ukey2 ----

Ukey2::Ukey2(Role role) : m_role(role) {}

Ukey2::~Ukey2()
{
    if (m_ecKey)
        EC_KEY_free(static_cast<EC_KEY *>(m_ecKey));
}

bool Ukey2::fail(const QString &why, int alert)
{
    m_error = why;
    m_alert = alert;
    return false;
}

QByteArray Ukey2::alertFrame(int type)
{
    PbWriter a;
    a.varint(1, quint64(type));
    return ukey2Message(Ukey2TypeAlert, a.data());
}

bool Ukey2::makeKey()
{
    EC_KEY *k = EC_KEY_new_by_curve_name(NID_X9_62_prime256v1);
    if (!k || EC_KEY_generate_key(k) != 1) {
        if (k)
            EC_KEY_free(k);
        return false;
    }
    m_ecKey = k;
    return true;
}

QByteArray Ukey2::ownPublicKeyGeneric() const
{
    const EC_KEY *k = static_cast<const EC_KEY *>(m_ecKey);
    const EC_GROUP *group = EC_KEY_get0_group(k);
    std::unique_ptr<BN_CTX, BnCtxDeleter> ctx(BN_CTX_new());
    std::unique_ptr<BIGNUM, BnDeleter> x(BN_new()), y(BN_new());
    if (!ctx || !x || !y
        || EC_POINT_get_affine_coordinates_GFp(group, EC_KEY_get0_public_key(k), x.get(), y.get(), ctx.get()) != 1)
        return QByteArray();
    unsigned char xb[32], yb[32];
    if (BN_bn2binpad(x.get(), xb, 32) != 32 || BN_bn2binpad(y.get(), yb, 32) != 32)
        return QByteArray();
    PbWriter ec;
    ec.bytes(1, signedBigEndian(xb));
    ec.bytes(2, signedBigEndian(yb));
    PbWriter generic;
    generic.varint(1, 1);                // PublicKeyType EC_P256
    generic.message(2, ec);
    return generic.data();
}

QByteArray Ukey2::clientInit()
{
    if (m_role != Client || !makeKey()) {
        fail(QStringLiteral("cannot create key"));
        return QByteArray();
    }
    const QByteArray pub = ownPublicKeyGeneric();
    if (pub.isEmpty()) {
        fail(QStringLiteral("cannot encode key"));
        return QByteArray();
    }
    PbWriter finished;
    finished.bytes(1, pub);
    m_clientFinish = ukey2Message(Ukey2TypeClientFinish, finished.data());

    PbWriter commitment;
    commitment.varint(1, CipherP256Sha512);
    commitment.bytes(2, sha512(m_clientFinish));
    const QByteArray random = randomBytes(32);
    if (random.size() != 32) {
        fail(QStringLiteral("secure random bytes are unavailable"));
        return QByteArray();
    }
    PbWriter init;
    init.int32(1, 1);
    init.bytes(2, random);
    init.message(3, commitment);
    init.string(4, QString::fromLatin1(NextProtocol));
    m_m1 = ukey2Message(Ukey2TypeClientInit, init.data());
    return m_m1;
}

QByteArray Ukey2::clientHandleServerInit(const QByteArray &frame)
{
    if (m_role != Client || m_m1.isEmpty()) {
        fail(QStringLiteral("wrong state"));
        return QByteArray();
    }
    int type = 0;
    QByteArray data;
    if (!parseUkey2Message(frame, &type, &data)) {
        fail(QStringLiteral("bad ServerInit message"), 1);
        return QByteArray();
    }
    if (type == Ukey2TypeAlert) {
        fail(QStringLiteral("peer sent a UKEY2 alert"));
        return QByteArray();
    }
    if (type != Ukey2TypeServerInit) {
        fail(QStringLiteral("unexpected message type"), 2);
        return QByteArray();
    }
    int version = 0, cipher = 0;
    QByteArray random, pubKey;
    PbReader r(data);
    while (r.next()) {
        switch (r.field()) {
        case 1: version = r.int32(); break;
        case 2: random = r.bytes(); break;
        case 3: cipher = int(r.varint()); break;
        case 4: pubKey = r.bytes(); break;
        default: break;
        }
    }
    if (!r.ok() || version != 1 || random.size() != 32 || cipher != CipherP256Sha512 || pubKey.isEmpty()) {
        fail(QStringLiteral("invalid ServerInit"), 4);
        return QByteArray();
    }
    m_m2 = frame;
    if (!deriveKeys(pubKey)) {
        if (m_error.isEmpty())
            fail(QStringLiteral("key derivation failed"));
        return QByteArray();
    }
    return m_clientFinish;
}

QByteArray Ukey2::serverHandleClientInit(const QByteArray &frame)
{
    if (m_role != Server) {
        fail(QStringLiteral("wrong role"));
        return QByteArray();
    }
    int type = 0;
    QByteArray data;
    if (!parseUkey2Message(frame, &type, &data)) {
        fail(QStringLiteral("bad ClientInit message"), 1);
        return QByteArray();
    }
    if (type != Ukey2TypeClientInit) {
        fail(QStringLiteral("unexpected message type"), 2);
        return QByteArray();
    }
    int version = 0;
    QByteArray random, commitment;
    QString nextProtocol;
    bool cipherFound = false;
    PbReader r(data);
    while (r.next()) {
        switch (r.field()) {
        case 1: version = r.int32(); break;
        case 2: random = r.bytes(); break;
        case 3: {
            int cipher = 0;
            QByteArray c;
            PbReader q(r.bytes());
            while (q.next()) {
                if (q.field() == 1) cipher = int(q.varint());
                else if (q.field() == 2) c = q.bytes();
            }
            if (q.ok() && cipher == CipherP256Sha512 && !cipherFound) {
                cipherFound = true;
                commitment = c;
            }
            break;
        }
        case 4: nextProtocol = r.string(); break;
        default: break;
        }
    }
    if (!r.ok()) { fail(QStringLiteral("bad ClientInit data"), 4); return QByteArray(); }
    if (version != 1) { fail(QStringLiteral("bad version"), 100); return QByteArray(); }
    if (random.size() != 32) { fail(QStringLiteral("bad random"), 101); return QByteArray(); }
    if (!cipherFound || commitment.size() != 64) { fail(QStringLiteral("no P256_SHA512 commitment"), 102); return QByteArray(); }
    if (nextProtocol != QLatin1String(NextProtocol)) { fail(QStringLiteral("bad next protocol"), 103); return QByteArray(); }

    if (!makeKey()) { fail(QStringLiteral("cannot create key"), 200); return QByteArray(); }
    const QByteArray pub = ownPublicKeyGeneric();
    if (pub.isEmpty()) { fail(QStringLiteral("cannot encode key"), 200); return QByteArray(); }

    const QByteArray ourRandom = randomBytes(32);
    if (ourRandom.size() != 32) {
        fail(QStringLiteral("secure random bytes are unavailable"), 200);
        return QByteArray();
    }
    PbWriter init;
    init.int32(1, 1);
    init.bytes(2, ourRandom);
    init.varint(3, CipherP256Sha512);
    init.bytes(4, pub);
    m_m1 = frame;
    m_commitment = commitment;
    m_m2 = ukey2Message(Ukey2TypeServerInit, init.data());
    return m_m2;
}

bool Ukey2::serverHandleClientFinish(const QByteArray &frame)
{
    if (m_role != Server || m_m2.isEmpty())
        return fail(QStringLiteral("wrong state"));
    int type = 0;
    QByteArray data;
    if (!parseUkey2Message(frame, &type, &data))
        return fail(QStringLiteral("bad ClientFinish message"), 1);
    if (type != Ukey2TypeClientFinish)
        return fail(QStringLiteral("unexpected message type"), 2);
    if (!constTimeEqual(sha512(frame), m_commitment))
        return fail(QStringLiteral("commitment mismatch"), 4);
    QByteArray pubKey;
    PbReader r(data);
    while (r.next()) {
        if (r.field() == 1 && r.isBytes())
            pubKey = r.bytes();
    }
    if (!r.ok() || pubKey.isEmpty())
        return fail(QStringLiteral("missing public key"), 104);
    if (!deriveKeys(pubKey))
        return m_error.isEmpty() ? fail(QStringLiteral("key derivation failed"), 104) : false;
    return true;
}

bool Ukey2::deriveKeys(const QByteArray &peerGeneric)
{
    // GenericPublicKey { type, ec_p256_public_key { x, y } }
    int keyType = 0;
    QByteArray ec;
    {
        PbReader r(peerGeneric);
        while (r.next()) {
            if (r.field() == 1) keyType = int(r.varint());
            else if (r.field() == 2 && r.isBytes()) ec = r.bytes();
        }
        if (!r.ok() || keyType != 1 || ec.isEmpty())
            return fail(QStringLiteral("unsupported peer key"), 104);
    }
    QByteArray xIn, yIn;
    {
        PbReader r(ec);
        while (r.next()) {
            if (r.field() == 1 && r.isBytes()) xIn = r.bytes();
            else if (r.field() == 2 && r.isBytes()) yIn = r.bytes();
        }
        if (!r.ok())
            return fail(QStringLiteral("bad peer key"), 104);
    }
    unsigned char xb[32], yb[32];
    if (!padTo32(xIn, xb) || !padTo32(yIn, yb))
        return fail(QStringLiteral("peer key coordinate too long"), 104);

    EC_KEY *own = static_cast<EC_KEY *>(m_ecKey);
    const EC_GROUP *group = EC_KEY_get0_group(own);
    std::unique_ptr<BN_CTX, BnCtxDeleter> ctx(BN_CTX_new());
    std::unique_ptr<BIGNUM, BnDeleter> x(BN_bin2bn(xb, 32, nullptr)), y(BN_bin2bn(yb, 32, nullptr));
    std::unique_ptr<EC_POINT, PointDeleter> peer(EC_POINT_new(group));
    if (!ctx || !x || !y || !peer)
        return fail(QStringLiteral("allocation failed"), 200);
    if (EC_POINT_set_affine_coordinates_GFp(group, peer.get(), x.get(), y.get(), ctx.get()) != 1
        || EC_POINT_is_on_curve(group, peer.get(), ctx.get()) != 1)
        return fail(QStringLiteral("peer key not on curve"), 104);

    unsigned char dhs[32];
    if (ECDH_compute_key(dhs, sizeof dhs, peer.get(), own, nullptr) != 32)
        return fail(QStringLiteral("ECDH failed"), 200);
    const QByteArray derived = sha256(QByteArray(reinterpret_cast<char *>(dhs), 32));
    OPENSSL_cleanse(dhs, sizeof dhs);

    const QByteArray info = m_m1 + m_m2;
    m_auth = hkdfSha256(derived, "UKEY2 v1 auth", info, 32);
    const QByteArray next = hkdfSha256(derived, "UKEY2 v1 next", info, 32);

    const QByteArray d2dSalt(reinterpret_cast<const char *>(D2DSalt), 32);
    const QByteArray d2dClient = hkdfSha256(next, d2dSalt, "client", 32);
    const QByteArray d2dServer = hkdfSha256(next, d2dSalt, "server", 32);
    const QByteArray smSalt = sha256("SecureMessage");
    const QByteArray clientEnc = hkdfSha256(d2dClient, smSalt, "ENC:2", 32);
    const QByteArray clientSig = hkdfSha256(d2dClient, smSalt, "SIG:1", 32);
    const QByteArray serverEnc = hkdfSha256(d2dServer, smSalt, "ENC:2", 32);
    const QByteArray serverSig = hkdfSha256(d2dServer, smSalt, "SIG:1", 32);

    if (m_role == Server)
        m_channel.setKeys(serverEnc, serverSig, clientEnc, clientSig);
    else
        m_channel.setKeys(clientEnc, clientSig, serverEnc, serverSig);
    m_complete = true;
    return true;
}

QString Ukey2::pinFromAuthString(const QByteArray &auth)
{
    int hash = 0, multiplier = 1;
    for (int i = 0; i < auth.size(); ++i) {
        const int b = qint8(auth.at(i));
        hash = (hash + b * multiplier) % 9973;
        multiplier = (multiplier * 31) % 9973;
    }
    return QStringLiteral("%1").arg(qAbs(hash), 4, 10, QLatin1Char('0'));
}

QString Ukey2::pairingCode() const
{
    return m_complete ? pinFromAuthString(m_auth) : QString();
}

} // namespace QuickShare
} // namespace MediaShare
