#pragma once

// Bluetooth classic (RFCOMM) medium over BlueZ's Profile1 D-Bus API. Qt 5.6 on Sailfish has no
// QtBluetooth, and Profile1 does the SDP record and the SDP lookup for us: BlueZ hands over the
// connected descriptor in NewConnection, both for connections we accept and for ones we start with
// Device1.ConnectProfile. Android's Nearby Connections uses an insecure RFCOMM service whose UUID is
// the type 3 (MD5) UUID of the service id, "NearbySharing" for Quick Share.
// NOT verified against a real Android phone yet, see docs/quickshare-offline-design.md.

#include "medium.h"

#include <QHash>
#include <QPointer>

namespace MediaShare {
namespace QuickShare {

class FdLink;

// --- outgoing connections: SDP lookup and a plain RFCOMM socket (no BlueZ Device1 object needed) ---
// 16 byte big endian UUID from the dashed text form.
QByteArray uuidBytes(const QString &uuid);
// ServiceSearchAttributeRequest (PDU 0x06) for one 128 bit UUID, all attributes. continuation is
// the state bytes from the previous response (empty for the first request).
QByteArray sdpSearchRequest(quint16 transactionId, const QByteArray &uuid128, const QByteArray &continuation);
// One response (PDU 0x07). Appends its attribute list bytes to *attrs and the continuation state
// to *continuation (empty = complete). False when the PDU is malformed or an error response.
bool sdpParseResponse(const QByteArray &pdu, quint16 transactionId, QByteArray *attrs, QByteArray *continuation);
// RFCOMM channel from the accumulated attribute lists (ProtocolDescriptorList: UUID 0x0003 then
// uint8 channel), or 0.
int sdpRfcommChannel(const QByteArray &attrs);
// Blocking: SDP lookup of uuid on the remote device, then an RFCOMM connect. Returns the connected
// descriptor, or -1 with *error set. Run it off the main thread.
int connectRfcomm(const QString &address, const QString &uuid, QString *error);

// java.util.UUID.nameUUIDFromBytes(serviceId): MD5, version 3, IETF variant. Lower case, with dashes.
QString nearbyServiceUuid(const QByteArray &serviceId);
QString quickShareRfcommUuid();    // nearbyServiceUuid("NearbySharing")
// /org/bluez/hci1 + AA:BB:CC:DD:EE:FF -> /org/bluez/hci1/dev_AA_BB_CC_DD_EE_FF
QString bluezDevicePath(const QString &adapterPath, const QString &address);

class BluezRfcommMedium : public Medium
{
    Q_OBJECT
public:
    explicit BluezRfcommMedium(QObject *parent = nullptr);
    ~BluezRfcommMedium() override;

    QString id() const override { return QStringLiteral("bluetooth"); }
    QString unavailableReason() const override;
    bool canAdvertise() const override { return true; }
    // Discovery of Android receivers needs the BLE advertisement format, roadmap spike S-A1.
    bool canDiscover() const override { return false; }
    // Registers the profile: BlueZ then accepts RFCOMM connections for the Quick Share UUID.
    bool startAdvertising(const Advertisement &ad, QString *error) override;
    void stopAdvertising() override;
    bool startDiscovery(QString *error) override;
    void stopDiscovery() override {}
    // endpoint.btAddress is required. The returned FdLink is connecting; a worker thread does the
    // SDP lookup and the RFCOMM connect, then hands over the descriptor (or the error).
    QIODevice *openLink(const Endpoint &endpoint, QObject *parent) override;

    // Called by the exported Profile1 object (public only for that adaptor). Incoming only:
    // outgoing links do not go through BlueZ.
    void handleNewConnection(const QString &devicePath, int fd);

private:
    QString m_adapter;
    QString m_profilePath;
    QObject *m_object = nullptr;
    bool m_registered = false;
};

} // namespace QuickShare
} // namespace MediaShare
