#include "notificationpolicy.h"

#include <QUrl>

namespace MediaShare {

QString trId(const char *id, const char *english, int n)
{
    const QString text = qtTrId(id, n);
    if (text != QLatin1String(id))
        return text;
    QString fallback = QString::fromUtf8(english);
    if (n >= 0)
        fallback.replace(QLatin1String("%n"), QString::number(n));
    return fallback;
}

namespace {

const QChar Dot(0x00b7);        // middle dot between the parts of a body line
const QChar Ellipsis(0x2026);

QString sep() { return QStringLiteral(" %1 ").arg(Dot); }

NotificationAction action(const char *name, const QString &label, NotificationAction::Target target,
                          const QString &argument)
{
    NotificationAction a;
    a.name = QString::fromLatin1(name);
    a.label = label;
    a.target = target;
    a.argument = argument;
    return a;
}

int percent(const QVariantMap &t)
{
    const qint64 total = t.value(QStringLiteral("totalSize")).toLongLong();
    const qint64 done = t.value(QStringLiteral("totalDone")).toLongLong();
    if (total <= 0)
        return -1;
    // 100 % is for a finished transfer only.
    return int(qBound<qint64>(0, done * 100 / total, 99));
}

} // namespace

NotificationPolicy::NotificationPolicy(NotificationSink *sink) : m_sink(sink) {}

void NotificationPolicy::start()
{
    m_sink->purgeStale();
}

QList<QVariantMap> NotificationPolicy::files(const QVariantMap &t)
{
    const QVariant v = t.value(QStringLiteral("files"));
    if (v.userType() == qMetaTypeId<QList<QVariantMap>>())
        return v.value<QList<QVariantMap>>();
    QList<QVariantMap> out;
    for (const QVariant &f : v.toList())
        out << f.toMap();
    return out;
}

QString NotificationPolicy::requestKey(const QVariantMap &t)
{
    QString key = t.value(QStringLiteral("protocol")).toString() + QLatin1Char('\n')
                  + t.value(QStringLiteral("peerName")).toString();
    for (const QVariantMap &f : NotificationPolicy::files(t))
        key += QStringLiteral("\n%1/%2").arg(f.value(QStringLiteral("name")).toString())
                   .arg(f.value(QStringLiteral("size")).toLongLong());
    return key;
}

QString NotificationPolicy::formatBytes(qint64 bytes)
{
    if (bytes < 1024)
        return trId("media_share-no-size_b", "%1 B").arg(bytes);
    if (bytes < 1024 * 1024)
        return trId("media_share-no-size_kb", "%1 kB").arg(bytes / 1024);
    if (bytes < 1024LL * 1024 * 1024)
        return trId("media_share-no-size_mb", "%1 MB").arg(bytes / 1048576.0, 0, 'f', 1);
    return trId("media_share-no-size_gb", "%1 GB").arg(bytes / 1073741824.0, 0, 'f', 2);
}

QString NotificationPolicy::formatEta(qint64 seconds)
{
    if (seconds < 0)
        return QString();
    if (seconds < 10)
        return trId("media_share-no-eta_soon", "a few seconds left");
    if (seconds < 60)
        return trId("media_share-no-eta_seconds", "about %1 s left").arg((seconds + 5) / 10 * 10);
    if (seconds < 3600)
        return trId("media_share-no-eta_minutes", "about %1 min left").arg((seconds + 30) / 60);
    const qint64 minutes = (seconds + 30) / 60;
    return trId("media_share-no-eta_hours_minutes", "about %1 h %2 min left")
            .arg(minutes / 60).arg(minutes % 60);
}

QString NotificationPolicy::reasonText(const QString &code, const QString &peer, const QString &error)
{
    if (code == QLatin1String("not-answered"))
        return trId("media_share-no-reason_not_answered", "The request was not answered in time");
    if (code == QLatin1String("no-answer-from-peer"))
        return trId("media_share-no-reason_no_answer_from_peer", "%1 did not answer").arg(peer);
    if (code == QLatin1String("declined-by-peer"))
        return trId("media_share-no-reason_declined_by_peer", "%1 declined").arg(peer);
    if (code == QLatin1String("cancelled-by-peer"))
        return trId("media_share-no-reason_cancelled_by_peer", "%1 cancelled the transfer").arg(peer);
    if (code == QLatin1String("link-lost"))
        return trId("media_share-no-reason_link_lost", "The connection to %1 was lost").arg(peer);
    if (code == QLatin1String("peer-unreachable"))
        return trId("media_share-no-reason_peer_unreachable", "%1 could not be reached").arg(peer);
    if (code == QLatin1String("peer-busy"))
        return trId("media_share-no-reason_peer_busy", "%1 is busy with another transfer").arg(peer);
    if (code == QLatin1String("pin-required"))
        return trId("media_share-no-reason_pin_required", "%1 asks for a PIN, or the PIN is wrong")
                .arg(peer);
    if (code == QLatin1String("no-space"))
        return trId("media_share-no-reason_no_space", "Not enough storage space");
    if (code == QLatin1String("write-failed"))
        return trId("media_share-no-reason_write_failed", "The file could not be saved");
    if (code == QLatin1String("file-unreadable"))
        return trId("media_share-no-reason_file_unreadable", "The file could not be read");
    if (code == QLatin1String("checksum"))
        return trId("media_share-no-reason_checksum", "The file arrived damaged");
    if (code == QLatin1String("service-stopped"))
        return trId("media_share-no-reason_service_stopped", "The connection was switched off");
    return error.isEmpty() ? trId("media_share-no-reason_failed", "The transfer failed") : error;
}

// "IMG_1.jpg, IMG_2.jpg and 1 more" + size when it is known.
static QString fileLine(const QVariantMap &t, bool withSize)
{
    const QList<QVariantMap> files = NotificationPolicy::files(t);
    QStringList names;
    for (int i = 0; i < files.size() && i < 2; ++i)
        names << files[i].value(QStringLiteral("name")).toString();
    QString line = names.join(QStringLiteral(", "));
    if (files.size() > 2)
        line = trId("media_share-no-files_and_more", "%1 and %n more", files.size() - 2).arg(line);
    const qint64 total = t.value(QStringLiteral("totalSize")).toLongLong();
    if (withSize && total > 0)
        line += (line.isEmpty() ? QString() : sep()) + NotificationPolicy::formatBytes(total);
    return line;
}

NotificationSpec NotificationPolicy::requestSpec(const QVariantMap &t) const
{
    const QString id = t.value(QStringLiteral("id")).toString();
    const QString peer = t.value(QStringLiteral("peerName")).toString();
    const int count = NotificationPolicy::files(t).size();
    NotificationSpec n;
    n.transferId = id;
    n.kind = NotificationSpec::Request;
    // Shown over other apps and on the lock screen; the accept window is short.
    n.urgency = NotificationSpec::Critical;
    n.preview = true;
    // The sender's name comes first: it is the part that is never cut.
    if (t.value(QStringLiteral("kind")).toString() == QLatin1String("text"))
        n.summary = trId("media_share-no-request_message", "%1 wants to send you a message").arg(peer);
    else if (count == 1)
        n.summary = trId("media_share-no-request_file", "%1 wants to send you a file").arg(peer);
    else
        n.summary = trId("media_share-no-request_files", "%1 wants to send you %n files", count).arg(peer);
    n.body = fileLine(t, true);
    // Decline first, Accept second: the order on screen.
    n.actions << action("decline", trId("media_share-no-action_decline", "Decline"),
                        NotificationAction::Decline, id)
              << action("accept", trId("media_share-no-action_accept", "Accept"),
                        NotificationAction::Accept, id)
              << action("default", QString(), NotificationAction::OpenTransfer, id);
    return n;
}

NotificationSpec NotificationPolicy::progressSpec(const QVariantMap &t) const
{
    const QString id = t.value(QStringLiteral("id")).toString();
    const QString peer = t.value(QStringLiteral("peerName")).toString();
    const QString phase = t.value(QStringLiteral("phase")).toString();
    const bool send = t.value(QStringLiteral("direction")).toString() == QLatin1String("send");
    const qint64 total = t.value(QStringLiteral("totalSize")).toLongLong();
    const qint64 done = t.value(QStringLiteral("totalDone")).toLongLong();
    const qint64 speed = t.value(QStringLiteral("bytesPerSec")).toLongLong();

    NotificationSpec n;
    n.transferId = id;
    n.kind = NotificationSpec::Progress;
    n.urgency = NotificationSpec::Low;
    n.preview = false;
    n.hasProgress = true;
    n.progress = -1;
    n.summary = send ? trId("media_share-no-sending", "Sending to %1").arg(peer)
                     : trId("media_share-no-receiving", "Receiving from %1").arg(peer);
    if (phase == QLatin1String("connecting")) {
        n.body = trId("media_share-no-connecting", "Connecting") + Ellipsis;
    } else if (phase == QLatin1String("awaiting-peer")) {
        n.body = trId("media_share-no-awaiting_peer", "Waiting for %1 to accept").arg(peer);
    } else if (phase == QLatin1String("finishing")) {
        n.body = send ? trId("media_share-no-finishing_send", "Sent. Waiting for %1 to save the files").arg(peer)
                      : trId("media_share-no-finishing_receive", "Saving") + Ellipsis;
    } else {
        const int pct = percent(t);
        QStringList parts;
        if (pct < 0) {
            // Size unknown: bytes and speed, no percentage.
            parts << formatBytes(done);
        } else if (t.value(QStringLiteral("totalExact")).toBool()) {
            n.progress = pct / 100.0;
            parts << trId("media_share-no-percent", "%1 %").arg(pct)
                  << trId("media_share-no-bytes_of", "%1 of %2").arg(formatBytes(done), formatBytes(total));
        } else {
            n.progress = pct / 100.0;
            parts << trId("media_share-no-percent_about", "about %1 %").arg(pct) << formatBytes(done);
        }
        if (t.value(QStringLiteral("stalled")).toBool()) {
            parts << trId("media_share-no-stalled", "waiting for %1").arg(peer) + Ellipsis;
        } else {
            const QString eta = formatEta(t.value(QStringLiteral("etaSec"), -1).toLongLong());
            if (!eta.isEmpty())
                parts << eta;
            else if (speed > 0)
                parts << trId("media_share-no-speed", "%1/s").arg(formatBytes(speed));
        }
        n.body = parts.join(sep());
    }
    n.actions << action("cancel", trId("media_share-no-action_cancel", "Cancel"),
                        NotificationAction::Cancel, id)
              << action("default", QString(), NotificationAction::OpenTransfer, id);
    return n;
}

NotificationSpec NotificationPolicy::resultSpec(const QVariantMap &t) const
{
    const QString id = t.value(QStringLiteral("id")).toString();
    const QString peer = t.value(QStringLiteral("peerName")).toString();
    const QString phase = t.value(QStringLiteral("phase")).toString();
    const QString code = t.value(QStringLiteral("errorCode")).toString();
    const bool send = t.value(QStringLiteral("direction")).toString() == QLatin1String("send");
    const bool text = t.value(QStringLiteral("kind")).toString() == QLatin1String("text");
    const QList<QVariantMap> files = NotificationPolicy::files(t);
    const int count = files.size();

    NotificationSpec n;
    n.transferId = id;
    n.kind = NotificationSpec::Result;
    n.urgency = NotificationSpec::Normal;
    n.preview = true;
    NotificationAction tap = action("default", QString(), NotificationAction::OpenTransfer, id);

    if (phase == QLatin1String("done") && !send) {
        n.summary = count == 1 ? trId("media_share-no-received_file", "Received a file from %1").arg(peer)
                               : trId("media_share-no-received_files", "Received %n files from %1", count).arg(peer);
        const QString path = count == 1 ? files.first().value(QStringLiteral("path")).toString()
                                        : QString();
        if (count == 1) {
            n.body = files.first().value(QStringLiteral("name")).toString();
        } else {
            n.body = t.value(QStringLiteral("saveDir")).toString();
        }
        if (!path.isEmpty()) {
            // One file: a tap opens it, the app is one button away.
            tap = action("default", QString(), NotificationAction::OpenFile,
                         QUrl::fromLocalFile(path).toString());
            n.actions << action("show", trId("media_share-no-action_show", "Show in Media Share"),
                                NotificationAction::OpenTransfer, id);
        }
    } else if (phase == QLatin1String("done")) {
        n.summary = text ? trId("media_share-no-sent_message", "Sent a message to %1").arg(peer)
                  : count == 1 ? trId("media_share-no-sent_file", "Sent a file to %1").arg(peer)
                               : trId("media_share-no-sent_files", "Sent %n files to %1", count).arg(peer);
        n.body = text ? QString() : fileLine(t, true);
        // The app in front shows the result itself; the entry is still created.
        n.preview = !m_uiActive;
    } else if (phase == QLatin1String("missed")) {
        n.failure = true;
        n.preview = false;
        n.summary = trId("media_share-no-missed", "Missed request from %1").arg(peer);
        n.body = fileLine(t, true);
    } else {
        n.failure = true;
        if (code == QLatin1String("declined-by-peer")) {
            n.summary = trId("media_share-no-reason_declined_by_peer", "%1 declined").arg(peer);
            n.body = text ? QString() : fileLine(t, false);
        } else {
            n.summary = send ? trId("media_share-no-send_failed", "Could not send to %1").arg(peer)
                             : trId("media_share-no-receive_failed", "Could not receive from %1").arg(peer);
            n.body = reasonText(code, peer, t.value(QStringLiteral("error")).toString());
        }
        if (send && t.value(QStringLiteral("canRetry")).toBool())
            n.actions << action("retry", trId("media_share-no-action_retry", "Try again"),
                                NotificationAction::Retry, id);
    }
    n.actions << tap;
    return n;
}

bool NotificationPolicy::duplicateWaiting(const QString &id, const QString &key) const
{
    for (auto it = m_entries.constBegin(); it != m_entries.constEnd(); ++it)
        if (it.key() != id && it->shown == Request && it->requestKey == key)
            return true;
    return false;
}

void NotificationPolicy::update(const QVariantMap &t, qint64 nowMs)
{
    const QString id = t.value(QStringLiteral("id")).toString();
    const QString phase = t.value(QStringLiteral("phase")).toString();
    if (id.isEmpty() || phase.isEmpty())
        return;
    Entry &e = m_entries[id];
    if (e.shown == Final)
        return;     // one result per transfer, and nothing after it

    if (phase == QLatin1String("awaiting-user")) {
        // Published once: publishing again would pop up and sound again.
        if (e.shown != Nothing)
            return;
        const QString key = requestKey(t);
        // The same offer arriving twice is announced once. The twin is announced after
        // all if it is still waiting when the first one is gone.
        if (duplicateWaiting(id, key)) {
            e.duplicate = true;
            return;
        }
        e.duplicate = false;
        e.shown = Request;
        e.requestKey = key;
        e.phase = phase;
        e.publishedMs = nowMs;
        m_sink->publish(requestSpec(t));
        return;
    }

    if (phase == QLatin1String("connecting") || phase == QLatin1String("awaiting-peer")
        || phase == QLatin1String("transferring") || phase == QLatin1String("finishing")) {
        // What the user can see change: the whole percent, or without a total the
        // shown amount of bytes.
        QString key = phase;
        if (phase == QLatin1String("transferring")) {
            const int pct = percent(t);
            key += QLatin1Char('|') + (pct >= 0 ? QString::number(pct)
                       : formatBytes(t.value(QStringLiteral("totalDone")).toLongLong()));
            if (t.value(QStringLiteral("stalled")).toBool())
                key += QStringLiteral("|stalled");
        }
        const bool first = e.shown != Progress;
        if (!first && key == e.key)
            return;
        // A change of phase is shown at once; numbers wait for their second.
        if (!first && phase == e.phase && nowMs - e.publishedMs < ProgressIntervalMs)
            return;
        e.shown = Progress;
        e.key = key;
        e.phase = phase;
        e.publishedMs = nowMs;
        m_sink->publish(progressSpec(t));
        return;
    }

    // Final phases.
    const Shown was = e.shown;
    const QString code = t.value(QStringLiteral("errorCode")).toString();
    const bool send = t.value(QStringLiteral("direction")).toString() == QLatin1String("send");
    e.shown = Final;
    e.phase = phase;
    bool silent = false;
    if (code == QLatin1String("cancelled-by-user") || code == QLatin1String("declined-by-user"))
        silent = true;      // the user did it; nothing to tell
    else if (!send && code == QLatin1String("cancelled-by-peer")
             && t.value(QStringLiteral("startedAt")).toLongLong() == 0)
        silent = true;      // the sender withdrew the request before it was answered
    else if (was == Nothing && e.duplicate && phase == QLatin1String("missed"))
        silent = true;      // its twin already says "missed"
    if (silent) {
        if (was != Nothing)
            m_sink->close(id);
        return;
    }
    e.publishedMs = nowMs;
    m_sink->publish(resultSpec(t));
}

void NotificationPolicy::dismiss(const QString &id)
{
    auto it = m_entries.find(id);
    if (it == m_entries.end())
        return;
    it->shown = Final;
    m_sink->close(id);
}

void NotificationPolicy::forget(const QString &id)
{
    if (m_entries.remove(id))
        m_sink->forget(id);
}

void NotificationPolicy::shutdown()
{
    for (auto it = m_entries.begin(); it != m_entries.end(); ++it) {
        if (it->shown == Request || it->shown == Progress) {
            it->shown = Final;
            m_sink->close(it.key());
        }
    }
}

} // namespace MediaShare
