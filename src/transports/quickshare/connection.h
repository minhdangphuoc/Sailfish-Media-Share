#pragma once

// One Quick Share connection, in either role, over any byte stream (TCP socket today,
// RFCOMM later). Runs the whole protocol: Nearby Connections framing, UKEY2, SecureMessage,
// payload transfer and the sharing layer (paired key, introduction, response).
//
// Receiver (this device was connected to): ConnectionRequest, UKEY2 ClientInit, ServerInit,
//   ClientFinish, ConnectionResponse, PairedKey exchange, Introduction, user decision,
//   file / text payloads.
// Sender (this device connects): the mirror image.
//
// Conventions for the TransferSession objects it creates or uses:
//  - dynamic property "pairingCode": 4 digit code both devices show;
//  - receive: properties "savedPaths" (QStringList, same order as files(), empty until saved)
//    and "receivedTexts" (QVariantList of maps with kind, title, text);
//  - send: a FileItem whose mimeType is TextMimePlain or TextMimeUrl is sent as a text or
//    link attachment, with its name as the title and its path field holding the text itself.

#include "medium.h"
#include "messages.h"
#include "transfersession.h"
#include "ukey2.h"
#include "upgrade.h"
#include "filetransfer.h"

#include <QByteArray>
#include <QElapsedTimer>
#include <QHash>
#include <QPointer>
#include <QTcpSocket>
#include <QTimer>
#include <QVariantList>

#include <memory>

namespace MediaShare {
namespace QuickShare {

extern const char TextMimePlain[];   // "text/x-quickshare-text"
extern const char TextMimeUrl[];     // "text/x-quickshare-url"

struct ConnectionConfig {
    QString endpointId;              // our 4 character endpoint id
    QString deviceName;
    int deviceType = DevicePhone;
    QString saveDir;
    QString medium = QStringLiteral("lan");
    QString remoteAddress;
    NetworkJoiner *joiner = nullptr;                // sender: joins the Wi-Fi the peer offers. Not owned, may be null
    UpgradeProvider *upgradeProvider = nullptr;     // receiver: offers a Wi-Fi network. Not owned, may be null
    QList<int> requestMediums;           // sender: upgrade mediums announced in the ConnectionRequest (empty = Wi-Fi LAN)
    QObject *sessionParent = nullptr;    // parent for TransferSession objects created here
    qint64 maxTextBytes = 1024 * 1024;
    bool allowPlainUpgrade = true;       // Nearby P2P_POINT_TO_POINT: the upgraded link may carry plain frames
};

class Connection : public QObject
{
    Q_OBJECT
public:
    enum Role { Receiver, Sender };

    // The connection takes ownership of link.
    Connection(Role role, QIODevice *link, const ConnectionConfig &config, QObject *parent = nullptr);
    ~Connection() override;

    // Sender only: begin once the link is up. The session must be in Pending state.
    void startSend(TransferSession *session);
    void abort(const QString &reason);          // fail the session (if any) and close

    TransferSession *session() const { return m_session; }

signals:
    void incomingSession(MediaShare::TransferSession *session);   // receiver
    void pairingCode(MediaShare::TransferSession *session, const QString &code);
    void fileReceived(MediaShare::TransferSession *session, int index, const QString &path);
    void textReceived(MediaShare::TransferSession *session, int kind, const QString &title, const QString &text);
    void accepted();      // the transfer is under way (receiver accepted / we accepted)
    void closed();

private:
    enum Phase {
        RcvConnRequest, RcvClientInit, RcvClientFinish, RcvConnResponse,
        SndServerInit, SndConnResponse,
        Secure, Closing, Closed
    };

    struct RxFile {
        int index = 0;
        qint64 size = 0;
        std::shared_ptr<FileSink> sink;
        bool done = false;
    };
    struct RxText {
        int index = 0;
        int kind = TextPlain;
        QString title;
        qint64 size = 0;
        bool done = false;
    };
    struct TxItem {
        bool isText = false;
        int index = 0;               // index into session files
        qint64 payloadId = 0;
        qint64 size = 0;
        QString path;                // file path, or the text itself
    };

public slots:
    void onReadyRead();
private:
    void onBytesWritten();
    void onLinkConnected();
    void onLinkClosed();
    void attachLink(QIODevice *dev);
    void readDevice(QIODevice *dev);
    void processFrames();
    void handleFrame(const QByteArray &frame);
    void handleSecure(const QByteArray &frame);
    void handleOffline(const OfflineFrame &f, const QByteArray &plain);
    void handlePayloadTransfer(const OfflineFrame &f);
    void handleBytesPayload(qint64 id, const QByteArray &data);
    void handleSharing(const SharingFrame &f);
    void handleFileChunk(const OfflineFrame &f);
    void handleIntroduction(const SharingFrame &f);
    void handleResponse(const SharingFrame &f);

    // handshake
    void handleReceiverHandshake(const QByteArray &frame);
    void handleSenderHandshake(const QByteArray &frame);
    int takeConnectionResponse(const QByteArray &frame, bool *wasPlain);
    void becomeSecure(bool replyPlain);

    // sending
    void sendFrame(const QByteArray &data);
    void writeFrame(QIODevice *dev, const QByteArray &data);
    void sendSecure(const QByteArray &offlineFrame);
    void writeSecure(QIODevice *dev, const QByteArray &offlineFrame);
    void sendBytesPayload(qint64 id, const QByteArray &data);
    void sendSharing(const QByteArray &sharingFrame);
    void sendIntroductionIfReady();
    void pumpSend();
    void finishSend();

    void onAccepted();
    void onSessionState(TransferSession::State s);
    void onSessionCancelRequested();
    void maybeComplete();
    void fail(const QString &reason, int ukeyAlert = 0);

    // bandwidth upgrade (BwuManager)
    void handleUpgrade(const OfflineFrame &f);
    void offerUpgrade();
    void onIncomingSocket(QTcpSocket *sock);
    void startJoin(const UpgradePath &path);
    void connectUp(const UpgradePath &path);
    void onUpConnected();
    void processUpFrames();
    void handleUpFrame(const QByteArray &frame);
    void switchWrite();
    void sendSafeToClose();
    void checkSwitchDone();
    void finishSwitch(const QString &why, bool forced);
    void releaseHeld();
    void uplog(const QString &text);
    void logf(const char *what, const QString &detail);
    QString stamp() const;
    int linkIndex(QIODevice *dev) const;
    QString linkName(QIODevice *dev) const;
    void logTimes();
    void retireOld(QIODevice *old);
    void onRetireRead();
    void closeRetiring(const QString &why);
    void onPriorClosed();
    void sendOffer(int medium);
    void onOfferReady(const UpgradePath &path);
    void onOfferFailed(const QString &reason);
    void stopProvider();
    void fallback(const QString &reason);
    void abortUpgrade(const QString &reason);
    void dropUpSocket();
    void leaveJoiner();
    void endUpgrade();
    void onUpTimeout();
    void closeLink();
    void resetIdle();
    bool onBluetooth() const;
    static qint64 kernelQueue(QIODevice *dev);
    QString saveDir() const { return m_cfg.saveDir; }
    static qint64 randomPayloadId();

    Role m_role;
    QIODevice *m_link;
    ConnectionConfig m_cfg;
    Phase m_phase;
    QByteArray m_in;
    Ukey2 m_ukey;
    SecureChannel m_channel;
    QString m_code;

    // peer
    QString m_peerEndpointId;
    QString m_peerName;
    int m_peerType = DeviceUnknown;
    QByteArray m_ourEndpointInfo;

    QPointer<TransferSession> m_session;
    bool m_sentPairedKey = false;
    bool m_sentPairedResult = false;
    bool m_gotPairedResult = false;
    bool m_introSent = false;
    bool m_accepted = false;
    bool m_finishing = false;

    // receive
    QHash<qint64, RxFile> m_rxFiles;
    QHash<qint64, RxText> m_rxTexts;
    QHash<qint64, QByteArray> m_bytesBuf;
    QHash<qint64, QByteArray> m_textBuf;
    QStringList m_savedPaths;
    QVariantList m_receivedTexts;

    // send
    QList<TxItem> m_tx;
    int m_txPos = 0;
    std::unique_ptr<FileSource> m_txFile;
    qint64 m_txOffset = 0;
    bool m_allQueued = false;
    bool m_holdPayload = false;         // sender on Bluetooth: payload waits for an upgrade offer
    QTimer m_holdTimer;
    QTimer m_progressTimer;
    QElapsedTimer m_clock;              // since the Connection was created
    qint64 m_acceptMs = -1, m_queuedMs = 0;
    qint64 m_payQueued = 0;             // file bytes handed to the link
    qint64 m_written[2] = {0, 0};       // bytesWritten totals: [0] the original link, [1] the upgraded one
    qint64 m_payStart[2] = {-1, -1}, m_payEnd[2] = {-1, -1};
    int m_clearKeepAlives = 0;

    // bandwidth upgrade
    enum UpState { UpNone, UpOffering, UpOffered, UpJoining, UpConnecting, UpIntro, UpSwitching, UpDone };
    UpState m_upState = UpNone;
    UpgradePath m_upPath;               // responder: the offer being followed
    QTcpSocket *m_up = nullptr;         // the new socket until the write switch
    QIODevice *m_prior = nullptr;       // the old link between the write switch and its closing
    QByteArray m_upIn;                  // bytes from the new socket not yet processed
    bool m_upgrading = false;           // payload data is paused
    bool m_holdWrites = false;          // outgoing frames wait until SAFE_TO_CLOSE is written
    QList<QByteArray> m_held;
    bool m_peerLastWrite = false;
    bool m_peerSafe = false;
    bool m_sentSafe = false;
    bool m_joinStarted = false;
    bool m_upOffered = false;           // initiator: an offer is outstanding
    QMetaObject::Connection m_joinedConn, m_joinFailedConn, m_incomingConn;
    QMetaObject::Connection m_readyConn, m_offerFailedConn;
    QList<int> m_peerMediums;           // receiver: ConnectionRequest.mediums
    qint64 m_totalBytes = 0;            // receiver: total size from the introduction
    UpgradePath m_offer;                // initiator: the group being offered
    bool m_triedHotspot = false;
    QIODevice *m_retiring = nullptr;    // the old link after the switch, while it is being closed
    QByteArray m_retireIn;
    QTimer m_retireTimer;
    QElapsedTimer m_upClock;
    QIODevice *m_oldLink = nullptr;     // the original link, only compared, never dereferenced
    qint64 m_oldTx = 0, m_oldRx = 0, m_newTx = 0, m_newRx = 0;
    bool m_drainedLogged = false;
    bool m_newPlain = false;            // negotiated: the upgraded link carries plain OfflineFrames
    qint64 m_drainedMs = -1;            // sender: when the kernel send queue first emptied after the last chunk

    QTimer m_idle;
    QTimer m_keepAlive;
    QTimer m_connectTimeout;
    QTimer m_closeTimeout;
    QTimer m_upTimer;           // one step of the upgrade
    QTimer m_drainTimeout;      // sender: all queued, waiting for the receiver to close
};

} // namespace QuickShare
} // namespace MediaShare
