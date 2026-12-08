#include "notifier.h"

#include <QCoreApplication>

#ifdef MEDIASHARE_NEMO_NOTIFICATIONS
#include <notification.h>
#else
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusReply>
#endif

namespace MediaShare {

#ifdef MEDIASHARE_NEMO_NOTIFICATIONS

// Request and progress use the plain transfer category, so purgeStale() can tell them
// from results, which stay in the events view across daemon runs.
static const char *const CategoryRunning = "x-nemo.transfer";
static const char *const CategoryComplete = "x-nemo.transfer.complete";
static const char *const CategoryError = "x-nemo.transfer.error";

static QVariant remoteAction(const NotificationAction &a)
{
    const QString svc = QStringLiteral("org.mediashare.MediaShare");
    const QString path = QStringLiteral("/org/mediashare/MediaShare");
    const QString iface = QStringLiteral("org.mediashare.MediaShare1");
    const QVariantList args = QVariantList() << a.argument;
    switch (a.target) {
    case NotificationAction::Accept:
        return Notification::remoteAction(a.name, a.label, svc, path, iface, QStringLiteral("Accept"), args);
    case NotificationAction::Decline:
        return Notification::remoteAction(a.name, a.label, svc, path, iface, QStringLiteral("Reject"), args);
    case NotificationAction::Cancel:
        return Notification::remoteAction(a.name, a.label, svc, path, iface, QStringLiteral("Cancel"), args);
    case NotificationAction::Retry:
        return Notification::remoteAction(a.name, a.label, svc, path, iface, QStringLiteral("Retry"), args);
    case NotificationAction::OpenFile:
        // The platform's way to open a file from a notification (the transfer engine
        // does the same for a finished download).
        return Notification::remoteAction(a.name, a.label, QStringLiteral("org.sailfishos.fileservice"),
                                          QStringLiteral("/"), QStringLiteral("org.sailfishos.fileservice"),
                                          QStringLiteral("openUrl"), args);
    case NotificationAction::OpenTransfer:
        break;
    }
    return Notification::remoteAction(a.name, a.label, QStringLiteral("org.mediashare.ui"),
                                      QStringLiteral("/org/mediashare/ui"), QStringLiteral("org.mediashare.ui"),
                                      QStringLiteral("openTransfer"), args);
}

Notifier::Notifier(QObject *parent) : QObject(parent) {}

// The Notification objects are children: deleting them leaves what is shown in place.
// What must not outlive the daemon is closed by NotificationPolicy::shutdown() before.
Notifier::~Notifier() {}

void Notifier::publish(const NotificationSpec &spec)
{
    // The same object for the whole life of the transfer: publishing it again replaces
    // the notification in place (same id) instead of adding an entry.
    Notification *n = m_open.value(spec.transferId);
    if (!n) {
        n = new Notification(this);
        n->setAppName(trId("media_share-ap-name", "Media Share"));
        m_open.insert(spec.transferId, n);
    }
    n->setCategory(QLatin1String(spec.kind != NotificationSpec::Result ? CategoryRunning
                                 : spec.failure ? CategoryError : CategoryComplete));
    n->setSummary(spec.summary);
    n->setBody(spec.body);
    // Missing preview hints are filled from summary and body by the home screen, so a
    // quiet publish sends them empty.
    n->setHintValue(QStringLiteral("x-nemo-preview-summary"), spec.preview ? spec.summary : QString());
    n->setHintValue(QStringLiteral("x-nemo-preview-body"), spec.preview ? spec.body : QString());
    n->setUrgency(spec.urgency == NotificationSpec::Critical ? Notification::Critical
                  : spec.urgency == NotificationSpec::Low ? Notification::Low : Notification::Normal);
    // A notification with a progress value never pops up; the request and the result
    // must not carry one.
    if (spec.hasProgress)
        n->setProgress(spec.progress < 0 ? double(Notification::ProgressIndeterminate)
                                         : qMin(spec.progress, 1.0));
    else
        n->resetProgress();
    QVariantList actions;
    for (const NotificationAction &a : spec.actions)
        actions << remoteAction(a);
    n->setRemoteActions(actions);
    n->publish();
}

void Notifier::close(const QString &tid)
{
    if (Notification *n = m_open.take(tid)) {
        n->close();
        n->deleteLater();
    }
}

void Notifier::forget(const QString &tid)
{
    if (Notification *n = m_open.take(tid))
        n->deleteLater();
}

void Notifier::purgeStale()
{
    const QList<QObject *> old = Notification::notifications();
    for (QObject *o : old) {
        Notification *n = qobject_cast<Notification *>(o);
        if (n && n->category() == QLatin1String(CategoryRunning) && !m_open.values().contains(n))
            n->close();
        delete o;
    }
}

#else

static QDBusInterface *fdo()
{
    static QDBusInterface *i = new QDBusInterface(
        QStringLiteral("org.freedesktop.Notifications"), QStringLiteral("/org/freedesktop/Notifications"),
        QStringLiteral("org.freedesktop.Notifications"), QDBusConnection::sessionBus());
    return i;
}

Notifier::Notifier(QObject *parent) : QObject(parent)
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    bus.connect(QString(), QStringLiteral("/org/freedesktop/Notifications"),
                QStringLiteral("org.freedesktop.Notifications"), QStringLiteral("ActionInvoked"),
                this, SLOT(onAction(uint,QString)));
    bus.connect(QString(), QStringLiteral("/org/freedesktop/Notifications"),
                QStringLiteral("org.freedesktop.Notifications"), QStringLiteral("NotificationClosed"),
                this, SLOT(onClosed(uint,uint)));
}

Notifier::~Notifier() {}

// Request and result only: a plain notification server has no progress entry, and
// replacing a notification once a second would pop it up each time.
void Notifier::publish(const NotificationSpec &spec)
{
    close(spec.transferId);
    if (spec.kind == NotificationSpec::Progress || !fdo()->isValid())
        return;
    QStringList actions;
    if (spec.kind == NotificationSpec::Request)
        for (const NotificationAction &a : spec.actions)
            if (a.target == NotificationAction::Accept || a.target == NotificationAction::Decline)
                actions << a.name << a.label;
    QDBusReply<uint> r = fdo()->call(QStringLiteral("Notify"), QStringLiteral("Media Share"), 0u,
                                     QStringLiteral("icon-s-transfer"), spec.summary, spec.body,
                                     actions, QVariantMap(), 0);
    if (r.isValid())
        m_open.insert(spec.transferId, r.value());
}

void Notifier::close(const QString &tid)
{
    const uint id = m_open.take(tid);
    if (id && fdo()->isValid())
        fdo()->call(QStringLiteral("CloseNotification"), id);
}

void Notifier::forget(const QString &tid)
{
    m_open.remove(tid);
}

void Notifier::purgeStale() {}

void Notifier::onAction(uint id, const QString &key)
{
    const QString tid = m_open.key(id);
    if (tid.isEmpty())
        return;
    if (key == QLatin1String("accept")) {
        m_open.remove(tid);
        emit accepted(tid);
    } else if (key == QLatin1String("decline")) {
        m_open.remove(tid);
        emit declined(tid);
    }
}

void Notifier::onClosed(uint id, uint)
{
    const QString tid = m_open.key(id);
    if (!tid.isEmpty())
        m_open.remove(tid);
}

#endif

} // namespace MediaShare
