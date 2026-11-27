#pragma once

// LocalSend protocol v2.2 (payload version "2.0") messages, written from the public
// protocol description.

#include "types.h"

#include <QJsonObject>
#include <QMap>
#include <QUrlQuery>

namespace MediaShare {
namespace LocalSend {

constexpr quint16 DefaultPort = 53317;
constexpr const char *MulticastGroup = "224.0.0.167";
constexpr const char *PayloadVersion = "2.0";
constexpr const char *ApiBase = "/api/localsend/v2";

// Body of UDP announcements and of POST /register (request and response).
struct DeviceInfo {
    QString alias;
    QString version = QLatin1String(PayloadVersion);
    QString deviceModel;
    QString deviceType;          // mobile, desktop, web, headless, server
    QString fingerprint;
    quint16 port = DefaultPort;
    QString protocol = QStringLiteral("https");
    bool download = false;
    bool announce = false;       // only meaningful in UDP announcements

    QJsonObject toJson() const;
    static bool fromJson(const QJsonObject &o, DeviceInfo *out);   // false if required fields missing
    QByteArray toBytes() const;
    static bool fromBytes(const QByteArray &b, DeviceInfo *out);
};

struct FileMeta {
    QString id;
    QString fileName;
    qint64 size = 0;
    QString fileType;            // MIME type
    QString sha256;              // optional
};

// Body of POST /prepare-upload.
struct PrepareUploadRequest {
    DeviceInfo info;
    QList<FileMeta> files;
    QByteArray toBytes() const;
    static bool fromBytes(const QByteArray &b, PrepareUploadRequest *out);
};

// 200 response of /prepare-upload: session id and one upload token per accepted file id.
struct PrepareUploadResponse {
    QString sessionId;
    QMap<QString, QString> tokens;
    QByteArray toBytes() const;
    static bool fromBytes(const QByteArray &b, PrepareUploadResponse *out);
};

// POST /upload?sessionId=&fileId=&token= with the raw file as body.
struct UploadQuery {
    QString sessionId;
    QString fileId;
    QString token;
    QUrlQuery toQuery() const;
};

// POST /cancel?sessionId=
QUrlQuery cancelQuery(const QString &sessionId);

// Optional PIN for /prepare-upload.
QUrlQuery prepareUploadQuery(const QString &pin);

} // namespace LocalSend
} // namespace MediaShare
