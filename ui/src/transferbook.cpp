#include "transferbook.h"

namespace {

QString normalized(const QString &word)
{
    QString s = word.toLower();
    s.remove(QLatin1Char('-')).remove(QLatin1Char('_'));
    return s;
}

const QStringList KnownPhases = {
    QStringLiteral("connecting"), QStringLiteral("awaiting-peer"), QStringLiteral("awaiting-user"),
    QStringLiteral("transferring"), QStringLiteral("finishing"), QStringLiteral("done"),
    QStringLiteral("failed"), QStringLiteral("cancelled"), QStringLiteral("rejected"),
    QStringLiteral("missed")
};

}

namespace TransferLogic {

QString phaseOf(const QVariantMap &t)
{
    const QString phase = t.value(QStringLiteral("phase")).toString();
    if (KnownPhases.contains(phase))
        return phase;

    const bool receive = t.value(QStringLiteral("direction")).toString() == QLatin1String("receive");
    const QString s = normalized(t.value(QStringLiteral("state")).toString());
    if (s == "done" || s == "completed" || s == "finished")
        return QStringLiteral("done");
    if (s == "failed" || s == "error" || s == "busy")
        return QStringLiteral("failed");
    if (s == "cancelled" || s == "canceled")
        return QStringLiteral("cancelled");
    if (s == "rejected" || s == "declined")
        return QStringLiteral("rejected");
    if (s == "missed" || s == "expired")
        return QStringLiteral("missed");
    if (s == "awaiting" || s == "awaitingaccept" || s == "awaitinguser")
        return receive ? QStringLiteral("awaiting-user") : QStringLiteral("awaiting-peer");
    if (s == "awaitingpeer" || s == "waiting")
        return QStringLiteral("awaiting-peer");
    if (s == "finishing")
        return QStringLiteral("finishing");
    if (s == "transferring") {
        // Daemon without "phase": an AirDrop send with every byte written is still waiting for
        // the receiver to unpack and confirm.
        const qint64 total = t.value(QStringLiteral("totalSize")).toLongLong();
        if (!receive && t.value(QStringLiteral("protocol")).toString() == QLatin1String("airdrop")
                && total > 0 && t.value(QStringLiteral("totalDone")).toLongLong() >= total)
            return QStringLiteral("finishing");
        return QStringLiteral("transferring");
    }
    // "pending", "connecting", empty or unknown: nothing has moved yet
    return receive ? QStringLiteral("connecting") : QStringLiteral("awaiting-peer");
}

bool isFinalPhase(const QString &phase)
{
    return phase == QLatin1String("done") || phase == QLatin1String("failed")
            || phase == QLatin1String("cancelled") || phase == QLatin1String("rejected")
            || phase == QLatin1String("missed");
}

bool isActivePhase(const QString &phase)
{
    return !isFinalPhase(phase) && phase != QLatin1String("awaiting-user");
}

int percentOf(const QVariantMap &t, const QString &phase)
{
    if (phase == QLatin1String("done"))
        return 100;
    const qint64 total = t.value(QStringLiteral("totalSize")).toLongLong();
    if (total <= 0)
        return -1;
    const qint64 done = qMax<qint64>(0, t.value(QStringLiteral("totalDone")).toLongLong());
    return int(qMin<qint64>(99, done * 100 / total));
}

qint64 rawEta(const QVariantMap &t, const QString &phase, qint64 firstSeenMs, qint64 nowMs)
{
    if (phase != QLatin1String("transferring") || t.value(QStringLiteral("stalled")).toBool())
        return -1;
    if (t.contains(QStringLiteral("etaSec"))) {
        const qint64 eta = t.value(QStringLiteral("etaSec")).toLongLong();
        return eta < 0 ? -1 : eta;
    }
    const qint64 total = t.value(QStringLiteral("totalSize")).toLongLong();
    const qint64 done = t.value(QStringLiteral("totalDone")).toLongLong();
    const qint64 speed = t.value(QStringLiteral("bytesPerSec")).toLongLong();
    if (total <= 0 || speed <= 0 || done >= total
            || !t.value(QStringLiteral("totalExact"), true).toBool())
        return -1;
    if (nowMs - firstSeenMs < 3000 || (done < 1024 * 1024 && done * 50 < total))
        return -1;
    return (total - done) / speed;
}

qint64 etaBucket(qint64 seconds)
{
    if (seconds < 0)
        return -1;
    if (seconds < 10)
        return 5;
    if (seconds < 55)
        return (seconds + 5) / 10 * 10;
    if (seconds < 3600 - 30)
        return (seconds + 30) / 60 * 60;
    return (seconds + 300) / 600 * 600;
}

}

qint64 EtaSmoother::update(qint64 rawSeconds, qint64 nowMs)
{
    if (rawSeconds < 0) {
        m_shown = -1;
        return m_shown;
    }
    const qint64 bucket = TransferLogic::etaBucket(rawSeconds);
    if (m_shown < 0) {
        m_shown = bucket;
        m_changedAt = nowMs;
    } else if (bucket != m_shown && nowMs - m_changedAt >= 2000
               && (bucket < m_shown || rawSeconds * 10 > m_shown * 12)) {
        m_shown = bucket;
        m_changedAt = nowMs;
    }
    return m_shown;
}

int TransferBook::indexOf(const QString &id) const
{
    if (id.isEmpty())
        return -1;
    for (int i = 0; i < m_entries.count(); ++i) {
        if (m_entries.at(i).map.value(QStringLiteral("id")).toString() == id)
            return i;
    }
    return -1;
}

TransferBook::Change TransferBook::apply(const QVariantMap &update, qint64 nowMs)
{
    Change change;
    const QString id = update.value(QStringLiteral("id")).toString();
    if (id.isEmpty() || m_dismissed.contains(id))
        return change;

    int row = indexOf(id);
    QString oldPhase;
    if (row < 0) {
        Entry entry;
        entry.firstSeen = nowMs;
        entry.extra = m_extras.take(id);
        m_entries.prepend(entry);
        row = 0;
        change.inserted = true;
    } else {
        oldPhase = m_entries.at(row).map.value(QStringLiteral("phase")).toString();
    }

    Entry &entry = m_entries[row];
    QVariantMap t = update;
    const QString phase = TransferLogic::phaseOf(t);
    t[QStringLiteral("phase")] = phase;
    t[QStringLiteral("finished")] = TransferLogic::isFinalPhase(phase);
    t[QStringLiteral("percent")] = TransferLogic::percentOf(t, phase);
    t[QStringLiteral("etaShown")] =
            entry.eta.update(TransferLogic::rawEta(t, phase, entry.firstSeen, nowMs), nowMs);
    if (!t.contains(QStringLiteral("fileCount")))
        t[QStringLiteral("fileCount")] = t.value(QStringLiteral("files")).toList().count();
    for (auto it = entry.extra.constBegin(); it != entry.extra.constEnd(); ++it)
        t.insert(it.key(), it.value());

    change.row = row;
    change.changed = change.inserted || t != entry.map;
    change.ended = !change.inserted && !TransferLogic::isFinalPhase(oldPhase)
            && TransferLogic::isFinalPhase(phase);
    entry.map = t;
    change.transfer = t;
    return change;
}

int TransferBook::setExtra(const QString &id, const QVariantMap &extra)
{
    const int row = indexOf(id);
    if (row < 0) {
        m_extras.insert(id, extra);
        return -1;
    }
    Entry &entry = m_entries[row];
    entry.extra = extra;
    for (auto it = extra.constBegin(); it != extra.constEnd(); ++it)
        entry.map.insert(it.key(), it.value());
    return row;
}

int TransferBook::dismiss(const QString &id)
{
    const int row = indexOf(id);
    if (row < 0)
        return -1;
    m_entries.removeAt(row);
    m_dismissed.insert(id);
    return row;
}

QList<int> TransferBook::markServiceLost()
{
    QList<int> rows;
    for (int i = 0; i < m_entries.count(); ++i) {
        QVariantMap &t = m_entries[i].map;
        if (t.value(QStringLiteral("finished")).toBool())
            continue;
        t[QStringLiteral("state")] = QStringLiteral("failed");
        t[QStringLiteral("phase")] = QStringLiteral("failed");
        t[QStringLiteral("finished")] = true;
        t[QStringLiteral("errorCode")] = QStringLiteral("service-stopped");
        t[QStringLiteral("etaShown")] = -1;
        t[QStringLiteral("bytesPerSec")] = 0;
        rows.append(i);
    }
    return rows;
}

void TransferBook::clear()
{
    m_entries.clear();
    m_extras.clear();
    m_dismissed.clear();
}

QStringList TransferBook::finishedIds() const
{
    QStringList ids;
    for (const Entry &entry : m_entries) {
        if (entry.map.value(QStringLiteral("finished")).toBool())
            ids << entry.map.value(QStringLiteral("id")).toString();
    }
    return ids;
}

QString TransferBook::activeId() const
{
    for (int i = m_entries.count() - 1; i >= 0; --i) {
        const QVariantMap &t = m_entries.at(i).map;
        if (TransferLogic::isActivePhase(t.value(QStringLiteral("phase")).toString()))
            return t.value(QStringLiteral("id")).toString();
    }
    return QString();
}

int TransferBook::activeCount() const
{
    int n = 0;
    for (const Entry &entry : m_entries) {
        if (TransferLogic::isActivePhase(entry.map.value(QStringLiteral("phase")).toString()))
            ++n;
    }
    return n;
}

int TransferBook::pendingCount() const
{
    int n = 0;
    for (const Entry &entry : m_entries) {
        if (entry.map.value(QStringLiteral("phase")).toString() == QLatin1String("awaiting-user"))
            ++n;
    }
    return n;
}

QVariantList TransferBook::activeTransfers() const
{
    QVariantList list;
    for (int i = m_entries.count() - 1; i >= 0; --i) {
        const QVariantMap &t = m_entries.at(i).map;
        if (TransferLogic::isActivePhase(t.value(QStringLiteral("phase")).toString()))
            list.append(t);
    }
    return list;
}

QVariantList TransferBook::pendingRequests() const
{
    QVariantList list;
    for (int i = m_entries.count() - 1; i >= 0; --i) {
        const QVariantMap &t = m_entries.at(i).map;
        if (t.value(QStringLiteral("phase")).toString() == QLatin1String("awaiting-user"))
            list.append(t);
    }
    return list;
}

QVariantList TransferBook::recentTransfers() const
{
    QVariantList list;
    for (const Entry &entry : m_entries) {
        if (entry.map.value(QStringLiteral("finished")).toBool())
            list.append(entry.map);
    }
    return list;
}

QString TransferBook::membershipKey() const
{
    QString key;
    for (const Entry &entry : m_entries) {
        key += entry.map.value(QStringLiteral("id")).toString() + QLatin1Char(':')
                + entry.map.value(QStringLiteral("phase")).toString() + QLatin1Char(' ');
    }
    return key;
}
