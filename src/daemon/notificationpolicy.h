#pragma once

#include <QCoreApplication>
#include <QHash>
#include <QList>
#include <QString>
#include <QVariantMap>

// The file list of a transfer map (aa{sv} on the bus).
Q_DECLARE_METATYPE(QList<QVariantMap>)

namespace MediaShare {

// The text for an id of the media-share catalogue (id based, the same one the app uses).
// english is used when no catalogue is loaded or it lacks the id, so an id is never shown;
// it holds the plural form when n is given ("%n" is then replaced by the number).
QString trId(const char *id, const char *english, int n = -1);

struct NotificationAction
{
    enum Target { Accept, Decline, Cancel, Retry, OpenTransfer, OpenFile };
    QString name;       // "accept", "decline", "cancel", "retry", "show", "default" (tap)
    QString label;      // button text; empty for "default"
    Target target = OpenTransfer;
    QString argument;   // transfer id; file URL for OpenFile
};

// What one transfer's notification shows right now. A later publish for the same
// transfer id replaces the earlier one in place.
struct NotificationSpec
{
    enum Kind { Request, Progress, Result };
    enum Urgency { Low, Normal, Critical };

    QString transferId;
    Kind kind = Request;
    Urgency urgency = Normal;
    QString summary;
    QString body;
    bool preview = false;       // pop-up and sound; false = entry in the events view only
    bool hasProgress = false;
    double progress = 0;        // 0..1, negative = total unknown (indeterminate)
    bool failure = false;       // Result only: failed, declined or missed
    QList<NotificationAction> actions;
};

class NotificationSink
{
public:
    virtual ~NotificationSink() {}
    virtual void publish(const NotificationSpec &spec) = 0;
    virtual void close(const QString &transferId) = 0;
    // The transfer is gone from the daemon; what is shown for it stays.
    virtual void forget(const QString &transferId) = 0;
    // Remove request and progress notifications a previous run left behind.
    virtual void purgeStale() = 0;
};

// Decides what is shown outside the app for each transfer, from the transfer maps of
// docs/dbus-api.md: the request, then progress, then one result, all under one
// notification per transfer id. No timers and no clock: the caller passes the time and
// calls update() on every change and once a second while a transfer is unfinished.
class NotificationPolicy
{
public:
    static const int ProgressIntervalMs = 1000;   // at most one progress update per second

    explicit NotificationPolicy(NotificationSink *sink);

    void start();                                   // daemon start: purge leftovers
    void update(const QVariantMap &transfer, qint64 nowMs);
    void dismiss(const QString &transferId);        // close whatever is shown for it
    void forget(const QString &transferId);         // the daemon dropped the transfer
    void shutdown();                                // daemon exit: close requests and progress
    // A UI is the foreground application: "Sent" is then published without a pop-up.
    void setUiActive(bool active) { m_uiActive = active; }

    // Two waiting requests with the same key are the same offer arriving twice.
    static QString requestKey(const QVariantMap &transfer);

    // The "files" of a transfer map, whichever list type holds them.
    static QList<QVariantMap> files(const QVariantMap &transfer);
    static QString formatBytes(qint64 bytes);
    static QString formatEta(qint64 seconds);
    static QString reasonText(const QString &errorCode, const QString &peerName,
                              const QString &error);

private:
    enum Shown { Nothing, Request, Progress, Final };
    struct Entry {
        Shown shown = Nothing;
        QString key;            // what the last progress publish showed
        QString phase;
        QString requestKey;
        qint64 publishedMs = 0;
        bool duplicate = false; // a request that was not announced: its twin was
    };

    NotificationSpec requestSpec(const QVariantMap &t) const;
    NotificationSpec progressSpec(const QVariantMap &t) const;
    NotificationSpec resultSpec(const QVariantMap &t) const;
    bool duplicateWaiting(const QString &id, const QString &key) const;

    NotificationSink *m_sink;
    QHash<QString, Entry> m_entries;
    bool m_uiActive = false;
};

} // namespace MediaShare
