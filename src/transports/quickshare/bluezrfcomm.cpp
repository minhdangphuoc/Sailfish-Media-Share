#include "bluezrfcomm.h"

#include "blez.h"
#include "fdlink.h"

#include <QCryptographicHash>

#include <QCoreApplication>
#include <QFutureWatcher>
#include <QPointer>
#include <QtConcurrent/QtConcurrentRun>

#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

#ifdef QUICKSHARE_HAVE_DBUS
#include <QDBusAbstractAdaptor>
#include <QDBusConnection>
#include <QDBusError>
#include <QDBusInterface>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusUnixFileDescriptor>
#include <QVariantMap>
#endif

namespace MediaShare {
namespace QuickShare {

QString nearbyServiceUuid(const QByteArray &serviceId)
{
    QByteArray h = QCryptographicHash::hash(serviceId, QCryptographicHash::Md5);
    h[6] = char((quint8(h[6]) & 0x0f) | 0x30);
    h[8] = char((quint8(h[8]) & 0x3f) | 0x80);
    const QByteArray hex = h.toHex();
    return QString::fromLatin1(hex.mid(0, 8) + '-' + hex.mid(8, 4) + '-' + hex.mid(12, 4) + '-'
                               + hex.mid(16, 4) + '-' + hex.mid(20, 12));
}

QString quickShareRfcommUuid()
{
    return nearbyServiceUuid("NearbySharing");
}

QString bluezDevicePath(const QString &adapterPath, const QString &address)
{
    QString a = address.toUpper();
    a.replace(QLatin1Char(':'), QLatin1Char('_'));
    return adapterPath + QStringLiteral("/dev_") + a;
}

// ---- SDP and raw RFCOMM ----

QByteArray uuidBytes(const QString &uuid)
{
    QString hex = uuid;
    hex.remove(QLatin1Char('-'));
    return QByteArray::fromHex(hex.toLatin1());
}

static void put16(QByteArray *b, quint16 v) { b->append(char(v >> 8)); b->append(char(v)); }

QByteArray sdpSearchRequest(quint16 transactionId, const QByteArray &uuid128, const QByteArray &continuation)
{
    QByteArray params;
    params.append(char(0x35)); params.append(char(0x11));            // DES, 17 bytes
    params.append(char(0x1c)); params.append(uuid128);               // UUID128
    put16(&params, 0xFFFF);                                          // max attribute bytes
    params.append(char(0x35)); params.append(char(0x05));            // DES, 5 bytes
    params.append(char(0x0a)); params.append(char(0x00)); params.append(char(0x00));
    params.append(char(0xff)); params.append(char(0xff));            // attribute range 0x0000 to 0xFFFF
    params.append(char(continuation.size()));
    params.append(continuation);
    QByteArray pdu;
    pdu.append(char(0x06));
    put16(&pdu, transactionId);
    put16(&pdu, quint16(params.size()));
    pdu.append(params);
    return pdu;
}

bool sdpParseResponse(const QByteArray &pdu, quint16 transactionId, QByteArray *attrs, QByteArray *continuation)
{
    if (pdu.size() < 7 || quint8(pdu.at(0)) != 0x07)
        return false;
    const quint16 tid = quint16((quint8(pdu.at(1)) << 8) | quint8(pdu.at(2)));
    const int plen = (quint8(pdu.at(3)) << 8) | quint8(pdu.at(4));
    if (tid != transactionId || pdu.size() < 5 + plen)
        return false;
    const int count = (quint8(pdu.at(5)) << 8) | quint8(pdu.at(6));
    if (7 + count + 1 > 5 + plen)
        return false;
    attrs->append(pdu.mid(7, count));
    const int contLen = quint8(pdu.at(7 + count));
    if (7 + count + 1 + contLen > 5 + plen)
        return false;
    *continuation = pdu.mid(7 + count + 1, contLen);
    return true;
}

int sdpRfcommChannel(const QByteArray &attrs)
{
    // ... 0x19 0x00 0x03 (UUID16 RFCOMM) 0x08 <channel> (uint8)
    static const char pat[4] = { 0x19, 0x00, 0x03, 0x08 };
    const int i = attrs.indexOf(QByteArray(pat, 4));
    if (i < 0 || i + 4 >= attrs.size())
        return 0;
    const int ch = quint8(attrs.at(i + 4));
    return ch >= 1 && ch <= 30 ? ch : 0;
}

namespace {

const int AfBluetooth = 31;
const int BtProtoL2cap = 0;
const int BtProtoRfcomm = 3;

struct SockAddrL2 {
    sa_family_t family;
    quint16 psm;           // little endian
    quint8 bdaddr[6];      // little endian (reversed)
    quint16 cid;
    quint8 bdaddrType;
};

struct SockAddrRc {
    sa_family_t family;
    quint8 bdaddr[6];
    quint8 channel;
};

bool parseAddress(const QString &address, quint8 out[6])
{
    const QStringList parts = address.split(QLatin1Char(':'));
    if (parts.size() != 6)
        return false;
    for (int i = 0; i < 6; ++i) {
        bool ok = false;
        const int v = parts.at(i).toInt(&ok, 16);
        if (!ok || v < 0 || v > 255)
            return false;
        out[5 - i] = quint8(v);
    }
    return true;
}

void setTimeouts(int fd, int seconds)
{
    struct timeval tv;
    tv.tv_sec = seconds;
    tv.tv_usec = 0;
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
}

int sdpLookup(const quint8 bdaddr[6], const QByteArray &uuid128, QString *error)
{
    const int fd = ::socket(AfBluetooth, SOCK_SEQPACKET, BtProtoL2cap);
    if (fd < 0) {
        *error = QStringLiteral("no Bluetooth L2CAP socket: ") + QString::fromLocal8Bit(strerror(errno));
        return 0;
    }
    setTimeouts(fd, 8);
    SockAddrL2 a;
    memset(&a, 0, sizeof(a));
    a.family = AfBluetooth;
    a.psm = 1;               // SDP
    memcpy(a.bdaddr, bdaddr, 6);
    if (::connect(fd, reinterpret_cast<sockaddr *>(&a), sizeof(a)) < 0) {
        *error = QStringLiteral("cannot reach the phone over Bluetooth (SDP): ") + QString::fromLocal8Bit(strerror(errno));
        ::close(fd);
        return 0;
    }
    QByteArray attrs, cont;
    quint16 tid = 1;
    for (int round = 0; round < 8; ++round, ++tid) {
        const QByteArray req = sdpSearchRequest(tid, uuid128, cont);
        if (::send(fd, req.constData(), size_t(req.size()), 0) != req.size()) {
            *error = QStringLiteral("SDP request failed");
            ::close(fd);
            return 0;
        }
        char buf[4096];
        const ssize_t n = ::recv(fd, buf, sizeof(buf), 0);
        if (n <= 0 || !sdpParseResponse(QByteArray(buf, int(n)), tid, &attrs, &cont)) {
            *error = QStringLiteral("bad SDP response");
            ::close(fd);
            return 0;
        }
        if (cont.isEmpty())
            break;
    }
    ::close(fd);
    const int channel = sdpRfcommChannel(attrs);
    if (!channel)
        *error = QStringLiteral("the phone does not offer Quick Share over Bluetooth");
    return channel;
}

} // namespace

int connectRfcomm(const QString &address, const QString &uuid, QString *error)
{
    quint8 bd[6];
    if (!parseAddress(address, bd)) {
        *error = QStringLiteral("bad Bluetooth address");
        return -1;
    }
    const int channel = sdpLookup(bd, uuidBytes(uuid), error);
    if (!channel)
        return -1;
    const int fd = ::socket(AfBluetooth, SOCK_STREAM, BtProtoRfcomm);
    if (fd < 0) {
        *error = QStringLiteral("no Bluetooth RFCOMM socket: ") + QString::fromLocal8Bit(strerror(errno));
        return -1;
    }
    setTimeouts(fd, 12);
    SockAddrRc a;
    memset(&a, 0, sizeof(a));
    a.family = AfBluetooth;
    memcpy(a.bdaddr, bd, 6);
    a.channel = quint8(channel);
    if (::connect(fd, reinterpret_cast<sockaddr *>(&a), sizeof(a)) < 0) {
        *error = QStringLiteral("Bluetooth connect failed: ") + QString::fromLocal8Bit(strerror(errno));
        ::close(fd);
        return -1;
    }
    struct timeval none = { 0, 0 };     // no timeouts on the established link, FdLink is non-blocking
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &none, sizeof(none));
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &none, sizeof(none));
    return fd;
}

QIODevice *BluezRfcommMedium::openLink(const Endpoint &endpoint, QObject *parent)
{
    if (endpoint.btAddress.isEmpty())
        return nullptr;
    auto *link = new FdLink(parent);
    QPointer<FdLink> safeLink(link);
    QObject *owner = QCoreApplication::instance() ? static_cast<QObject *>(QCoreApplication::instance()) : this;
    auto *watcher = new QFutureWatcher<QPair<int, QString>>(owner);
    const QString address = endpoint.btAddress;
    connect(watcher, &QFutureWatcher<QPair<int, QString>>::finished, owner, [safeLink, watcher] {
        const QPair<int, QString> r = watcher->result();
        if (!safeLink) {
            if (r.first >= 0)
                ::close(r.first);
        } else if (r.first >= 0) {
            safeLink->attachFd(r.first);
        } else {
            safeLink->failConnect(r.second);
        }
        watcher->deleteLater();
    });
    watcher->setFuture(QtConcurrent::run([address]() -> QPair<int, QString> {
        QString err;
        const int fd = connectRfcomm(address, quickShareRfcommUuid(), &err);
        return qMakePair(fd, err);
    }));
    return link;
}

#ifdef QUICKSHARE_HAVE_DBUS

namespace {
const char BluezService[] = "org.bluez";
}

// Exported object implementing org.bluez.Profile1.
class RfcommProfileObject : public QObject
{
    Q_OBJECT
public:
    using QObject::QObject;
};

class RfcommProfileAdaptor : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.bluez.Profile1")
public:
    RfcommProfileAdaptor(QObject *parent, BluezRfcommMedium *medium)
        : QDBusAbstractAdaptor(parent), m_medium(medium) {}
public slots:
    void Release() {}
    void NewConnection(const QDBusObjectPath &device, const QDBusUnixFileDescriptor &fd, const QVariantMap &)
    {
        // The descriptor object closes its copy when it goes away, so keep our own.
        const int own = fd.isValid() ? fcntl(fd.fileDescriptor(), F_DUPFD_CLOEXEC, 3) : -1;
        m_medium->handleNewConnection(device.path(), own);
    }
    void RequestDisconnection(const QDBusObjectPath &) {}
private:
    BluezRfcommMedium *m_medium;
};

BluezRfcommMedium::BluezRfcommMedium(QObject *parent) : Medium(parent) {}

BluezRfcommMedium::~BluezRfcommMedium()
{
    stopAdvertising();
}

QString BluezRfcommMedium::unavailableReason() const
{
    QString reason;
    if (findBluetoothAdapter(&reason).isEmpty())
        return reason.isEmpty() ? QStringLiteral("no Bluetooth adapter") : reason;
    QDBusInterface pm(QLatin1String(BluezService), QStringLiteral("/org/bluez"),
                      QStringLiteral("org.bluez.ProfileManager1"), QDBusConnection::systemBus());
    if (!pm.isValid())
        return QStringLiteral("BlueZ has no profile manager");
    return QString();
}

bool BluezRfcommMedium::startAdvertising(const Advertisement &, QString *error)
{
    if (m_registered)
        return true;
    QString reason;
    m_adapter = findBluetoothAdapter(&reason);
    if (m_adapter.isEmpty()) {
        if (error) *error = reason;
        return false;
    }
    QDBusConnection bus = QDBusConnection::systemBus();
    m_profilePath = QStringLiteral("/org/mediashare/quickshare/rfcomm");
    m_object = new RfcommProfileObject(this);
    new RfcommProfileAdaptor(m_object, this);
    if (!bus.registerObject(m_profilePath, m_object, QDBusConnection::ExportAdaptors)) {
        delete m_object;
        m_object = nullptr;
        if (error) *error = QStringLiteral("cannot export the Bluetooth profile object");
        return false;
    }
    // BlueZ builds an SDP record without an RFCOMM channel (L2CAP only) unless the profile names one,
    // and then no client can find where to connect. Take the first free channel from a high range.
    QDBusInterface pm(QLatin1String(BluezService), QStringLiteral("/org/bluez"),
                      QStringLiteral("org.bluez.ProfileManager1"), bus);
    QString lastError;
    for (int channel = 20; channel <= 30 && !m_registered; ++channel) {
        QVariantMap opts;
        opts.insert(QStringLiteral("Name"), QStringLiteral("Quick Share"));
        opts.insert(QStringLiteral("Channel"), QVariant::fromValue(quint16(channel)));
        opts.insert(QStringLiteral("RequireAuthentication"), false);
        opts.insert(QStringLiteral("RequireAuthorization"), false);
        QDBusMessage reply = pm.call(QStringLiteral("RegisterProfile"),
                                     QVariant::fromValue(QDBusObjectPath(m_profilePath)),
                                     quickShareRfcommUuid(), QVariant::fromValue(opts));
        if (reply.type() != QDBusMessage::ErrorMessage) {
            m_registered = true;
            break;
        }
        lastError = reply.errorMessage();
        if (lastError.contains(QLatin1String("already registered"), Qt::CaseInsensitive))
            break;                       // another process owns the UUID, other channels will not help
    }
    if (!m_registered) {
        bus.unregisterObject(m_profilePath);
        delete m_object;
        m_object = nullptr;
        if (error) *error = QStringLiteral("cannot register the Bluetooth profile: ") + lastError;
        return false;
    }
    return true;
}

void BluezRfcommMedium::stopAdvertising()
{
    QDBusConnection bus = QDBusConnection::systemBus();
    if (m_registered) {
        QDBusInterface pm(QLatin1String(BluezService), QStringLiteral("/org/bluez"),
                          QStringLiteral("org.bluez.ProfileManager1"), bus);
        pm.call(QStringLiteral("UnregisterProfile"), QVariant::fromValue(QDBusObjectPath(m_profilePath)));
        m_registered = false;
    }
    if (m_object) {
        bus.unregisterObject(m_profilePath);
        delete m_object;
        m_object = nullptr;
    }
}

bool BluezRfcommMedium::startDiscovery(QString *error)
{
    if (error) *error = QStringLiteral("Bluetooth discovery is not implemented yet");
    return false;
}

void BluezRfcommMedium::handleNewConnection(const QString &devicePath, int fd)
{
    if (fd < 0)
        return;
    auto *link = new FdLink();
    link->attachFd(fd);
    QString address = devicePath.section(QLatin1Char('/'), -1);
    if (address.startsWith(QLatin1String("dev_")))
        address = address.mid(4).replace(QLatin1Char('_'), QLatin1Char(':'));
    emit incomingLink(link, address);
}

#else   // no Qt5DBus

BluezRfcommMedium::BluezRfcommMedium(QObject *parent) : Medium(parent) {}
BluezRfcommMedium::~BluezRfcommMedium() {}
QString BluezRfcommMedium::unavailableReason() const { return QStringLiteral("built without D-Bus support"); }
bool BluezRfcommMedium::startAdvertising(const Advertisement &, QString *e) { if (e) *e = unavailableReason(); return false; }
void BluezRfcommMedium::stopAdvertising() {}
bool BluezRfcommMedium::startDiscovery(QString *e) { if (e) *e = unavailableReason(); return false; }
void BluezRfcommMedium::handleNewConnection(const QString &, int fd) { if (fd >= 0) ::close(fd); }

#endif

} // namespace QuickShare
} // namespace MediaShare

#ifdef QUICKSHARE_HAVE_DBUS
#include "bluezrfcomm.moc"
#endif
