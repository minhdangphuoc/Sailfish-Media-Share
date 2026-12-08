#include "connmanjoiner.h"

#include "btconnectable.h"

#include <cstdio>

#ifdef QUICKSHARE_HAVE_DBUS
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCall>
#include <QDBusPendingCallWatcher>
#endif

namespace MediaShare {
namespace QuickShare {

static void wlog(const QString &text)
{
    printf("quickshare: wifi: %s\n", qPrintable(text));
    fflush(stdout);
}

#ifdef QUICKSHARE_HAVE_DBUS

static const char Service[] = "org.mediashare.Bluetooth";
static const char Path[] = "/org/mediashare/Bluetooth";
static const char Iface[] = "org.mediashare.Bluetooth1";
static const int JoinTimeoutMs = 40000;     // the helper gives up after 37 s

ConnmanJoiner::ConnmanJoiner(QObject *parent) : NetworkJoiner(parent) {}

ConnmanJoiner::~ConnmanJoiner()
{
    leave();
}

QString ConnmanJoiner::unavailableReason() const
{
    return btAddonUnavailableReason(2, QStringLiteral("needs the Media Share Bluetooth add-on"));
}

bool ConnmanJoiner::canCoexistWithLan() const
{
    return btAddonSupportsP2pJoin();
}

void ConnmanJoiner::join(const QString &ssid, const QString &password, int frequencyMHz)
{
    if (m_busy) {
        const QString reason = QStringLiteral("Wi-Fi joiner is used by another transfer");
        wlog(reason);
        emit failed(reason);
        return;
    }
    m_busy = true;
    wlog(QStringLiteral("join %1 (%2 MHz) through the add-on").arg(ssid).arg(frequencyMHz));
    const uint gen = ++m_gen;
    QDBusMessage m = QDBusMessage::createMethodCall(QLatin1String(Service), QLatin1String(Path),
                                                    QLatin1String(Iface), QStringLiteral("JoinWifi"));
    m.setArguments(QVariantList() << ssid << password << uint(frequencyMHz));
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(m, JoinTimeoutMs), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, w, gen] {
        w->deleteLater();
        if (gen != m_gen)
            return;     // leave() or a newer join() took over
        const QDBusMessage r = w->reply();
        if (r.type() == QDBusMessage::ErrorMessage) {
            m_busy = false;
            const QString reason = r.errorMessage().isEmpty() ? r.errorName() : r.errorMessage();
            wlog(QStringLiteral("join failed: %1").arg(reason));
            emit failed(reason);
        } else {
            wlog(QStringLiteral("joined"));
            emit joined();
        }
    });
}

void ConnmanJoiner::leave()
{
    ++m_gen;
    if (!m_busy)
        return;
    m_busy = false;
    wlog(QStringLiteral("leave"));
    QDBusMessage m = QDBusMessage::createMethodCall(QLatin1String(Service), QLatin1String(Path),
                                                    QLatin1String(Iface), QStringLiteral("LeaveWifi"));
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(m, 30000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [w] {
        const QDBusMessage r = w->reply();
        if (r.type() == QDBusMessage::ErrorMessage)
            wlog(QStringLiteral("LeaveWifi: %1: %2 (ignored)").arg(r.errorName(), r.errorMessage()));
        w->deleteLater();
    });
}

#else

ConnmanJoiner::ConnmanJoiner(QObject *parent) : NetworkJoiner(parent) {}
ConnmanJoiner::~ConnmanJoiner() {}
QString ConnmanJoiner::unavailableReason() const { return QStringLiteral("built without D-Bus"); }
void ConnmanJoiner::join(const QString &, const QString &, int)
{
    wlog(QStringLiteral("built without D-Bus"));
    emit failed(QStringLiteral("built without D-Bus"));
}
void ConnmanJoiner::leave() {}

#endif

} // namespace QuickShare
} // namespace MediaShare
