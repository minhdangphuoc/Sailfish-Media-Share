#ifndef TRANSFERBOOK_H
#define TRANSFERBOOK_H

#include <QHash>
#include <QList>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QVariantMap>

// Pure transfer logic of the UI client: no D-Bus, no QObject, so tests/test_transferbook.cpp
// can compile this file directly.
namespace TransferLogic {

// One of: connecting, awaiting-peer, awaiting-user, transferring, finishing, done, failed,
// cancelled, rejected, missed. Uses the daemon's "phase" and falls back to the older "state"
// words when the field is missing or unknown.
QString phaseOf(const QVariantMap &transfer);
bool isFinalPhase(const QString &phase);
// Running or about to run: not final and not waiting for this user's answer.
bool isActivePhase(const QString &phase);
// Whole percent, -1 when the total is unknown. Never 100 before the phase is "done".
int percentOf(const QVariantMap &transfer, const QString &phase);
// Seconds left, -1 when it must not be shown. Uses the daemon's etaSec when present; otherwise
// estimates from the smoothed speed once 3 s have passed and 1 MB or 2 % is done.
qint64 rawEta(const QVariantMap &transfer, const QString &phase, qint64 firstSeenMs, qint64 nowMs);
// Coarse value for display: 5 (meaning "under 10 s"), tens of seconds, whole minutes,
// tens of minutes above one hour.
qint64 etaBucket(qint64 seconds);

}

// Keeps the displayed time remaining calm: the bucket changes at most once every 2 s and only
// moves up when the new estimate is over 20 % higher than the shown one.
class EtaSmoother
{
public:
    qint64 update(qint64 rawSeconds, qint64 nowMs);
    qint64 shown() const { return m_shown; }

private:
    qint64 m_shown = -1;
    qint64 m_changedAt = 0;
};

// All transfers this client knows, newest first, with the fields the QML needs added to each
// map: phase, finished, percent, etaShown, fileCount, plus what was remembered for a retry
// (urls, transportId, text).
class TransferBook
{
public:
    struct Change {
        int row = -1;           // -1: ignored (no id, or dismissed by the user)
        bool inserted = false;
        bool changed = false;
        bool ended = false;     // seen by this client going from a running to a final phase
        QVariantMap transfer;
    };

    Change apply(const QVariantMap &update, qint64 nowMs);
    // Data the daemon does not know (the urls of our own send); kept across updates.
    // Returns the row when the transfer already exists, else -1.
    int setExtra(const QString &id, const QVariantMap &extra);
    QVariantMap extra(const QString &id) const { return m_entries.value(indexOf(id)).extra; }
    // Removes a transfer from the list for good; later updates for the id are ignored.
    int dismiss(const QString &id);
    // The daemon went away: running transfers become failed with errorCode "service-stopped".
    QList<int> markServiceLost();
    // A new daemon run: ids start again, nothing of the old run is valid.
    void clear();

    int count() const { return m_entries.count(); }
    QVariantMap at(int row) const { return m_entries.value(row).map; }
    int indexOf(const QString &id) const;
    QVariantMap value(const QString &id) const { return at(indexOf(id)); }
    QStringList finishedIds() const;

    // Oldest running transfer: stays the same while it runs, whatever else changes.
    QString activeId() const;
    int activeCount() const;
    // Incoming requests waiting for Accept or Decline.
    int pendingCount() const;
    // Running transfers, oldest first (activeId() is the first one).
    QVariantList activeTransfers() const;
    // Incoming requests waiting for an answer, in order of arrival.
    QVariantList pendingRequests() const;
    // Finished transfers, newest first.
    QVariantList recentTransfers() const;
    // Changes whenever a transfer is added, removed or enters another phase.
    QString membershipKey() const;

private:
    struct Entry {
        QVariantMap map;
        QVariantMap extra;
        qint64 firstSeen = 0;
        EtaSmoother eta;
    };

    QList<Entry> m_entries;
    QHash<QString, QVariantMap> m_extras;   // set before the transfer's first update arrived
    QSet<QString> m_dismissed;
};

#endif
