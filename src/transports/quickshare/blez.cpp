#include "blez.h"
#include "bleadvert.h"
#include "ukey2.h"

#include <cstdio>

#ifdef QUICKSHARE_HAVE_DBUS
#include <QDBusAbstractAdaptor>
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusReply>
#include <QDBusVariant>
#include <QVariantMap>
#endif

namespace MediaShare {
namespace QuickShare {

QString quickShareBleUuid() { return QStringLiteral("0000fe2c-0000-1000-8000-00805f9b34fb"); }

bool BleAdvertiser::start(const QByteArray &serviceData, QString *error)
{
    return startUuid(quickShareBleUuid(), serviceData, false, error);
}

QByteArray quickShareWakeServiceData()
{
    QByteArray d;
    d.append(char(0xfc)); d.append(char(0x12)); d.append(char(0x8e)); d.append(char(0x01)); d.append(char(0x42));
    d.append(QByteArray(9, '\0'));
    d.append(randomBytes(10));
    return d;
}

#ifdef QUICKSHARE_HAVE_DBUS

namespace {

typedef QMap<QString, QVariantMap> InterfaceMap;
typedef QMap<QDBusObjectPath, InterfaceMap> ManagedObjects;

const char BluezService[] = "org.bluez";

void registerTypes()
{
    static bool done = false;
    if (done)
        return;
    done = true;
    qDBusRegisterMetaType<InterfaceMap>();
    qDBusRegisterMetaType<ManagedObjects>();
    qDBusRegisterMetaType<QMap<QString, QDBusVariant>>();
}

QString findAdapterWith(const QString &iface, QString *reason)
{
    registerTypes();
    QDBusConnection bus = QDBusConnection::systemBus();
    if (!bus.isConnected()) {
        *reason = QStringLiteral("no system D-Bus");
        return QString();
    }
    QDBusInterface om(QLatin1String(BluezService), QStringLiteral("/"),
                      QStringLiteral("org.freedesktop.DBus.ObjectManager"), bus);
    if (!om.isValid()) {
        *reason = QStringLiteral("BlueZ is not running");
        return QString();
    }
    om.setTimeout(2000);
    QDBusReply<ManagedObjects> reply = om.call(QStringLiteral("GetManagedObjects"));
    if (!reply.isValid()) {
        *reason = QStringLiteral("cannot query BlueZ: ") + reply.error().message();
        return QString();
    }
    const ManagedObjects objs = reply.value();
    for (auto it = objs.constBegin(); it != objs.constEnd(); ++it) {
        if (it.value().contains(iface))
            return it.key().path();
    }
    *reason = QStringLiteral("this Bluetooth adapter has no ") + iface;
    return QString();
}

} // namespace

QString findBluetoothAdapter(QString *reason)
{
    QString r;
    const QString p = findAdapterWith(QStringLiteral("org.bluez.Adapter1"), &r);
    if (p.isEmpty() && reason)
        *reason = r;
    return p;
}

QString bluetoothAdapterAddress()
{
    QString reason;
    const QString path = findBluetoothAdapter(&reason);
    if (path.isEmpty())
        return QString();
    QDBusInterface props(QLatin1String(BluezService), path, QStringLiteral("org.freedesktop.DBus.Properties"),
                         QDBusConnection::systemBus());
    props.setTimeout(2000);
    QDBusReply<QVariant> r = props.call(QStringLiteral("Get"), QStringLiteral("org.bluez.Adapter1"),
                                        QStringLiteral("Address"));
    return r.isValid() ? r.value().toString().toUpper() : QString();
}

QString findLeAdvertisingAdapter(QString *reason)
{
    QString r;
    const QString p = findAdapterWith(QStringLiteral("org.bluez.LEAdvertisingManager1"), &r);
    if (p.isEmpty() && reason)
        *reason = r.contains(QLatin1String("LEAdvertisingManager1"))
                      ? QStringLiteral("Bluetooth advertising not supported") : r;
    return p;
}

// Exported object implementing org.bluez.LEAdvertisement1 through its adaptor.
class AdvObject : public QObject { Q_OBJECT public: using QObject::QObject; };

class AdvAdaptor : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.bluez.LEAdvertisement1")
    Q_PROPERTY(QString Type READ type)
    Q_PROPERTY(QStringList ServiceUUIDs READ serviceUuids)
    Q_PROPERTY(QVariantMap ServiceData READ serviceData)
public:
    AdvAdaptor(QObject *parent, const QString &uuid, const QByteArray &data)
        : QDBusAbstractAdaptor(parent), m_uuid(uuid), m_data(data) {}
    QString type() const { return QStringLiteral("peripheral"); }
    QStringList serviceUuids() const { return QStringList() << m_uuid; }
    QVariantMap serviceData() const
    {
        QVariantMap m;
        m.insert(m_uuid, QVariant(m_data));
        return m;
    }
public slots:
    void Release() {}
private:
    QString m_uuid;
    QByteArray m_data;
};

// Same, plus SecondaryChannel: BlueZ then sends an extended advertising PDU, needed for service
// data that does not fit in 31 bytes (the Nearby receiver advertisement is about 56).
class AdvAdaptorExt : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.bluez.LEAdvertisement1")
    Q_PROPERTY(QString Type READ type)
    Q_PROPERTY(QStringList ServiceUUIDs READ serviceUuids)
    Q_PROPERTY(QVariantMap ServiceData READ serviceData)
    Q_PROPERTY(QString SecondaryChannel READ secondaryChannel)
public:
    AdvAdaptorExt(QObject *parent, const QString &uuid, const QByteArray &data)
        : QDBusAbstractAdaptor(parent), m_uuid(uuid), m_data(data) {}
    QString type() const { return QStringLiteral("broadcast"); }   // non-connectable, like Android's own
    QString secondaryChannel() const { return QStringLiteral("1M"); }
    QStringList serviceUuids() const { return QStringList() << m_uuid; }
    QVariantMap serviceData() const
    {
        QVariantMap m;
        m.insert(m_uuid, QVariant(m_data));
        return m;
    }
public slots:
    void Release() {}
private:
    QString m_uuid;
    QByteArray m_data;
};

class BlezAdvertiser : public BleAdvertiser
{
    Q_OBJECT
public:
    explicit BlezAdvertiser(QObject *parent) : BleAdvertiser(parent) {}
    ~BlezAdvertiser() override { stop(); }

    QString unavailableReason() const override
    {
        QString r;
        return findLeAdvertisingAdapter(&r).isEmpty() ? r : QString();
    }

    bool startUuid(const QString &uuid, const QByteArray &serviceData, bool extended, QString *error) override
    {
        stop();
        QString reason;
        const QString adapter = findLeAdvertisingAdapter(&reason);
        if (adapter.isEmpty()) {
            if (error) *error = reason;
            return false;
        }
        QDBusConnection bus = QDBusConnection::systemBus();
        static int counter = 0;
        m_path = QStringLiteral("/org/mediashare/quickshare/adv%1").arg(counter++);
        m_object = new AdvObject(this);
        if (extended)
            new AdvAdaptorExt(m_object, uuid, serviceData);
        else
            new AdvAdaptor(m_object, uuid, serviceData);
        if (!bus.registerObject(m_path, m_object, QDBusConnection::ExportAdaptors)) {
            delete m_object;
            m_object = nullptr;
            if (error) *error = QStringLiteral("cannot export the advertisement object");
            return false;
        }
        m_adapter = adapter;
        QDBusInterface mgr(QLatin1String(BluezService), adapter,
                           QStringLiteral("org.bluez.LEAdvertisingManager1"), bus);
        QDBusPendingCall call = mgr.asyncCall(QStringLiteral("RegisterAdvertisement"),
                                              QVariant::fromValue(QDBusObjectPath(m_path)),
                                              QVariant::fromValue(QVariantMap()));
        auto *w = new QDBusPendingCallWatcher(call, this);
        connect(w, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *watcher) {
            QDBusPendingReply<> r = *watcher;
            if (r.isError()) {
                printf("quickshare: BLE RegisterAdvertisement failed: %s\n", qPrintable(r.error().message()));
                fflush(stdout);
                m_registered = false;
            } else {
                m_registered = true;
            }
            watcher->deleteLater();
        });
        return true;   // registration result arrives asynchronously
    }

    void stop() override
    {
        QDBusConnection bus = QDBusConnection::systemBus();
        if (!m_adapter.isEmpty() && !m_path.isEmpty()) {
            QDBusInterface mgr(QLatin1String(BluezService), m_adapter,
                               QStringLiteral("org.bluez.LEAdvertisingManager1"), bus);
            mgr.asyncCall(QStringLiteral("UnregisterAdvertisement"),
                          QVariant::fromValue(QDBusObjectPath(m_path)));
        }
        if (m_object) {
            bus.unregisterObject(m_path);
            delete m_object;
            m_object = nullptr;
        }
        m_adapter.clear();
        m_path.clear();
        m_registered = false;
    }

private:
    QString m_adapter, m_path;
    QObject *m_object = nullptr;
    bool m_registered = false;
};

class BlezScanner : public BleScanner
{
    Q_OBJECT
public:
    explicit BlezScanner(QObject *parent) : BleScanner(parent) {}
    ~BlezScanner() override { stop(); }

    QString unavailableReason() const override
    {
        QString r;
        return findAdapterWith(QStringLiteral("org.bluez.Adapter1"), &r).isEmpty() ? r : QString();
    }

    bool start(QString *error) override
    {
        stop();
        registerTypes();
        QString reason;
        const QString adapter = findAdapterWith(QStringLiteral("org.bluez.Adapter1"), &reason);
        if (adapter.isEmpty()) {
            if (error) *error = reason;
            return false;
        }
        QDBusConnection bus = QDBusConnection::systemBus();
        bus.connect(QLatin1String(BluezService), QString(), QStringLiteral("org.freedesktop.DBus.Properties"),
                    QStringLiteral("PropertiesChanged"), this,
                    SLOT(onPropertiesChanged(QDBusMessage)));
        QDBusInterface ad(QLatin1String(BluezService), adapter, QStringLiteral("org.bluez.Adapter1"), bus);
        QVariantMap filter;
        // No UUIDs filter: BlueZ matches it against advertised service UUIDs, and Android's receiver
        // advertisement carries only service data. The handler picks the keys it wants.
        filter.insert(QStringLiteral("Transport"), QStringLiteral("le"));
        filter.insert(QStringLiteral("DuplicateData"), true);
        ad.asyncCall(QStringLiteral("SetDiscoveryFilter"), QVariant::fromValue(filter));
        ad.asyncCall(QStringLiteral("StartDiscovery"));
        m_adapter = adapter;
        return true;
    }

    void stop() override
    {
        if (m_adapter.isEmpty())
            return;
        QDBusConnection bus = QDBusConnection::systemBus();
        bus.disconnect(QLatin1String(BluezService), QString(), QStringLiteral("org.freedesktop.DBus.Properties"),
                       QStringLiteral("PropertiesChanged"), this,
                       SLOT(onPropertiesChanged(QDBusMessage)));
        QDBusInterface ad(QLatin1String(BluezService), m_adapter, QStringLiteral("org.bluez.Adapter1"), bus);
        ad.asyncCall(QStringLiteral("StopDiscovery"));
        m_adapter.clear();
    }

private slots:
    void onPropertiesChanged(const QDBusMessage &msg)
    {
        const QList<QVariant> a = msg.arguments();
        if (a.size() < 2 || a.at(0).toString() != QLatin1String("org.bluez.Device1"))
            return;
        const QVariantMap changed = qdbus_cast<QVariantMap>(a.at(1));
        // /org/bluez/hci1/dev_AA_BB_CC_DD_EE_FF -> AA:BB:CC:DD:EE:FF
        QString address = msg.path().section(QLatin1Char('/'), -1);
        if (address.startsWith(QLatin1String("dev_")))
            address = address.mid(4).replace(QLatin1Char('_'), QLatin1Char(':'));
        const QVariant sd = changed.value(QStringLiteral("ServiceData"));
        if (!sd.isValid())
            return;
        // a{sv} where each value is a byte array. Missing keys or odd types are ignored.
        QMap<QString, QDBusVariant> map;
        const QDBusArgument arg = qvariant_cast<QDBusArgument>(sd);
        if (arg.currentType() != QDBusArgument::MapType)
            return;
        arg >> map;
        const QString uuid = quickShareBleUuid();
        for (auto it = map.constBegin(); it != map.constEnd(); ++it) {
            if (qEnvironmentVariableIsSet("MEDIASHARE_BLE_SCAN_ALL")) {
                emit nearbyDeviceSeen(address + QLatin1Char(' ') + it.key(),
                                      qdbus_cast<QByteArray>(it.value().variant()));
            } else if (it.key().compare(nearbyBleUuid(), Qt::CaseInsensitive) == 0) {
                emit nearbyAdvertSeen(address, qdbus_cast<QByteArray>(it.value().variant()));
            } else if (it.key().compare(uuid, Qt::CaseInsensitive) == 0) {
                const QByteArray data = qdbus_cast<QByteArray>(it.value().variant());
                emit nearbyDeviceSeen(address, data);
            }
        }
    }

private:
    QString m_adapter;
};

BleAdvertiser *createBleAdvertiser(QObject *parent)
{
    QString reason;
    if (findLeAdvertisingAdapter(&reason).isEmpty())
        return new NoOpBleAdvertiser(reason, parent);
    return new BlezAdvertiser(parent);
}

BleScanner *createBleScanner(QObject *parent)
{
    QString reason;
    if (findAdapterWith(QStringLiteral("org.bluez.Adapter1"), &reason).isEmpty())
        return new NoOpBleScanner(reason, parent);
    return new BlezScanner(parent);
}

#else   // no Qt5DBus

QString findBluetoothAdapter(QString *reason)
{
    if (reason)
        *reason = QStringLiteral("built without D-Bus support");
    return QString();
}

QString bluetoothAdapterAddress() { return QString(); }

QString findLeAdvertisingAdapter(QString *reason)
{
    if (reason)
        *reason = QStringLiteral("built without D-Bus support");
    return QString();
}

BleAdvertiser *createBleAdvertiser(QObject *parent)
{
    return new NoOpBleAdvertiser(QStringLiteral("built without D-Bus support"), parent);
}

BleScanner *createBleScanner(QObject *parent)
{
    return new NoOpBleScanner(QStringLiteral("built without D-Bus support"), parent);
}

#endif

} // namespace QuickShare
} // namespace MediaShare

#ifdef QUICKSHARE_HAVE_DBUS
#include "blez.moc"
#endif
