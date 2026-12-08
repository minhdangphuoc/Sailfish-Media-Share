#pragma once

// Extension points of the Quick Share transport. A Medium is one way of finding endpoints
// and of carrying the byte stream (LAN today; Bluetooth classic later). BLE advertising and
// scanning are small interfaces of their own because they carry no payload stream, they only
// wake peers. Every interface has a no-op implementation that reports why it is unusable.

#include <QByteArray>
#include <QIODevice>
#include <QObject>
#include <QStringList>

namespace MediaShare {
namespace QuickShare {

// A remote device reachable over one medium.
struct Endpoint {
    QString id;               // stable per remote endpoint, e.g. the 4 character endpoint id
    QString name;
    int deviceType = 0;       // EndpointDeviceType in messages.h
    QString medium;           // "lan", "bluetooth"
    QStringList addresses;    // LAN: IPv4 addresses
    quint16 port = 0;         // LAN: TCP port
    QString btAddress;        // Bluetooth: MAC address
};

// Visibility of this device. Contacts and Your devices need Google servers and are not offered.
struct Advertisement {
    QString endpointId;       // 4 alphanumeric characters
    QString deviceName;
    int deviceType = 1;       // phone
    quint16 port = 0;
};

class Medium : public QObject
{
    Q_OBJECT
public:
    using QObject::QObject;
    virtual QString id() const = 0;
    // Empty when usable, otherwise a short human readable reason.
    virtual QString unavailableReason() const = 0;
    virtual bool canAdvertise() const = 0;
    virtual bool canDiscover() const = 0;
    virtual bool startAdvertising(const Advertisement &ad, QString *error) = 0;
    virtual void stopAdvertising() = 0;
    virtual bool startDiscovery(QString *error) = 0;
    virtual void stopDiscovery() = 0;
    // Opens an outgoing byte stream to the endpoint. The caller owns the device and waits for
    // it to connect (a QAbstractSocket is returned unconnected-but-connecting). Null on failure.
    virtual QIODevice *openLink(const Endpoint &endpoint, QObject *parent) = 0;
    // Called when the network or radio state changed.
    virtual void refresh() {}

signals:
    void endpointFound(const MediaShare::QuickShare::Endpoint &endpoint);
    void endpointLost(const QString &endpointId);
    // A peer connected to us. The device is owned by the receiver of the signal.
    void incomingLink(QIODevice *device, const QString &remote);
};

class BleAdvertiser : public QObject
{
    Q_OBJECT
public:
    using QObject::QObject;
    virtual QString unavailableReason() const = 0;        // empty when usable
    // Wake-up advertisement on the Quick Share UUID 0xFE2C.
    bool start(const QByteArray &serviceData, QString *error);
    // Any UUID. extended = use an extended advertising PDU (data longer than 31 bytes).
    virtual bool startUuid(const QString &uuid, const QByteArray &serviceData, bool extended, QString *error) = 0;
    virtual void stop() = 0;
};

class BleScanner : public QObject
{
    Q_OBJECT
public:
    using QObject::QObject;
    virtual QString unavailableReason() const = 0;
    virtual bool start(QString *error) = 0;
    virtual void stop() = 0;
signals:
    // A nearby device advertised the Quick Share service UUID (0xFE2C).
    void nearbyDeviceSeen(const QString &address, const QByteArray &serviceData);
    // A Nearby Connections receiver advertisement (UUID 0xFEF3), see bleadvert.h.
    void nearbyAdvertSeen(const QString &address, const QByteArray &serviceData);
};

class NoOpBleAdvertiser : public BleAdvertiser
{
public:
    explicit NoOpBleAdvertiser(const QString &reason, QObject *parent = nullptr)
        : BleAdvertiser(parent), m_reason(reason) {}
    QString unavailableReason() const override { return m_reason; }
    bool startUuid(const QString &, const QByteArray &, bool, QString *error) override
    { if (error) *error = m_reason; return false; }
    void stop() override {}
private:
    QString m_reason;
};

class NoOpBleScanner : public BleScanner
{
public:
    explicit NoOpBleScanner(const QString &reason, QObject *parent = nullptr)
        : BleScanner(parent), m_reason(reason) {}
    QString unavailableReason() const override { return m_reason; }
    bool start(QString *error) override { if (error) *error = m_reason; return false; }
    void stop() override {}
private:
    QString m_reason;
};

} // namespace QuickShare
} // namespace MediaShare

Q_DECLARE_METATYPE(MediaShare::QuickShare::Endpoint)
