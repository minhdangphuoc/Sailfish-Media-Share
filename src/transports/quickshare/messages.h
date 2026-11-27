#pragma once

// Encoders and decoders for the Nearby Connections offline frames and the Quick Share
// ("sharing") frames. Field numbers come from third_party/nearby-protos/.

#include <QByteArray>
#include <QList>
#include <QString>

namespace MediaShare {
namespace QuickShare {

// ---- Nearby Connections: OfflineFrame (offline_wire_formats.proto) ----

enum OfflineFrameType {
    OfflineConnectionRequest = 1,
    OfflineConnectionResponse = 2,
    OfflinePayloadTransfer = 3,
    OfflineBandwidthUpgrade = 4,
    OfflineKeepAlive = 5,
    OfflineDisconnection = 6
};

// Medium numbers (offline_wire_formats.proto) used in ConnectionRequest.mediums and upgrade paths.
enum NearbyMedium {
    MediumBluetooth = 2, MediumWifiHotspot = 3, MediumBle = 4, MediumWifiLan = 5,
    MediumWifiAware = 6, MediumWifiDirect = 8, MediumWebRtc = 9
};

// BandwidthUpgradeNegotiationFrame.event_type
enum UpgradeEvent {
    UpgradePathAvailable = 1, UpgradeLastWrite = 2, UpgradeSafeToClose = 3,
    UpgradeClientIntroduction = 4, UpgradeFailureEvent = 5, UpgradeClientIntroductionAck = 6
};

// One upgrade path offered by the peer (UpgradePathInfo). WIFI_DIRECT and WIFI_HOTSPOT: join
// ssid/password, then TCP to gateway:port. WIFI_LAN: TCP to gateway (an IPv4 address):port.
struct UpgradePath {
    int medium = 0;
    QString ssid;
    QString password;
    int port = 0;
    int frequency = 0;
    QString gateway;
    bool supportsDisablingEncryption = false;
    bool supportsClientIntroductionAck = false;
};

enum PayloadType { PayloadBytes = 1, PayloadFile = 2 };
enum { PayloadPacketData = 1, PayloadPacketControl = 2 };
enum { ChunkLast = 1 };
enum { ResponseAccept = 1, ResponseReject = 2 };

struct PayloadHeader {
    qint64 id = 0;
    int type = 0;
    qint64 totalSize = 0;
    QString fileName;
};

struct PayloadChunk {
    int flags = 0;
    qint64 offset = 0;
    QByteArray body;
};

struct OfflineFrame {
    int type = 0;
    // CONNECTION_REQUEST
    QString endpointId;
    QByteArray endpointInfo;
    QList<int> mediums;             // ConnectionRequest.mediums: what the requester can upgrade to
    // CONNECTION_RESPONSE
    int response = 0;
    // PAYLOAD_TRANSFER
    int packetType = 0;
    bool hasHeader = false;
    bool hasChunk = false;
    PayloadHeader header;
    PayloadChunk chunk;
    // KEEP_ALIVE
    bool ack = false;
    // BANDWIDTH_UPGRADE_NEGOTIATION
    int upgradeEvent = 0;
    bool hasPath = false;
    UpgradePath path;               // UPGRADE_PATH_AVAILABLE, UPGRADE_FAILURE (medium only)
    QString introEndpointId;        // CLIENT_INTRODUCTION
    bool introSupportsDisablingEncryption = false;   // CLIENT_INTRODUCTION field 2
};

bool decodeOfflineFrame(const QByteArray &data, OfflineFrame *out);

QByteArray encodeConnectionRequest(const QString &endpointId, const QString &endpointName,
                                   const QByteArray &endpointInfo, const QList<int> &mediums = QList<int>());
// Short text for logs, e.g. "3 hotspot, 8 wifi-direct".
QString mediumListText(const QList<int> &mediums);
QByteArray encodeConnectionResponse(bool accept);
QByteArray encodePayloadTransfer(const PayloadHeader &header, const PayloadChunk &chunk);
QByteArray encodeKeepAlive(bool ack);
QByteArray encodeUpgradePathAvailable(const UpgradePath &path);
QByteArray encodeUpgradeEvent(int event);       // LAST_WRITE_TO_PRIOR_CHANNEL, SAFE_TO_CLOSE_PRIOR_CHANNEL
QByteArray encodeClientIntroduction(const QString &endpointId, bool supportsDisablingEncryption);
QByteArray encodeClientIntroductionAck();
QByteArray encodeUpgradeFailure(int medium);
QByteArray encodeDisconnection();

// ---- Endpoint info (mDNS TXT "n" and ConnectionRequest.endpoint_info) ----

enum EndpointDeviceType { DeviceUnknown = 0, DevicePhone = 1, DeviceTablet = 2, DeviceLaptop = 3 };

QByteArray encodeEndpointInfo(const QString &name, int deviceType);
// Returns false if too short or malformed. hasName is false when the visibility bit hides it.
bool decodeEndpointInfo(const QByteArray &info, QString *name, int *deviceType, bool *hasName);

// ---- Quick Share frames (wire_format.proto) ----

enum SharingFrameType {
    SharingIntroduction = 1,
    SharingResponse = 2,
    SharingPairedKeyEncryption = 3,
    SharingPairedKeyResult = 4,
    SharingCancel = 6
};

enum SharingStatus {
    StatusUnknown = 0,
    StatusAccept = 1,
    StatusReject = 2,
    StatusNotEnoughSpace = 3,
    StatusUnsupportedAttachment = 4,
    StatusTimedOut = 5
};

enum PairedKeyStatus { PairedUnknown = 0, PairedSuccess = 1, PairedFail = 2, PairedUnable = 3 };

enum FileKind { FileUnknown = 0, FileImage = 1, FileVideo = 2, FileAndroidApp = 3, FileAudio = 4 };

struct SharedFile {
    QString name;
    int kind = FileUnknown;
    qint64 payloadId = 0;
    qint64 size = 0;
    QString mimeType;
    qint64 id = 0;
};

enum TextKind { TextUnknown = 0, TextPlain = 1, TextUrl = 2 };

struct SharedText {
    QString title;
    int kind = TextUnknown;
    qint64 payloadId = 0;
    qint64 size = 0;
    qint64 id = 0;
};

struct SharingFrame {
    int type = 0;
    QList<SharedFile> files;     // INTRODUCTION
    QList<SharedText> texts;     // INTRODUCTION: text and link attachments
    int otherCount = 0;          // INTRODUCTION: wifi credentials, apps, streams (unsupported)
    int status = 0;              // RESPONSE
    int pairedStatus = 0;        // PAIRED_KEY_RESULT
};

bool decodeSharingFrame(const QByteArray &data, SharingFrame *out);

QByteArray encodePairedKeyEncryption(const QByteArray &signedData, const QByteArray &secretIdHash);
QByteArray encodePairedKeyResult(int status);
QByteArray encodeIntroduction(const QList<SharedFile> &files, const QList<SharedText> &texts = QList<SharedText>());
QByteArray encodeSharingResponse(int status);
QByteArray encodeSharingCancel();

} // namespace QuickShare
} // namespace MediaShare
