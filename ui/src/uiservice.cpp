#include "uiservice.h"

#include <QDBusConnection>
#include <QDBusVariant>

UiService::UiService(QObject *parent)
    : QObject(parent)
{
}

bool UiService::registerOnBus()
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    return bus.registerObject(QStringLiteral("/org/mediashare/ui"), this,
                              QDBusConnection::ExportAllSlots)
            && bus.registerService(QStringLiteral("org.mediashare.ui"));
}

void UiService::openFiles(const QStringList &files)
{
    emit filesReceived(files);
}

void UiService::openFiles(const QVariantList &files)
{
    QStringList list;
    for (const QVariant &v : files) {
        const QVariant inner = v.userType() == qMetaTypeId<QDBusVariant>()
                ? v.value<QDBusVariant>().variant() : v;
        const QString s = inner.toString();
        if (!s.isEmpty())
            list << s;
    }
    emit filesReceived(list);
}

void UiService::openTransfer(const QString &id)
{
    emit transfersRequested(id);
}

void UiService::openTransfers()
{
    emit transfersRequested(QString());
}
