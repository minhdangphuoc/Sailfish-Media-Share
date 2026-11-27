#include "messages.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QtMath>

namespace MediaShare {
namespace LocalSend {

QJsonObject DeviceInfo::toJson() const
{
    QJsonObject o;
    o[QStringLiteral("alias")] = alias;
    o[QStringLiteral("version")] = version;
    if (!deviceModel.isEmpty())
        o[QStringLiteral("deviceModel")] = deviceModel;
    if (!deviceType.isEmpty())
        o[QStringLiteral("deviceType")] = deviceType;
    o[QStringLiteral("fingerprint")] = fingerprint;
    o[QStringLiteral("port")] = int(port);
    o[QStringLiteral("protocol")] = protocol;
    o[QStringLiteral("download")] = download;
    o[QStringLiteral("announce")] = announce;
    return o;
}

bool DeviceInfo::fromJson(const QJsonObject &o, DeviceInfo *out)
{
    if (!out)
        return false;
    DeviceInfo d;
    d.alias = o.value(QStringLiteral("alias")).toString();
    d.fingerprint = o.value(QStringLiteral("fingerprint")).toString();
    if (d.alias.isEmpty() || d.fingerprint.isEmpty())
        return false;
    d.version = o.value(QStringLiteral("version")).toString(d.version);
    d.deviceModel = o.value(QStringLiteral("deviceModel")).toString();
    d.deviceType = o.value(QStringLiteral("deviceType")).toString();
    const QJsonValue portValue = o.value(QStringLiteral("port"));
    const double port = portValue.isUndefined() ? double(DefaultPort) : portValue.toDouble(-1);
    if (port < 1 || port > 65535 || qFloor(port) != port)
        return false;
    d.port = quint16(port);
    d.protocol = o.value(QStringLiteral("protocol")).toString(d.protocol);
    d.download = o.value(QStringLiteral("download")).toBool(false);
    d.announce = o.value(QStringLiteral("announce")).toBool(false);
    *out = d;
    return true;
}

QByteArray DeviceInfo::toBytes() const
{
    return QJsonDocument(toJson()).toJson(QJsonDocument::Compact);
}

bool DeviceInfo::fromBytes(const QByteArray &b, DeviceInfo *out)
{
    QJsonParseError err;
    QJsonDocument doc = QJsonDocument::fromJson(b, &err);
    return err.error == QJsonParseError::NoError && doc.isObject() && fromJson(doc.object(), out);
}

QByteArray PrepareUploadRequest::toBytes() const
{
    QJsonObject fs;
    for (const FileMeta &f : files) {
        QJsonObject o;
        o[QStringLiteral("id")] = f.id;
        o[QStringLiteral("fileName")] = f.fileName;
        o[QStringLiteral("size")] = double(f.size);   // JSON numbers are doubles; exact below 2^53
        o[QStringLiteral("fileType")] = f.fileType;
        if (!f.sha256.isEmpty())
            o[QStringLiteral("sha256")] = f.sha256;
        fs[f.id] = o;
    }
    QJsonObject root;
    root[QStringLiteral("info")] = info.toJson();
    root[QStringLiteral("files")] = fs;
    return QJsonDocument(root).toJson(QJsonDocument::Compact);
}

bool PrepareUploadRequest::fromBytes(const QByteArray &b, PrepareUploadRequest *out)
{
    QJsonDocument doc = QJsonDocument::fromJson(b);
    if (!doc.isObject())
        return false;
    PrepareUploadRequest r;
    QJsonObject root = doc.object();
    if (!DeviceInfo::fromJson(root.value(QStringLiteral("info")).toObject(), &r.info))
        return false;
    const QJsonObject fs = root.value(QStringLiteral("files")).toObject();
    for (auto it = fs.begin(); it != fs.end(); ++it) {
        const QJsonObject o = it.value().toObject();
        FileMeta f;
        f.id = o.value(QStringLiteral("id")).toString();
        f.fileName = o.value(QStringLiteral("fileName")).toString();
        f.size = qint64(o.value(QStringLiteral("size")).toDouble(-1));
        f.fileType = o.value(QStringLiteral("fileType")).toString();
        f.sha256 = o.value(QStringLiteral("sha256")).toString();
        if (f.id.isEmpty() || f.fileName.isEmpty() || f.size < 0)
            return false;
        r.files << f;
    }
    *out = r;
    return true;
}

QByteArray PrepareUploadResponse::toBytes() const
{
    QJsonObject ts;
    for (auto it = tokens.begin(); it != tokens.end(); ++it)
        ts[it.key()] = it.value();
    QJsonObject root;
    root[QStringLiteral("sessionId")] = sessionId;
    root[QStringLiteral("files")] = ts;
    return QJsonDocument(root).toJson(QJsonDocument::Compact);
}

bool PrepareUploadResponse::fromBytes(const QByteArray &b, PrepareUploadResponse *out)
{
    QJsonDocument doc = QJsonDocument::fromJson(b);
    if (!doc.isObject())
        return false;
    PrepareUploadResponse r;
    r.sessionId = doc.object().value(QStringLiteral("sessionId")).toString();
    const QJsonObject ts = doc.object().value(QStringLiteral("files")).toObject();
    for (auto it = ts.begin(); it != ts.end(); ++it)
        r.tokens.insert(it.key(), it.value().toString());
    if (r.sessionId.isEmpty())
        return false;
    *out = r;
    return true;
}

QUrlQuery UploadQuery::toQuery() const
{
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("sessionId"), sessionId);
    q.addQueryItem(QStringLiteral("fileId"), fileId);
    q.addQueryItem(QStringLiteral("token"), token);
    return q;
}

QUrlQuery cancelQuery(const QString &sessionId)
{
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("sessionId"), sessionId);
    return q;
}

QUrlQuery prepareUploadQuery(const QString &pin)
{
    QUrlQuery q;
    if (!pin.isEmpty())
        q.addQueryItem(QStringLiteral("pin"), pin);
    return q;
}

} // namespace LocalSend
} // namespace MediaShare
