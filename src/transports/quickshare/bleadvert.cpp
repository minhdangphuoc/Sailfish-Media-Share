#include "bleadvert.h"

#include "messages.h"

namespace MediaShare {
namespace QuickShare {

static const char Hash[3] = { char(0xfc), char(0x9f), char(0x5e) };

QString nearbyBleUuid() { return QStringLiteral("0000fef3-0000-1000-8000-00805f9b34fb"); }

static bool hashAt(const QByteArray &d, int pos)
{
    return d.size() >= pos + 3 && d.at(pos) == Hash[0] && d.at(pos + 1) == Hash[1] && d.at(pos + 2) == Hash[2];
}

bool parseBleAdvertisement(const QByteArray &d, BleAdvert *out)
{
    if (d.size() < 8 || !hashAt(d, 1))
        return false;
    const quint32 len = (quint32(quint8(d.at(4))) << 24) | (quint32(quint8(d.at(5))) << 16)
                      | (quint32(quint8(d.at(6))) << 8) | quint32(quint8(d.at(7)));
    const int o = 8;
    if (len < 9 || qint64(o) + len > d.size() || !hashAt(d, o + 1))
        return false;
    const int end = o + int(len);
    const QByteArray endpoint = d.mid(o + 4, 4);
    for (char c : endpoint) {
        if (c < 0x20 || c > 0x7e)
            return false;
    }
    const int infoLen = quint8(d.at(o + 8));
    const int infoPos = o + 9;
    if (infoPos + infoLen > end)
        return false;
    BleAdvert a;
    a.endpointId = QString::fromLatin1(endpoint);
    bool hasName = false;
    if (!decodeEndpointInfo(d.mid(infoPos, infoLen), &a.name, &a.deviceType, &hasName))
        return false;
    const int macPos = infoPos + infoLen;
    if (macPos + 6 <= end) {
        const QByteArray mac = d.mid(macPos, 6);
        if (mac != QByteArray(6, '\0')) {
            const QString hex = QString::fromLatin1(mac.toHex().toUpper());
            for (int i = 0; i < 12; i += 2)
                a.btAddress += (i ? QStringLiteral(":") : QString()) + hex.mid(i, 2);
        }
    }
    *out = a;
    return true;
}

QByteArray buildBleAdvertisement(const QString &endpointId, const QString &deviceName, int deviceType,
                                 const QString &btAddress)
{
    QByteArray block;
    block.append(char(0x23));
    block.append(Hash, 3);
    block.append(endpointId.toLatin1().leftJustified(4, 'x', true));
    const QByteArray info = encodeEndpointInfo(deviceName, deviceType);
    block.append(char(info.size()));
    block.append(info);
    QByteArray mac = QByteArray::fromHex(btAddress.toLatin1().replace(':', ""));
    if (mac.size() != 6)
        mac = QByteArray(6, '\0');
    block.append(mac);
    block.append(char(0));
    block.append(char(0));

    QByteArray d;
    d.append(char(0x48));
    d.append(Hash, 3);
    const quint32 n = quint32(block.size());
    d.append(char(n >> 24)); d.append(char(n >> 16)); d.append(char(n >> 8)); d.append(char(n));
    d.append(block);
    return d;
}

} // namespace QuickShare
} // namespace MediaShare
