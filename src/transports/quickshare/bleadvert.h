#pragma once

// The Quick Share receiver advertisement on BLE, as captured from a real Android phone on
// 2026-11-20 (docs/quickshare-offline-design.md, spike S-A1). Service UUID 0xFEF3 (Nearby
// Connections), service data:
//   0x48                       version / socket version, not a fast advertisement
//   fc 9f 5e                   first 3 bytes of the service id hash of "NearbySharing"
//   u32 big endian             length of the block below (0x30 = 48 in the capture)
//   block: 0x23 (PCP), fc 9f 5e, 4 character endpoint id, u8 endpoint info length,
//          endpoint info (as in the mDNS TXT record, with the device name in clear text for
//          "Everyone" visibility), 6 byte Bluetooth classic address, 00 00
//   optional trailing fields (ignored)
// The Bluetooth address is what a sender needs to open the RFCOMM link, which is why this record
// is the discovery path when there is no shared network.

#include <QByteArray>
#include <QString>

namespace MediaShare {
namespace QuickShare {

QString nearbyBleUuid();    // 0000fef3-0000-1000-8000-00805f9b34fb

struct BleAdvert {
    QString endpointId;
    QString name;           // empty when the device is hidden
    int deviceType = 0;
    QString btAddress;      // AA:BB:CC:DD:EE:FF, empty when absent
};

bool parseBleAdvertisement(const QByteArray &serviceData, BleAdvert *out);
QByteArray buildBleAdvertisement(const QString &endpointId, const QString &deviceName, int deviceType,
                                 const QString &btAddress);

} // namespace QuickShare
} // namespace MediaShare
