#include "messages.h"
#include "pb.h"

namespace MediaShare {
namespace QuickShare {

// ---- OfflineFrame ----

static QByteArray wrapV1(int type, int innerField, const PbWriter &inner, bool hasInner = true)
{
    PbWriter v1;
    v1.varint(1, quint64(type));
    if (hasInner)
        v1.message(innerField, inner);
    PbWriter frame;
    frame.varint(1, 1);          // Version V1
    frame.message(2, v1);
    return frame.data();
}

static bool decodePayloadHeader(const QByteArray &data, PayloadHeader *h)
{
    PbReader r(data);
    while (r.next()) {
        switch (r.field()) {
        case 1: h->id = r.int64(); break;
        case 2: h->type = int(r.varint()); break;
        case 3: h->totalSize = r.int64(); break;
        case 5: if (r.isBytes()) h->fileName = r.string(); break;
        default: break;
        }
    }
    return r.ok();
}

static bool decodePayloadChunk(const QByteArray &data, PayloadChunk *c)
{
    PbReader r(data);
    while (r.next()) {
        switch (r.field()) {
        case 1: c->flags = int(r.varint()); break;
        case 2: c->offset = r.int64(); break;
        case 3: c->body = r.bytes(); break;
        default: break;
        }
    }
    return r.ok();
}

static bool decodeUpgradePath(const QByteArray &data, UpgradePath *p)
{
    PbReader r(data);
    while (r.next()) {
        switch (r.field()) {
        case 1: p->medium = int(r.varint()); break;
        case 2: {                                   // WifiHotspotCredentials
            PbReader c(r.bytes());
            while (c.next()) {
                switch (c.field()) {
                case 1: p->ssid = c.string(); break;
                case 2: p->password = c.string(); break;
                case 3: p->port = int(c.varint()); break;
                case 4: p->gateway = c.string(); break;
                case 5: p->frequency = int(c.varint()); break;
                default: break;
                }
            }
            if (!c.ok()) return false;
            break;
        }
        case 3: {                                   // WifiLanSocket
            PbReader c(r.bytes());
            while (c.next()) {
                if (c.field() == 1 && c.bytes().size() == 4) {
                    const QByteArray &b = c.bytes();
                    p->gateway = QStringLiteral("%1.%2.%3.%4").arg(quint8(b[0])).arg(quint8(b[1]))
                                     .arg(quint8(b[2])).arg(quint8(b[3]));
                } else if (c.field() == 2) {
                    p->port = int(c.varint());
                }
            }
            if (!c.ok()) return false;
            break;
        }
        case 6: {                                   // WifiDirectCredentials
            PbReader c(r.bytes());
            while (c.next()) {
                switch (c.field()) {
                case 1: p->ssid = c.string(); break;
                case 2: p->password = c.string(); break;
                case 3: p->port = int(c.varint()); break;
                case 4: p->frequency = int(c.varint()); break;
                case 5: p->gateway = c.string(); break;
                default: break;
                }
            }
            if (!c.ok()) return false;
            break;
        }
        case 7: p->supportsDisablingEncryption = r.boolean(); break;
        case 9: p->supportsClientIntroductionAck = r.boolean(); break;
        default: break;
        }
    }
    return r.ok();
}

static bool decodeUpgrade(const QByteArray &data, OfflineFrame *out)
{
    PbReader r(data);
    while (r.next()) {
        switch (r.field()) {
        case 1: out->upgradeEvent = int(r.varint()); break;
        case 2: out->hasPath = decodeUpgradePath(r.bytes(), &out->path); break;
        case 3: {
            PbReader c(r.bytes());
            while (c.next()) {
                if (c.field() == 1) out->introEndpointId = c.string();
                else if (c.field() == 2) out->introSupportsDisablingEncryption = c.boolean();
            }
            if (!c.ok()) return false;
            break;
        }
        default: break;
        }
    }
    return r.ok();
}

bool decodeOfflineFrame(const QByteArray &data, OfflineFrame *out)
{
    *out = OfflineFrame();
    PbReader top(data);
    QByteArray v1;
    bool haveV1 = false;
    while (top.next()) {
        if (top.field() == 2 && top.isBytes()) {
            v1 = top.bytes();
            haveV1 = true;
        }
    }
    if (!top.ok() || !haveV1)
        return false;
    QByteArray connReq, connResp, payload, keepAlive, upgrade;
    PbReader r(v1);
    while (r.next()) {
        switch (r.field()) {
        case 1: out->type = int(r.varint()); break;
        case 2: connReq = r.bytes(); break;
        case 3: connResp = r.bytes(); break;
        case 4: payload = r.bytes(); break;
        case 5: upgrade = r.bytes(); break;
        case 6: keepAlive = r.bytes(); break;
        default: break;
        }
    }
    if (!r.ok())
        return false;
    switch (out->type) {
    case OfflineConnectionRequest: {
        PbReader q(connReq);
        while (q.next()) {
            if (q.field() == 1) out->endpointId = q.string();
            else if (q.field() == 5) out->mediums << int(q.varint());
            else if (q.field() == 6) out->endpointInfo = q.bytes();
        }
        return q.ok();
    }
    case OfflineConnectionResponse: {
        PbReader q(connResp);
        while (q.next()) {
            if (q.field() == 3) out->response = int(q.varint());
        }
        return q.ok();
    }
    case OfflinePayloadTransfer: {
        PbReader q(payload);
        while (q.next()) {
            switch (q.field()) {
            case 1: out->packetType = int(q.varint()); break;
            case 2: out->hasHeader = decodePayloadHeader(q.bytes(), &out->header); break;
            case 3: out->hasChunk = decodePayloadChunk(q.bytes(), &out->chunk); break;
            default: break;
            }
        }
        return q.ok();
    }
    case OfflineKeepAlive: {
        PbReader q(keepAlive);
        while (q.next()) {
            if (q.field() == 1) out->ack = q.boolean();
        }
        return q.ok();
    }
    case OfflineBandwidthUpgrade:
        return decodeUpgrade(upgrade, out);
    default:
        return true;   // Disconnection and anything else: the type is all we need
    }
}

QByteArray encodeConnectionRequest(const QString &endpointId, const QString &endpointName,
                                   const QByteArray &endpointInfo, const QList<int> &mediums)
{
    PbWriter req;
    req.string(1, endpointId);
    req.string(2, endpointName);
    req.bytes(6, endpointInfo);
    if (mediums.isEmpty()) {
        req.varint(5, MediumWifiLan);
    } else {
        for (int m : mediums)
            req.varint(5, quint64(m));
    }
    return wrapV1(OfflineConnectionRequest, 2, req);
}

QString mediumListText(const QList<int> &mediums)
{
    QStringList parts;
    for (int m : mediums) {
        switch (m) {
        case MediumBluetooth: parts << QStringLiteral("2 bluetooth"); break;
        case MediumWifiHotspot: parts << QStringLiteral("3 hotspot"); break;
        case MediumBle: parts << QStringLiteral("4 ble"); break;
        case MediumWifiLan: parts << QStringLiteral("5 wifi-lan"); break;
        case MediumWifiAware: parts << QStringLiteral("6 wifi-aware"); break;
        case MediumWifiDirect: parts << QStringLiteral("8 wifi-direct"); break;
        case MediumWebRtc: parts << QStringLiteral("9 webrtc"); break;
        default: parts << QString::number(m); break;
        }
    }
    return parts.join(QStringLiteral(", "));
}

QByteArray encodeConnectionResponse(bool accept)
{
    PbWriter resp;
    resp.int32(1, 0);                              // deprecated status, NearDrop sends 0
    resp.varint(3, accept ? ResponseAccept : ResponseReject);
    PbWriter os;
    os.varint(1, 100);                             // OsInfo.LINUX. UNVERIFIED against Android
    resp.message(4, os);
    return wrapV1(OfflineConnectionResponse, 3, resp);
}

QByteArray encodePayloadTransfer(const PayloadHeader &header, const PayloadChunk &chunk)
{
    PbWriter h;
    h.int64(1, header.id);
    h.varint(2, quint64(header.type));
    h.int64(3, header.totalSize);
    h.boolean(4, false);
    if (!header.fileName.isEmpty())
        h.string(5, header.fileName);
    PbWriter c;
    c.int32(1, chunk.flags);
    c.int64(2, chunk.offset);
    if (!chunk.body.isEmpty())
        c.bytes(3, chunk.body);
    PbWriter p;
    p.varint(1, PayloadPacketData);
    p.message(2, h);
    p.message(3, c);
    return wrapV1(OfflinePayloadTransfer, 4, p);
}

QByteArray encodeKeepAlive(bool ack)
{
    PbWriter k;
    k.boolean(1, ack);
    return wrapV1(OfflineKeepAlive, 6, k);
}

static QByteArray wrapUpgrade(const PbWriter &bwu)
{
    return wrapV1(OfflineBandwidthUpgrade, 5, bwu);
}

QByteArray encodeUpgradePathAvailable(const UpgradePath &p)
{
    PbWriter info;
    info.varint(1, quint64(p.medium));
    if (p.medium == MediumWifiDirect || p.medium == MediumWifiHotspot) {
        PbWriter c;
        c.string(1, p.ssid);
        c.string(2, p.password);
        c.varint(3, quint64(p.port));
        if (p.medium == MediumWifiDirect) {
            c.varint(4, quint64(p.frequency));
            c.string(5, p.gateway);
            info.message(6, c);
        } else {
            c.string(4, p.gateway);
            c.varint(5, quint64(p.frequency));
            info.message(2, c);
        }
    } else if (p.medium == MediumWifiLan) {
        PbWriter c;
        QByteArray ip;
        const QStringList parts = p.gateway.split(QLatin1Char('.'));
        if (parts.size() == 4) {
            for (const QString &x : parts)
                ip.append(char(x.toInt()));
        }
        c.bytes(1, ip);
        c.varint(2, quint64(p.port));
        info.message(3, c);
    }
    info.boolean(7, p.supportsDisablingEncryption);
    info.boolean(9, p.supportsClientIntroductionAck);
    PbWriter bwu;
    bwu.varint(1, UpgradePathAvailable);
    bwu.message(2, info);
    return wrapUpgrade(bwu);
}

QByteArray encodeUpgradeEvent(int event)
{
    PbWriter bwu;
    bwu.varint(1, quint64(event));
    return wrapUpgrade(bwu);
}

QByteArray encodeClientIntroduction(const QString &endpointId, bool supportsDisablingEncryption)
{
    PbWriter intro;
    intro.string(1, endpointId);
    intro.boolean(2, supportsDisablingEncryption);
    PbWriter bwu;
    bwu.varint(1, UpgradeClientIntroduction);
    bwu.message(3, intro);
    return wrapUpgrade(bwu);
}

QByteArray encodeClientIntroductionAck()
{
    PbWriter bwu;
    bwu.varint(1, UpgradeClientIntroductionAck);
    bwu.message(4, PbWriter());
    return wrapUpgrade(bwu);
}

QByteArray encodeUpgradeFailure(int medium)
{
    PbWriter info;
    info.varint(1, quint64(medium));
    PbWriter bwu;
    bwu.varint(1, UpgradeFailureEvent);
    bwu.message(2, info);
    return wrapUpgrade(bwu);
}

QByteArray encodeDisconnection()
{
    return wrapV1(OfflineDisconnection, 7, PbWriter(), false);
}

// ---- Endpoint info ----

QByteArray encodeEndpointInfo(const QString &name, int deviceType)
{
    // byte 0: version (3 bits) | visibility (1 bit, 0 = visible) | device type (3 bits) | reserved
    QByteArray info;
    info.append(char((0 << 5) | (0 << 4) | ((deviceType & 7) << 1)));
    // 16 bytes (2 salt + 14 encrypted metadata key). Meaningless without Google servers.
    // NearDrop uses random bytes; zeros are as good and keep the output deterministic.
    info.append(QByteArray(16, '\0'));
    QByteArray n = name.toUtf8().left(255);
    info.append(char(n.size()));
    info.append(n);
    return info;
}

bool decodeEndpointInfo(const QByteArray &info, QString *name, int *deviceType, bool *hasName)
{
    if (info.size() < 17)
        return false;
    const quint8 b0 = quint8(info.at(0));
    *deviceType = (b0 >> 1) & 7;
    *hasName = (b0 & 0x10) == 0;
    name->clear();
    if (*hasName) {
        if (info.size() < 18)
            return false;
        const int len = quint8(info.at(17));
        if (info.size() < 18 + len)
            return false;
        *name = QString::fromUtf8(info.mid(18, len));
    }
    return true;
}

// ---- Sharing frames ----

static QByteArray sharingFrame(int type, int innerField, const PbWriter *inner)
{
    PbWriter v1;
    v1.varint(1, quint64(type));
    if (inner)
        v1.message(innerField, *inner);
    PbWriter f;
    f.varint(1, 1);              // Version V1
    f.message(2, v1);
    return f.data();
}

static bool decodeFileMetadata(const QByteArray &data, SharedFile *f)
{
    PbReader r(data);
    while (r.next()) {
        switch (r.field()) {
        case 1: f->name = r.string(); break;
        case 2: f->kind = int(r.varint()); break;
        case 3: f->payloadId = r.int64(); break;
        case 4: f->size = r.int64(); break;
        case 5: f->mimeType = r.string(); break;
        case 6: f->id = r.int64(); break;
        default: break;
        }
    }
    return r.ok();
}

bool decodeSharingFrame(const QByteArray &data, SharingFrame *out)
{
    *out = SharingFrame();
    PbReader top(data);
    QByteArray v1;
    while (top.next()) {
        if (top.field() == 2 && top.isBytes())
            v1 = top.bytes();
    }
    if (!top.ok())
        return false;
    QByteArray intro, response, pkResult;
    PbReader r(v1);
    while (r.next()) {
        switch (r.field()) {
        case 1: out->type = int(r.varint()); break;
        case 2: intro = r.bytes(); break;
        case 3: response = r.bytes(); break;
        case 5: pkResult = r.bytes(); break;
        default: break;
        }
    }
    if (!r.ok())
        return false;
    if (out->type == SharingIntroduction) {
        PbReader q(intro);
        while (q.next()) {
            switch (q.field()) {
            case 1: {
                SharedFile f;
                if (!decodeFileMetadata(q.bytes(), &f))
                    return false;
                out->files.append(f);
                break;
            }
            case 2: {
                SharedText t;
                PbReader tr(q.bytes());
                while (tr.next()) {
                    switch (tr.field()) {
                    case 2: t.title = tr.string(); break;
                    case 3: t.kind = int(tr.varint()); break;
                    case 4: t.payloadId = tr.int64(); break;
                    case 5: t.size = tr.int64(); break;
                    case 6: t.id = tr.int64(); break;
                    default: break;
                    }
                }
                if (!tr.ok())
                    return false;
                out->texts.append(t);
                break;
            }
            case 4: case 5: case 7: out->otherCount++; break;
            default: break;
            }
        }
        return q.ok();
    }
    if (out->type == SharingResponse) {
        PbReader q(response);
        while (q.next()) {
            if (q.field() == 1) out->status = int(q.varint());
        }
        return q.ok();
    }
    if (out->type == SharingPairedKeyResult) {
        PbReader q(pkResult);
        while (q.next()) {
            if (q.field() == 1) out->pairedStatus = int(q.varint());
        }
        return q.ok();
    }
    return true;
}

QByteArray encodePairedKeyEncryption(const QByteArray &signedData, const QByteArray &secretIdHash)
{
    PbWriter p;
    p.bytes(1, signedData);
    p.bytes(2, secretIdHash);
    return sharingFrame(SharingPairedKeyEncryption, 4, &p);
}

QByteArray encodePairedKeyResult(int status)
{
    PbWriter p;
    p.varint(1, quint64(status));
    return sharingFrame(SharingPairedKeyResult, 5, &p);
}

QByteArray encodeIntroduction(const QList<SharedFile> &files, const QList<SharedText> &texts)
{
    PbWriter intro;
    for (const SharedFile &f : files) {
        PbWriter m;
        m.string(1, f.name);
        m.varint(2, quint64(f.kind));
        m.int64(3, f.payloadId);
        m.int64(4, f.size);
        m.string(5, f.mimeType);
        if (f.id)
            m.int64(6, f.id);
        intro.message(1, m);
    }
    for (const SharedText &t : texts) {
        PbWriter m;
        m.string(2, t.title);
        m.varint(3, quint64(t.kind));
        m.int64(4, t.payloadId);
        m.int64(5, t.size);
        if (t.id)
            m.int64(6, t.id);
        intro.message(2, m);
    }
    return sharingFrame(SharingIntroduction, 2, &intro);
}

QByteArray encodeSharingResponse(int status)
{
    PbWriter p;
    p.varint(1, quint64(status));
    return sharingFrame(SharingResponse, 3, &p);
}

QByteArray encodeSharingCancel()
{
    return sharingFrame(SharingCancel, 0, nullptr);
}

} // namespace QuickShare
} // namespace MediaShare
