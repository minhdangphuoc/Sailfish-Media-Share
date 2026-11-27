#pragma once

#include "notificationpolicy.h"

#include <QHash>
#include <QObject>

#ifdef MEDIASHARE_NEMO_NOTIFICATIONS
class Notification;
#endif

namespace MediaShare {

// Shows what NotificationPolicy decides: one system notification per transfer id,
// replaced in place from request to progress to result.
// With Nemo notifications every action is a remote D-Bus call made by the home screen
// (Accept / Reject / Cancel / Retry on this daemon, openTransfer on the app, openUrl on
// the file service); that works even if the daemon was restarted in between.
// The freedesktop fallback shows the request and the result only, and reports the
// chosen request action through accepted()/declined().
class Notifier : public QObject, public NotificationSink
{
    Q_OBJECT
public:
    explicit Notifier(QObject *parent = nullptr);
    ~Notifier();

    void publish(const NotificationSpec &spec) override;
    void close(const QString &transferId) override;
    void forget(const QString &transferId) override;
    void purgeStale() override;

signals:
    void accepted(const QString &transferId);
    void declined(const QString &transferId);

private:
#ifdef MEDIASHARE_NEMO_NOTIFICATIONS
    QHash<QString, Notification *> m_open;
#else
private slots:
    void onAction(uint id, const QString &key);
    void onClosed(uint id, uint reason);
private:
    QHash<QString, uint> m_open;   // transfer id -> notification id
#endif
};

} // namespace MediaShare
