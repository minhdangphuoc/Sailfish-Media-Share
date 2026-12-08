#include "mediasharelink.h"

#include <QDBusArgument>
#include <QDBusError>
#include <QDBusMessage>
#include <QDBusPendingCall>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDirIterator>
#include <QFileInfo>
#include <QUrl>

namespace {

const QString DaemonService = QStringLiteral("org.mediashare.MediaShare");
const QString DaemonPath = QStringLiteral("/org/mediashare/MediaShare");
const QString DaemonInterface = QStringLiteral("org.mediashare.MediaShare1");

// A folder with more files than this is not expanded any further: listing it would block the
// sheet, and the daemon takes the files as one flat list.
const int MaxFiles = 2000;

QString nextConnectionName()
{
    static int counter = 0;
    return QStringLiteral("mediashare-share-%1").arg(++counter);
}

// aa{sv} reply -> list of maps for QML.
QVariantList mapList(const QDBusMessage &reply)
{
    QVariantList out;
    if (reply.arguments().isEmpty())
        return out;
    const QList<QVariantMap> maps = qdbus_cast<QList<QVariantMap>>(reply.arguments().first());
    for (const QVariantMap &map : maps)
        out << QVariant(map);
    return out;
}

struct Inspection
{
    QStringList files;
    QVariantList contents;
    QStringList texts;
    QStringList names;
    qint64 totalSize = 0;
    bool sizeKnown = true;
    bool tooMany = false;
    int skipped = 0;
};

void addFile(const QString &path, Inspection &r, bool named)
{
    const QFileInfo info(path);
    if (r.files.count() >= MaxFiles) {
        r.tooMany = true;
        return;
    }
    r.files << (info.exists() ? info.absoluteFilePath() : path);
    if (named)
        r.names << info.fileName();
    // A file this process cannot see may still be readable by the daemon; its size is unknown.
    if (info.isFile())
        r.totalSize += info.size();
    else
        r.sizeKnown = false;
}

void addPath(const QString &path, Inspection &r)
{
    const QFileInfo info(path);
    if (!info.isDir()) {
        addFile(path, r, true);
        return;
    }
    r.names << info.fileName();
    QStringList inside;
    QDirIterator it(info.absoluteFilePath(), QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        inside << it.next();
        if (inside.count() > MaxFiles) {
            r.tooMany = true;
            return;
        }
    }
    inside.sort();
    for (const QString &file : inside)
        addFile(file, r, false);
}

// A string resource: a local path, a file URL, or else a link or plain text.
void addLocation(const QString &value, Inspection &r)
{
    if (value.startsWith(QLatin1String("file://")))
        addPath(QUrl(value).toLocalFile(), r);
    else if (value.startsWith(QLatin1Char('/')))
        addPath(value, r);
    else if (!value.trimmed().isEmpty())
        r.texts << value;
    else
        ++r.skipped;
}

// A content resource, for example { type: "text/x-url", status: <link>, linkTitle: ... } from the
// browser, { data: <text>, type: "text/plain" } from Notes or { data, name: "x.vcf", type } for a
// contact.
void addContent(const QVariantMap &map, Inspection &r)
{
    const QString data = map.value(QStringLiteral("data")).toString();
    const QString link = map.value(QStringLiteral("status")).toString();
    const QString name = map.value(QStringLiteral("name")).toString();
    const QString type = map.value(QStringLiteral("type")).toString();

    if (data.isEmpty()) {
        if (link.trimmed().isEmpty())
            ++r.skipped;
        else
            r.texts << link;
        return;
    }
    if (name.isEmpty() || type == QLatin1String("text/plain")) {
        r.texts << data;
        return;
    }
    r.contents << QVariant(map);
    r.names << name;
    r.totalSize += data.toUtf8().size();
}

} // namespace

MediaShareDaemonSession::MediaShareDaemonSession(QObject *parent)
    : QObject(parent)
    , m_connectionName(nextConnectionName())
    , m_connection(QDBusConnection::connectToBus(QDBusConnection::SessionBus, m_connectionName))
{
}

MediaShareDaemonSession::~MediaShareDaemonSession()
{
    // The pending calls point at the connection, so they go first. Leaving the bus is what tells
    // the daemon that this client is gone.
    qDeleteAll(findChildren<QDBusPendingCallWatcher *>());
    QDBusConnection::disconnectFromBus(m_connectionName);
}

QDBusPendingCallWatcher *MediaShareDaemonSession::call(const QString &method, const QVariantList &arguments)
{
    QDBusMessage message = QDBusMessage::createMethodCall(DaemonService, DaemonPath, DaemonInterface, method);
    message.setArguments(arguments);
    return new QDBusPendingCallWatcher(m_connection.asyncCall(message), this);
}

// The first GetPeers also starts the daemon (D-Bus activation) and makes it run discovery.
void MediaShareDaemonSession::refresh()
{
    if (m_released || m_refreshPending)
        return;
    m_refreshPending = true;
    if (!m_uiActiveSent) {
        m_uiActiveSent = true;
        call(QStringLiteral("SetUiActive"), { true });
    }
    QDBusPendingCallWatcher *peers = call(QStringLiteral("GetPeers"));
    connect(peers, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        const QDBusMessage reply = w->reply();
        if (m_released) {
            m_refreshPending = false;
            return;
        }
        if (reply.type() != QDBusMessage::ReplyMessage) {
            m_refreshPending = false;
            emit refreshFailed(reply.errorName(), reply.errorMessage());
            return;
        }
        emit peersReceived(mapList(reply));

        QDBusPendingCallWatcher *protocols = call(QStringLiteral("GetProtocols"));
        connect(protocols, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *w) {
            w->deleteLater();
            const QDBusMessage reply = w->reply();
            m_refreshPending = false;
            if (m_released)
                return;
            if (reply.type() != QDBusMessage::ReplyMessage)
                emit refreshFailed(reply.errorName(), reply.errorMessage());
            else
                emit protocolsReceived(mapList(reply));
        });
    });
}

bool MediaShareDaemonSession::send(const QString &method, const QString &peerId, const QVariantList &arguments)
{
    // One send per session: a second tap while the first is on its way, or after it started, is
    // refused here even if the QML let it through.
    if (m_released || busy() || !m_transferId.isEmpty())
        return false;
    m_sendPending = true;
    m_cancelRequested = false;
    QDBusPendingCallWatcher *watcher = call(method, QVariantList() << peerId << arguments);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        const QDBusPendingReply<QString> reply = *w;
        m_sendPending = false;
        if (reply.isError() || reply.value().isEmpty()) {
            const bool cancelled = m_cancelRequested;
            m_cancelRequested = false;
            if (cancelled)
                emit cancelFinished(true, QString(), QString());   // nothing was started
            else
                emit sendFailed(reply.error().name(), reply.error().message());
        } else {
            m_transferId = reply.value();
            // Cancel was pressed before the daemon returned the id: cancel now that it is known.
            if (m_cancelRequested)
                sendCancel();
            else
                emit sendStarted(m_transferId);
        }
        finishIfReleased();
    });
    return true;
}

void MediaShareDaemonSession::cancel()
{
    if (m_cancelPending)
        return;
    if (m_sendPending) {
        m_cancelRequested = true;
        return;
    }
    if (m_transferId.isEmpty()) {
        emit cancelFinished(true, QString(), QString());
        return;
    }
    sendCancel();
}

void MediaShareDaemonSession::sendCancel()
{
    m_cancelRequested = false;
    m_cancelPending = true;
    QDBusPendingCallWatcher *watcher = call(QStringLiteral("Cancel"), QVariantList() << m_transferId);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        const QDBusPendingReply<> reply = *w;
        m_cancelPending = false;
        // Whatever the answer, this session no longer follows that transfer.
        m_transferId.clear();
        if (reply.isError())
            emit cancelFinished(false, reply.error().name(), reply.error().message());
        else
            emit cancelFinished(true, QString(), QString());
        finishIfReleased();
    });
}

void MediaShareDaemonSession::release()
{
    m_released = true;
    if (m_uiActiveSent) {
        m_uiActiveSent = false;
        call(QStringLiteral("SetUiActive"), { false });
    }
    finishIfReleased();
}

void MediaShareDaemonSession::resume()
{
    m_released = false;
}

void MediaShareDaemonSession::finishIfReleased()
{
    if (m_released && !busy())
        deleteLater();
}

MediaShareLink::MediaShareLink(QObject *parent)
    : QObject(parent)
{
}

MediaShareLink::~MediaShareLink()
{
    if (m_session)
        m_session->release();
}

void MediaShareLink::setActive(bool active)
{
    if (m_active == active)
        return;
    m_active = active;
    if (!active && m_session)
        m_session->release();
    emit activeChanged();
}

MediaShareDaemonSession *MediaShareLink::session()
{
    if (!m_active)
        return nullptr;
    if (m_session && m_session->released()) {
        if (m_session->busy()) {
            // Hidden and shown again while a Send or Cancel was on its way: keep following it.
            m_session->resume();
        } else {
            m_session->disconnect(this);
            m_session = nullptr;
        }
    }
    if (!m_session) {
        m_session = new MediaShareDaemonSession;
        connect(m_session.data(), &MediaShareDaemonSession::peersReceived, this, &MediaShareLink::peersReceived);
        connect(m_session.data(), &MediaShareDaemonSession::protocolsReceived, this, &MediaShareLink::protocolsReceived);
        connect(m_session.data(), &MediaShareDaemonSession::refreshFailed, this, &MediaShareLink::refreshFailed);
        connect(m_session.data(), &MediaShareDaemonSession::sendStarted, this, &MediaShareLink::sendStarted);
        connect(m_session.data(), &MediaShareDaemonSession::sendFailed, this, &MediaShareLink::sendFailed);
        connect(m_session.data(), &MediaShareDaemonSession::cancelFinished, this, &MediaShareLink::cancelFinished);
    }
    return m_session;
}

QVariantMap MediaShareLink::inspect(const QVariantList &resources) const
{
    Inspection r;
    for (const QVariant &resource : resources) {
        if (resource.type() == QVariant::Map) {
            const QVariantMap map = resource.toMap();
            const QString filePath = map.value(QStringLiteral("filePath")).toString();
            if (!filePath.isEmpty())
                addLocation(filePath, r);
            else
                addContent(map, r);
        } else {
            addLocation(resource.toString(), r);
        }
    }

    const QString text = r.texts.join(QLatin1Char('\n'));
    QVariantMap out;
    out[QStringLiteral("files")] = r.files;
    out[QStringLiteral("contents")] = r.contents;
    out[QStringLiteral("text")] = text;
    out[QStringLiteral("names")] = r.names;
    out[QStringLiteral("count")] = r.files.count() + r.contents.count() + (text.isEmpty() ? 0 : 1);
    out[QStringLiteral("totalSize")] = double(r.totalSize);
    out[QStringLiteral("sizeKnown")] = r.sizeKnown;
    out[QStringLiteral("tooMany")] = r.tooMany;
    out[QStringLiteral("skipped")] = r.skipped;
    return out;
}

void MediaShareLink::refresh()
{
    if (MediaShareDaemonSession *s = session())
        s->refresh();
}

bool MediaShareLink::send(const QString &peerId, const QStringList &files)
{
    MediaShareDaemonSession *s = session();
    // Send(peerId, files, transportId): "" lets the daemon pick the preferred protocol.
    return s && s->send(QStringLiteral("Send"), peerId, QVariantList() << QVariant(files) << QString());
}

bool MediaShareLink::sendText(const QString &peerId, const QString &text)
{
    MediaShareDaemonSession *s = session();
    return s && s->send(QStringLiteral("SendText"), peerId, QVariantList() << text);
}

void MediaShareLink::cancel()
{
    // Also reaches a session that was released while its Send was still on its way.
    if (m_session)
        m_session->cancel();
    else
        emit cancelFinished(true, QString(), QString());
}
