// mediashare-btd: privileged helper that keeps the Bluetooth adapter connectable while Quick Share
// is receiving. Without it an Android phone cannot open the RFCOMM link to us: the adapter is not
// discoverable, so it never answers a page, and BlueZ refuses the Discoverable write from the
// unprivileged user. Contract: docs/quickshare-bluetooth-addon-api.md.
//
// Lease model: a caller holds the adapter connectable for as long as its D-Bus connection lives or
// until it calls ReleaseConnectable. The first holder makes the adapter discoverable (no timeout);
// the last one restores the previous state. The previous state is also written to disk, so a
// crash of this service is repaired by the next start.
//
// Wi-Fi join lease: connman refuses Connect/SetProperty/Remove on a Wi-Fi service to unprivileged
// callers (PermissionDenied), so JoinWifi does the join as root and LeaveWifi (or the caller's
// disconnect) forgets that network again and reconnects the previous one. Also persisted on disk.
//
// Wi-Fi offer lease (API version 3): OfferWifi creates an access point on a new virtual interface
// (p2p-ms0, the name must start with "p2p" so connman leaves it alone) through the system
// wpa_supplicant, gives it 192.168.49.1 and runs a second udhcpd on it. ReleaseWifiOffer (or the
// caller's disconnect, SIGTERM, or the repair at the next start) tears all of that down again. The
// state is written to disk before anything is created. Never touches p2p1, wlan0 or the usb0 DHCP
// server.
//
// When the add-on ships its own P2P-enabled wpa_supplicant (/usr/libexec/mediashare-btd), OfferWifi
// instead starts a separate instance of it on p2p0 (own control directory, configuration and pid
// file) and creates a real Wi-Fi Direct group owner with p2p_group_add. Android joins a Quick Share
// Wi-Fi Direct offer as a P2P client and ignores networks without a P2P IE, which the plain access
// point above does not have. Teardown stops that instance, deletes its group interface and sets p2p0
// back to its P2P-client type. The system wpa_supplicant (built without P2P) is not involved.

#include "wifiscanplan.h"

#include <QCoreApplication>
#include <QDBusAbstractAdaptor>
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusContext>
#include <QDBusInterface>
#include <QDBusMetaType>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusMessage>
#include <QDBusReply>
#include <QElapsedTimer>
#include <QDBusServiceWatcher>
#include <QDBusVariant>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QFileInfo>
#include <QPointer>
#include <QProcess>
#include <QRegularExpression>
#include <QSet>
#include <QSocketNotifier>
#include <QStandardPaths>
#include <QTimer>
#include <QThread>
#include <QVariantMap>
#include <QTextStream>

#include <csignal>
#include <cstdio>
#include <fcntl.h>

#include <sys/types.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <signal.h>
#include <unistd.h>

// One scan channel of wpa_supplicant's Scan(): (frequency MHz, width MHz).
struct ScanChannel {
    uint freq = 0;
    uint width = 20;
};

Q_DECLARE_METATYPE(ScanChannel)
Q_DECLARE_METATYPE(QList<ScanChannel>)

QDBusArgument &operator<<(QDBusArgument &a, const ScanChannel &c)
{
    a.beginStructure();
    a << c.freq << c.width;
    a.endStructure();
    return a;
}

const QDBusArgument &operator>>(const QDBusArgument &a, ScanChannel &c)
{
    a.beginStructure();
    a >> c.freq >> c.width;
    a.endStructure();
    return a;
}

namespace {

const char ServiceName[] = "org.mediashare.Bluetooth";
const char ObjectPath[] = "/org/mediashare/Bluetooth";
const char BluezService[] = "org.bluez";
const char AdapterIface[] = "org.bluez.Adapter1";
const uint ApiVersion = 5;       // 5: non-disruptive p2p0 JoinWifi

typedef QMap<QString, QVariantMap> InterfaceMap;
typedef QMap<QDBusObjectPath, InterfaceMap> ManagedObjects;

QString stateFilePath(const QString &name = QStringLiteral("previous-adapter-state"))
{
    const QString dir = qEnvironmentVariableIsSet("STATE_DIRECTORY")
        ? QString::fromLocal8Bit(qgetenv("STATE_DIRECTORY")).section(QLatin1Char(':'), 0, 0)
        : QStringLiteral("/var/lib/mediashare-btd");
    QDir().mkpath(dir);
    return dir + QLatin1Char('/') + name;
}

void wlog(const QString &text)
{
    fprintf(stderr, "mediashare-btd: wifi: %s\n", qPrintable(text));
    fflush(stderr);
}

const char ConnmanService[] = "net.connman";
const char ManagerIface[] = "net.connman.Manager";
const char ConnServiceIface[] = "net.connman.Service";
const char TechIface[] = "net.connman.Technology";
const char WifiTech[] = "/net/connman/technology/wifi";
const int MaxScans = 4;
const int ScanRetryMs = 2000;
const int ConnectMs = 25000;
const int JoinTotalMs = 37000;      // the client waits 40 s
const int PollMs = 500;
const int DirectedScanMs = 2000;    // wait this long for ScanDone of one directed scan
const int DirectedRetryMs = 400;    // pause between directed scans
const int ScanBusyRetryMs = 300;    // wpa_supplicant rejected Scan because another scan is running
const int MaxDirectedOnFreq = 8;    // phase 1: the offered channel alone (about 5 s)
const int ListWaitMs = 1000;        // wpa_supplicant saw the SSID: wait this long for connman to list it
const int MaxNudges = 2;            // then connman Technology.Scan at most twice
const int ScanBudgetMs = JoinTotalMs - 10000;   // stop scanning at 27 s, leaving time for Connect

QString wifiStatePath() { return stateFilePath(QStringLiteral("wifi-join-state")); }

bool isUp(const QString &state)
{
    return state == QLatin1String("ready") || state == QLatin1String("online");
}

struct Svc {
    QString path;
    QVariantMap props;
};

QDBusMessage connmanCall(const QString &path, const char *iface, const QString &method,
                         const QVariantList &args = QVariantList(), int timeoutMs = 5000)
{
    QDBusMessage m = QDBusMessage::createMethodCall(QLatin1String(ConnmanService), path,
                                                    QLatin1String(iface), method);
    m.setArguments(args);
    const QDBusMessage reply = QDBusConnection::systemBus().call(m, QDBus::Block, timeoutMs);
    if (reply.type() == QDBusMessage::ErrorMessage)
        wlog(QStringLiteral("%1 %2 failed: %3: %4").arg(method, path, reply.errorName(), reply.errorMessage()));
    return reply;
}

QList<Svc> connmanServices()
{
    QList<Svc> out;
    const QDBusMessage reply = connmanCall(QStringLiteral("/"), ManagerIface, QStringLiteral("GetServices"));
    if (reply.type() != QDBusMessage::ReplyMessage || reply.arguments().isEmpty())
        return out;
    const QDBusArgument arg = reply.arguments().at(0).value<QDBusArgument>();
    arg.beginArray();
    while (!arg.atEnd()) {
        Svc s;
        QDBusObjectPath p;
        QVariantMap props;
        arg.beginStructure();
        arg >> p >> props;
        arg.endStructure();
        s.path = p.path();
        s.props = props;
        out << s;
    }
    arg.endArray();
    return out;
}

QString connmanState(const QString &path)
{
    const QDBusMessage reply = connmanCall(path, ConnServiceIface, QStringLiteral("GetProperties"));
    if (reply.type() != QDBusMessage::ReplyMessage || reply.arguments().isEmpty())
        return QString();
    const QVariantMap props = qdbus_cast<QVariantMap>(reply.arguments().at(0).value<QDBusArgument>());
    return props.value(QStringLiteral("State")).toString();
}

// Client power save on the station interface is switched off while a join is held, to avoid its
// wake-up latency while the group carries data. Empty ifname: nothing to restore.
bool runIw(const QStringList &args, QString *out)
{
    QString exe = QStandardPaths::findExecutable(QStringLiteral("iw"));
    if (exe.isEmpty() && QFileInfo::exists(QStringLiteral("/usr/sbin/iw")))
        exe = QStringLiteral("/usr/sbin/iw");
    if (exe.isEmpty()) {
        *out = QStringLiteral("iw is not installed");
        return false;
    }
    QProcess p;
    p.setProcessChannelMode(QProcess::MergedChannels);
    p.start(exe, args);
    bool ok = p.waitForStarted(5000) && p.waitForFinished(5000);
    if (!ok)
        p.kill();
    ok = ok && p.exitStatus() == QProcess::NormalExit && p.exitCode() == 0;
    *out = QString::fromLocal8Bit(p.readAll()).trimmed();
    return ok;
}

// Empty (open network), 8..63 printable ASCII characters, or exactly 64 hex digits.
bool validPassphrase(const QString &pass)
{
    if (pass.isEmpty())
        return true;
    if (pass.size() == 64)
        return QRegularExpression(QStringLiteral("^[0-9A-Fa-f]{64}$")).match(pass).hasMatch();
    if (pass.size() < 8 || pass.size() > 63)
        return false;
    for (const QChar c : pass) {
        if (c.unicode() < 0x20 || c.unicode() > 0x7e)
            return false;
    }
    return true;
}

bool validIfname(const QString &name)
{
    return QRegularExpression(QStringLiteral("^[A-Za-z0-9_.-]{1,15}$")).match(name).hasMatch();
}

// The station interface of a connman service: Ethernet.Interface, else wlan0.
QString serviceIfname(const QString &path)
{
    QString name;
    const QDBusMessage reply = connmanCall(path, ConnServiceIface, QStringLiteral("GetProperties"));
    if (reply.type() == QDBusMessage::ReplyMessage && !reply.arguments().isEmpty()) {
        const QVariantMap props = qdbus_cast<QVariantMap>(reply.arguments().at(0).value<QDBusArgument>());
        QVariant eth = props.value(QStringLiteral("Ethernet"));
        if (eth.userType() == qMetaTypeId<QDBusVariant>())
            eth = eth.value<QDBusVariant>().variant();
        if (eth.userType() == qMetaTypeId<QDBusArgument>())
            name = qdbus_cast<QVariantMap>(eth.value<QDBusArgument>()).value(QStringLiteral("Interface")).toString();
        else
            name = eth.toMap().value(QStringLiteral("Interface")).toString();
    }
    return validIfname(name) ? name : QStringLiteral("wlan0");
}

// Switches power save off. Returns the previous value ("on" or "off"), empty when it could not be read.
// With force=true, toggles on->off when cfg80211 already reports "off" because drivers like MediaTek
// gen4m enable firmware Fast PSP on P2P GC EAPOL completion without updating wdev->ps, and nl80211
// ignores set_power_mgmt when the requested state already matches wdev->ps.
QString powerSaveOff(const QString &ifname, bool force = false)
{
    QString out;
    if (!runIw(QStringList() << QStringLiteral("dev") << ifname << QStringLiteral("get") << QStringLiteral("power_save"), &out)) {
        wlog(QStringLiteral("power save: cannot read on %1: %2").arg(ifname, out));
        return QString();
    }
    const QRegularExpressionMatch m = QRegularExpression(QStringLiteral("Power save:\\s*(on|off)")).match(out);
    if (!m.hasMatch()) {
        wlog(QStringLiteral("power save: unexpected output on %1: %2").arg(ifname, out));
        return QString();
    }
    const QString was = m.captured(1);
    if (was == QLatin1String("off") && force) {
        runIw(QStringList() << QStringLiteral("dev") << ifname << QStringLiteral("set")
                            << QStringLiteral("power_save") << QStringLiteral("on"), &out);
    }
    if (was == QLatin1String("on") || force) {
        if (!runIw(QStringList() << QStringLiteral("dev") << ifname << QStringLiteral("set")
                                 << QStringLiteral("power_save") << QStringLiteral("off"), &out)) {
            wlog(QStringLiteral("power save: cannot switch off on %1: %2").arg(ifname, out));
            return QString();
        }
    }
    wlog(QStringLiteral("power save off on %1 (was %2)").arg(ifname, was));
    return was;
}

void powerSaveRestore(const QString &ifname, const QString &was)
{
    if (was != QLatin1String("on") || !validIfname(ifname))
        return;
    QString out;
    if (runIw(QStringList() << QStringLiteral("dev") << ifname << QStringLiteral("set")
                            << QStringLiteral("power_save") << QStringLiteral("on"), &out))
        wlog(QStringLiteral("power save restored to on on %1").arg(ifname));
    else
        wlog(QStringLiteral("power save: cannot restore on %1: %2").arg(ifname, out));
}

// Forget the joined service and reconnect the previous one. Disconnect and Remove block; the final
// Connect is only sent asynchronously while the event loop runs, else (exit, repair at start) it waits.
// A saved power save value is restored first.
void undoJoin(const QString &previous, const QString &joined, bool loopRunning,
              const QString &ifname = QString(), const QString &powerSave = QString())
{
    powerSaveRestore(ifname, powerSave);    // before the previous network is reconnected
    if (!joined.isEmpty() && joined != previous) {
        wlog(QStringLiteral("forgetting %1").arg(joined));
        connmanCall(joined, ConnServiceIface, QStringLiteral("Disconnect"));
        connmanCall(joined, ConnServiceIface, QStringLiteral("Remove"));
    }
    if (!previous.isEmpty() && joined.isEmpty() && isUp(connmanState(previous))) {
        wlog(QStringLiteral("previous network still connected"));
    } else if (!previous.isEmpty()) {
        wlog(QStringLiteral("reconnecting %1").arg(previous));
        if (loopRunning) {
            QDBusMessage m = QDBusMessage::createMethodCall(QLatin1String(ConnmanService), previous,
                                                            QLatin1String(ConnServiceIface), QStringLiteral("Connect"));
            QDBusConnection::systemBus().asyncCall(m, 30000);
        } else {
            connmanCall(previous, ConnServiceIface, QStringLiteral("Connect"), QVariantList(), 30000);
        }
    }
}

const char WpaService[] = "fi.w1.wpa_supplicant1";
const char WpaPath[] = "/fi/w1/wpa_supplicant1";
const char WpaIface[] = "fi.w1.wpa_supplicant1";
const char WpaIfIface[] = "fi.w1.wpa_supplicant1.Interface";

// Arguments are never logged: AddNetwork carries the passphrase.
QDBusMessage wpaCall(const QString &path, const char *iface, const QString &method,
                     const QVariantList &args = QVariantList())
{
    QDBusMessage m = QDBusMessage::createMethodCall(QLatin1String(WpaService), path, QLatin1String(iface), method);
    m.setArguments(args);
    const QDBusMessage reply = QDBusConnection::systemBus().call(m, QDBus::Block, 5000);
    if (reply.type() == QDBusMessage::ErrorMessage)
        wlog(QStringLiteral("wpa_supplicant %1 failed: %2: %3").arg(method, reply.errorName(), reply.errorMessage()));
    return reply;
}

QString stateDir() { return QFileInfo(wifiStatePath()).absolutePath(); }

QString tool(const QString &name)
{
    return QStandardPaths::findExecutable(name, QStringList() << QStringLiteral("/usr/sbin") << QStringLiteral("/sbin")
                                                              << QStringLiteral("/usr/bin") << QStringLiteral("/bin"));
}

// Runs a tool with an argument list (never a shell). True when it exits normally with code 0.
bool run(const QString &name, const QStringList &args, QString *out = nullptr, int timeoutMs = 5000)
{
    const QString exe = name.startsWith(QLatin1Char('/')) ? name : tool(name);
    if (exe.isEmpty()) {
        if (out)
            *out = name + QStringLiteral(" is not installed");
        return false;
    }
    QProcess p;
    p.setProcessChannelMode(QProcess::MergedChannels);
    p.start(exe, args);
    bool ok = p.waitForStarted(timeoutMs) && p.waitForFinished(timeoutMs);
    if (!ok)
        p.kill();
    ok = ok && p.exitStatus() == QProcess::NormalExit && p.exitCode() == 0;
    if (out)
        *out = QString::fromLocal8Bit(p.readAll()).trimmed();
    return ok;
}

bool writeProtectedFile(const QString &path, const QByteArray &data)
{
    const QByteArray native = QFile::encodeName(path);
    const int fd = ::open(native.constData(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC | O_NOFOLLOW,
                          S_IRUSR | S_IWUSR);
    if (fd < 0)
        return false;
    if (::fchmod(fd, S_IRUSR | S_IWUSR) != 0) {
        ::close(fd);
        return false;
    }
    QFile file;
    if (!file.open(fd, QIODevice::WriteOnly, QFileDevice::AutoCloseHandle)) {
        ::close(fd);
        return false;
    }
    return file.write(data) == data.size() && file.flush();
}

bool pidIsOurs(qint64 pid, const char *marker = "udhcpd-p2p.conf")
{
    QFile f(QStringLiteral("/proc/%1/cmdline").arg(pid));
    return pid > 1 && f.open(QIODevice::ReadOnly) && f.readAll().contains(marker);
}

void stopHelperProcess(QProcess *own, const QString &pidPath, const char *marker, int waitMs, qint64 knownPid = 0)
{
    if (own && own->state() != QProcess::NotRunning) {
        own->terminate();
        if (!own->waitForFinished(waitMs)) {
            own->kill();
            own->waitForFinished(1000);
        }
    }
    qint64 pid = knownPid;
    if (!pidIsOurs(pid, marker) && !pidPath.isEmpty()) {
        QFile pf(pidPath);
        pid = pf.open(QIODevice::ReadOnly) ? pf.readAll().trimmed().toLongLong() : 0;
    }
    if (pidIsOurs(pid, marker)) {
        ::kill(pid_t(pid), SIGTERM);
        const int steps = qMax(1, waitMs / 100);
        for (int i = 0; i < steps && QFileInfo::exists(QStringLiteral("/proc/%1").arg(pid)); ++i)
            QThread::msleep(100);
        if (pidIsOurs(pid, marker))
            ::kill(pid_t(pid), SIGKILL);
    }
}

// The add-on's own P2P-enabled wpa_supplicant (hostap) and its client.
const char P2pSupplicant[] = "/usr/libexec/mediashare-btd/wpa_supplicant";
const char P2pCli[] = "/usr/libexec/mediashare-btd/wpa_cli";
const char P2pDhcpScript[] = "/usr/libexec/mediashare-btd/udhcpc-script";
const char P2pCtrlDir[] = "/run/mediashare-btd-p2p";
const char P2pJoinCtrlDir[] = "/run/mediashare-btd-p2p-join";
const char P2pDevice[] = "p2p0";            // the driver's spare P2P-client netdev
const char P2pJoinIf[] = "p2p-msj0";        // virtual P2P-client role netdev (starts with "p2p" so connman ignores it)
const char P2pGroupPrefix[] = "p2p-p2p0-";  // wpa_supplicant names the group interface p2p-p2p0-<n>

QString p2pJoinConfPath() { return stateDir() + QStringLiteral("/p2p-join-supplicant.conf"); }
QString p2pJoinPidPath() { return stateDir() + QStringLiteral("/p2p-join-supplicant.pid"); }
QString p2pJoinDhcpPidPath() { return stateDir() + QStringLiteral("/udhcpc-p2p-join.pid"); }

// One control command to the own wpa_supplicant; returns its reply. Never log a reply: it may hold
// the passphrase.
QString p2pCtrl(const QString &ifname, const QStringList &cmd, const char *ctrlDir = P2pCtrlDir)
{
    QString out;
    run(QLatin1String(P2pCli), QStringList() << QStringLiteral("-p") << QLatin1String(ctrlDir)
                                             << QStringLiteral("-i") << ifname << cmd, &out);
    return out;
}

// "key=value" lines of a wpa_cli reply.
QMap<QString, QString> p2pFields(const QString &reply)
{
    QMap<QString, QString> m;
    for (const QString &line : reply.split(QLatin1Char('\n'))) {
        const int eq = line.indexOf(QLatin1Char('='));
        if (eq > 0)
            m.insert(line.left(eq), line.mid(eq + 1).trimmed());
    }
    return m;
}

// The interface type as iw prints it ("P2P-client", "managed", ...), empty when it does not exist.
QString ifType(const QString &ifname)
{
    QString out;
    if (!run(QStringLiteral("iw"), QStringList() << QStringLiteral("dev") << ifname << QStringLiteral("info"), &out))
        return QString();
    return QRegularExpression(QStringLiteral("\\btype (\\S+)")).match(out).captured(1);
}

void restoreP2pDeviceType()
{
    QString out;
    const QString dev = QLatin1String(P2pDevice);
    const QString type = ifType(dev);
    if (!type.isEmpty() && type != QLatin1String("P2P-client")) {
        wlog(QStringLiteral("restoring %1 type (was %2)").arg(dev, type));
        run(QStringLiteral("ifconfig"), QStringList() << dev << QStringLiteral("down"), &out);
        run(QStringLiteral("iw"), QStringList() << QStringLiteral("dev") << dev << QStringLiteral("set")
                                                << QStringLiteral("type") << QStringLiteral("__p2pcl"), &out);
    }
}

bool p2pAvailable()
{
    return QFileInfo(QLatin1String(P2pSupplicant)).isExecutable() && QFileInfo(QLatin1String(P2pCli)).isExecutable()
           && ifType(QLatin1String(P2pDevice)) == QLatin1String("P2P-client");
}

bool p2pJoinSupported()
{
    return QFileInfo(QLatin1String(P2pSupplicant)).isExecutable()
           && QFileInfo(QLatin1String(P2pCli)).isExecutable()
           && QFileInfo(QLatin1String(P2pDhcpScript)).isExecutable()
           && !tool(QStringLiteral("udhcpc")).isEmpty()
           && !tool(QStringLiteral("ifconfig")).isEmpty()
           && !tool(QStringLiteral("ip")).isEmpty()
           && !tool(QStringLiteral("iw")).isEmpty()
           && QFileInfo::exists(QStringLiteral("/sys/class/net/%1").arg(QLatin1String(P2pDevice)));
}

QString wlanPhy()
{
    QFile phyFile(QStringLiteral("/sys/class/net/wlan0/phy80211/name"));
    const QString phy = phyFile.open(QIODevice::ReadOnly) ? QString::fromLatin1(phyFile.readAll()).trimmed() : QString();
    return QRegularExpression(QStringLiteral("^phy[0-9]+$")).match(phy).hasMatch() ? phy : QString();
}

bool p2pJoinAvailable()
{
    return p2pJoinSupported() && !wlanPhy().isEmpty()
           && ifType(QLatin1String(P2pDevice)) == QLatin1String("P2P-client");
}

bool p2pJoinLeftover()
{
    return QFileInfo::exists(p2pJoinPidPath()) || QFileInfo::exists(p2pJoinConfPath())
           || QFileInfo::exists(p2pJoinDhcpPidPath()) || QDir(QLatin1String(P2pJoinCtrlDir)).exists()
           || QFileInfo::exists(QStringLiteral("/sys/class/net/%1").arg(QLatin1String(P2pJoinIf)));
}

void teardownP2pJoin(QProcess *ownDhcp, QProcess *ownSupp, const QString &ifname = QString())
{
    stopHelperProcess(ownDhcp, p2pJoinDhcpPidPath(), "udhcpc-p2p-join.pid", 2000);
    stopHelperProcess(ownSupp, p2pJoinPidPath(), "p2p-join-supplicant.conf", 3000);
    QString out;
    const QString joinIf = QLatin1String(P2pJoinIf);
    const bool hadVirtual = QFileInfo::exists(QStringLiteral("/sys/class/net/%1").arg(joinIf));
    if (hadVirtual) {
        run(QStringLiteral("ip"), QStringList() << QStringLiteral("addr") << QStringLiteral("flush")
                                                << QStringLiteral("dev") << joinIf, &out);
        run(QStringLiteral("ifconfig"), QStringList() << joinIf << QStringLiteral("down"), &out);
        run(QStringLiteral("iw"), QStringList() << QStringLiteral("dev") << joinIf
                                                << QStringLiteral("del"), &out);
    }
    if (!hadVirtual || ifname == QLatin1String(P2pDevice)) {
        run(QStringLiteral("ip"), QStringList() << QStringLiteral("addr") << QStringLiteral("flush")
                                                << QStringLiteral("dev") << QLatin1String(P2pDevice), &out);
        run(QStringLiteral("ifconfig"), QStringList() << QLatin1String(P2pDevice) << QStringLiteral("down"), &out);
        restoreP2pDeviceType();
    }
    QDir(QLatin1String(P2pJoinCtrlDir)).removeRecursively();
    QFile::remove(p2pJoinConfPath());
    QFile::remove(p2pJoinPidPath());
    QFile::remove(p2pJoinDhcpPidPath());
    QFile::remove(wifiStatePath());
}

// One Wi-Fi join at a time, driven by the event loop. finished() is emitted once per start().
class WifiLease : public QObject
{
    Q_OBJECT
public:
    explicit WifiLease(QObject *parent = nullptr) : QObject(parent)
    {
        m_poll.setInterval(PollMs);
        connect(&m_poll, &QTimer::timeout, this, &WifiLease::poll);
        m_total.setSingleShot(true);
        connect(&m_total, &QTimer::timeout, this, [this] {
            finish(false, QStringLiteral("timed out joining ") + m_ssid);
        });
        m_scanTimer.setSingleShot(true);
        connect(&m_scanTimer, &QTimer::timeout, this, [this] { scanEnded(true); });
        connect(&m_dhcp, static_cast<void (QProcess::*)(int, QProcess::ExitStatus)>(&QProcess::finished),
                this, &WifiLease::onDhcpFinished);
    }

    ~WifiLease() override { stopScanning(); }

    bool busy() const { return m_busy; }

    void start(const QString &ssid, const QString &pass, uint freq)
    {
        ++m_gen;
        stopScanning();
        if (p2pJoinLeftover())
            teardownP2pJoin(&m_dhcp, &m_supp);
        m_busy = true;
        m_joining = true;
        m_p2pJoin = false;
        m_widenedScan = false;
        m_dhcpStarted = false;
        m_ssid = ssid;
        m_pass = pass;
        m_service.clear();
        m_previous.clear();
        m_ifname.clear();
        m_powerSave.clear();
        m_scans = 0;
        m_scanPending = m_seen = false;
        m_batchPos = m_phase1Left = m_nudges = 0;
        m_clock.start();
        m_ssidBytes = ssid.toUtf8();
        m_freq = WifiScanPlan::validFrequency(freq) ? freq : 0;
        wlog(QStringLiteral("join %1 (%2)").arg(ssid, m_freq ? QStringLiteral("%1 MHz, directed scan").arg(m_freq)
                                                             : QStringLiteral("unknown frequency")));
        const QList<Svc> all = connmanServices();
        for (const Svc &s : all) {
            if (s.props.value(QStringLiteral("Type")).toString() == QLatin1String("wifi")
                && isUp(s.props.value(QStringLiteral("State")).toString())) {
                m_previous = s.path;
                wlog(QStringLiteral("previous network %1 (%2)")
                         .arg(s.props.value(QStringLiteral("Name")).toString(), s.path));
                break;
            }
        }
        m_total.start(JoinTotalMs);

        if (p2pJoinAvailable()) {
            const QString phy = wlanPhy();
            QString out;
            QString joinIf = QLatin1String(P2pJoinIf);
            if (!run(QStringLiteral("iw"), QStringList() << QStringLiteral("phy") << phy << QStringLiteral("interface")
                                                         << QStringLiteral("add") << joinIf
                                                         << QStringLiteral("type") << QStringLiteral("__p2pcl"), &out)) {
                wlog(QStringLiteral("cannot create %1 on %2 (%3), falling back to %4")
                         .arg(joinIf, phy, out.trimmed(), QLatin1String(P2pDevice)));
                joinIf = QLatin1String(P2pDevice);
            } else {
                wlog(QStringLiteral("created %1 on %2").arg(joinIf, phy));
            }
            m_p2pJoin = true;
            m_ifname = joinIf;
            m_previous.clear();
            saveToDisk();
            QDir(QLatin1String(P2pJoinCtrlDir)).removeRecursively();
            if (!writeP2pJoinConf(m_freq)) {
                finish(false, QStringLiteral("cannot write the Wi-Fi join configuration"));
                return;
            }
            m_supp.setProcessChannelMode(QProcess::ForwardedChannels);
            m_supp.start(QLatin1String(P2pSupplicant),
                         QStringList() << QStringLiteral("-i") << m_ifname
                                       << QStringLiteral("-D") << QStringLiteral("nl80211")
                                       << QStringLiteral("-c") << p2pJoinConfPath()
                                       << QStringLiteral("-P") << p2pJoinPidPath());
            if (!m_supp.waitForStarted(3000)) {
                finish(false, QStringLiteral("%1 wpa_supplicant did not start").arg(m_ifname));
                return;
            }
            wlog(QStringLiteral("p2p wpa_supplicant started on %1").arg(m_ifname));
            m_poll.start();
            return;
        }
        if (!m_previous.isEmpty()) {
            finish(false, QStringLiteral("cannot join Wi-Fi without p2p0 while connected to a Wi-Fi network"));
            return;
        }

        const QString ifname = m_previous.isEmpty() ? QStringLiteral("wlan0") : serviceIfname(m_previous);
        const QDBusMessage gi = wpaCall(QLatin1String(WpaPath), WpaIface, QStringLiteral("GetInterface"),
                                        QVariantList() << ifname);
        if (gi.type() != QDBusMessage::ReplyMessage || gi.arguments().isEmpty()) {
            wlog(QStringLiteral("wpa_supplicant interface for %1 not found, falling back to connman scans").arg(ifname));
            scan();
            return;
        }
        m_wpaIf = gi.arguments().at(0).value<QDBusObjectPath>().path();
        QDBusConnection bus = QDBusConnection::systemBus();
        bus.connect(QLatin1String(WpaService), m_wpaIf, QLatin1String(WpaIfIface), QStringLiteral("ScanDone"),
                    this, SLOT(onScanDone(bool)));
        bus.connect(QLatin1String(WpaService), m_wpaIf, QLatin1String(WpaIfIface), QStringLiteral("BSSAdded"),
                    this, SLOT(onBssAdded(QDBusObjectPath,QVariantMap)));
        m_signals = true;
        m_phase1Left = m_freq ? MaxDirectedOnFreq : 0;
        m_batches = WifiScanPlan::fallbackBatches(m_freq);
        scanStep();
    }

    // Ends the lease: forgets the joined network and goes back to the previous one (or tears down p2p0).
    void leave(bool loopRunning = true)
    {
        const bool wasJoining = m_joining;
        ++m_gen;
        stopScanning();
        m_poll.stop();
        m_total.stop();
        m_joining = false;
        m_dhcpStarted = false;
        if (!m_busy) {
            if (p2pJoinLeftover())
                teardownP2pJoin(&m_dhcp, &m_supp);
            return;
        }
        wlog(QStringLiteral("leave %1").arg(m_ssid));
        const QString previous = m_previous, joined = m_service, ifname = m_ifname, powerSave = m_powerSave;
        const bool p2pJoin = m_p2pJoin;
        m_p2pJoin = false;
        m_busy = false;
        m_service.clear();
        m_previous.clear();
        m_ifname.clear();
        m_powerSave.clear();
        if (p2pJoin || p2pJoinLeftover()) {
            powerSaveRestore(ifname, powerSave);
            teardownP2pJoin(&m_dhcp, &m_supp, ifname);
        } else {
            undoJoin(previous, joined, loopRunning, ifname, powerSave);
            QFile::remove(wifiStatePath());
        }
        if (wasJoining)
            emit finished(false, QStringLiteral("join cancelled"));
    }

    // Repairs what a crashed run left behind.
    static void repairFromDisk()
    {
        QFile f(wifiStatePath());
        if (!f.open(QIODevice::ReadOnly)) {
            if (p2pJoinLeftover()) {
                wlog(QStringLiteral("repairing p2p0 join state left by an earlier run"));
                teardownP2pJoin(nullptr, nullptr);
            }
            return;
        }
        QTextStream in(&f);
        const QString previous = in.readLine();
        const QString joined = in.readLine();
        const QString ifname = in.readLine();
        const QString powerSave = in.readLine();
        const bool p2pJoin = in.readLine().toInt() != 0;
        f.close();
        wlog(QStringLiteral("repairing Wi-Fi state left by an earlier run"));
        if (p2pJoin || p2pJoinLeftover()) {
            powerSaveRestore(ifname, powerSave);
            teardownP2pJoin(nullptr, nullptr, ifname);
        } else {
            undoJoin(previous, joined, false, ifname, powerSave);
            QFile::remove(wifiStatePath());
        }
    }

signals:
    void finished(bool ok, const QString &reason);

private slots:
    void onScanDone(bool) { scanEnded(false); }

    void onBssAdded(const QDBusObjectPath &, const QVariantMap &props)
    {
        if (!m_joining || !m_service.isEmpty() || props.value(QStringLiteral("SSID")).toByteArray() != m_ssidBytes)
            return;
        m_seen = true;
        wlog(QStringLiteral("wpa_supplicant sees %1 on %2 MHz, signal %3 dBm")
                 .arg(QString::fromUtf8(m_ssidBytes)).arg(props.value(QStringLiteral("Frequency")).toUInt())
                 .arg(props.value(QStringLiteral("Signal")).toInt()));
    }

private:
    // Frequency-directed join: SSID-directed scans through wpa_supplicant (at most MaxScanChannels
    // channels each), then connman's service list. Nothing persistent is added to wpa_supplicant.
    void stopScanning()
    {
        m_scanTimer.stop();
        m_scanPending = false;
        if (!m_signals)
            return;
        QDBusConnection bus = QDBusConnection::systemBus();
        bus.disconnect(QLatin1String(WpaService), m_wpaIf, QLatin1String(WpaIfIface), QStringLiteral("ScanDone"),
                       this, SLOT(onScanDone(bool)));
        bus.disconnect(QLatin1String(WpaService), m_wpaIf, QLatin1String(WpaIfIface), QStringLiteral("BSSAdded"),
                       this, SLOT(onBssAdded(QDBusObjectPath,QVariantMap)));
        m_signals = false;
    }

    void later(int ms, void (WifiLease::*step)())
    {
        const uint gen = m_gen;
        QTimer::singleShot(ms, this, [this, gen, step] {
            if (gen == m_gen && m_joining)
                (this->*step)();
        });
    }

    void scanStep()
    {
        if (!m_joining)
            return;
        if (m_clock.elapsed() >= ScanBudgetMs) {
            finish(false, QStringLiteral("network %1 not found (%2 directed scans, %3 and the fallback channels)")
                              .arg(QString::fromUtf8(m_ssidBytes)).arg(m_scans)
                              .arg(m_freq ? QStringLiteral("%1 MHz").arg(m_freq) : QStringLiteral("unknown")));
            return;
        }
        const bool phase1 = m_phase1Left > 0;
        QList<uint> channels;
        if (phase1) {
            channels << m_freq;
            --m_phase1Left;
        } else {
            channels = m_batches.at(m_batchPos++ % m_batches.size());
        }
        Q_ASSERT(channels.size() <= WifiScanPlan::MaxScanChannels);
        QList<ScanChannel> list;
        QStringList names;
        for (uint f : channels) {
            ScanChannel c;
            c.freq = f;
            list << c;
            names << QString::number(f);
        }
        QVariantMap args;
        args.insert(QStringLiteral("Type"), QStringLiteral("active"));
        args.insert(QStringLiteral("SSIDs"), QVariant::fromValue(QList<QByteArray>() << m_ssidBytes));
        args.insert(QStringLiteral("Channels"), QVariant::fromValue(list));
        args.insert(QStringLiteral("AllowRoam"), false);
        m_seen = false;
        const QDBusMessage r = wpaCall(m_wpaIf, WpaIfIface, QStringLiteral("Scan"), QVariantList() << args);
        if (r.type() == QDBusMessage::ErrorMessage) {
            if (r.errorName().endsWith(QLatin1String("ScanError")) || r.errorMessage().contains(QLatin1String("rejected"))) {
                if (phase1)
                    ++m_phase1Left;
                else
                    --m_batchPos;
                later(ScanBusyRetryMs, &WifiLease::scanStep);
            } else {
                later(DirectedRetryMs, &WifiLease::scanStep);
            }
            return;
        }
        ++m_scans;
        m_scanPending = true;
        m_scanStartedMs = m_clock.elapsed();
        m_scanTimer.start(DirectedScanMs);
        wlog(QStringLiteral("directed scan %1 on %2 MHz").arg(m_scans).arg(names.join(QLatin1Char(','))));
    }

    void scanEnded(bool timedOut)
    {
        if (!m_scanPending)
            return;     // connman's own scans also emit ScanDone
        m_scanPending = false;
        m_scanTimer.stop();
        if (!m_joining)
            return;
        wlog(QStringLiteral("directed scan %1 done in %2 ms (seen: %3)%4")
                 .arg(m_scans).arg(m_clock.elapsed() - m_scanStartedMs).arg(m_seen ? "yes" : "no",
                                                                               timedOut ? " timed out" : ""));
        if (findService()) {
            connectService();
            return;
        }
        if (m_seen)
            listWait(m_gen, 0);
        else
            later(DirectedRetryMs, &WifiLease::scanStep);
    }

    // wpa_supplicant saw the SSID: give connman a moment to list it, then nudge it with a scan.
    void listWait(uint gen, int waited)
    {
        if (gen != m_gen || !m_joining)
            return;
        if (findService()) {
            connectService();
            return;
        }
        if (waited < ListWaitMs) {
            QTimer::singleShot(100, this, [this, gen, waited] { listWait(gen, waited + 100); });
            return;
        }
        nudge(gen);
    }

    void nudge(uint gen)
    {
        if (gen != m_gen || !m_joining)
            return;
        if (m_nudges >= MaxNudges) {
            wlog(QStringLiteral("%1 seen by wpa_supplicant but connman does not list it").arg(QString::fromUtf8(m_ssidBytes)));
            later(DirectedRetryMs, &WifiLease::scanStep);
            return;
        }
        ++m_nudges;
        wlog(QStringLiteral("connman scan %1/%2 to pick up the group").arg(m_nudges).arg(MaxNudges));
        QDBusMessage m = QDBusMessage::createMethodCall(QLatin1String(ConnmanService), QLatin1String(WifiTech),
                                                        QLatin1String(TechIface), QStringLiteral("Scan"));
        auto *w = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(m, 8000), this);
        connect(w, &QDBusPendingCallWatcher::finished, this, [this, w, gen] {
            w->deleteLater();
            if (gen != m_gen || !m_joining)
                return;
            if (findService())
                connectService();
            else
                nudge(gen);
        });
    }

    // Looks the SSID up in connman's service list. Never matches a saved or previous network.
    bool findService()
    {
        const QList<Svc> all = connmanServices();
        for (const Svc &s : all) {
            if (s.props.value(QStringLiteral("Type")).toString() != QLatin1String("wifi"))
                continue;
            if (s.path == m_previous || s.props.value(QStringLiteral("Favorite")).toBool())
                continue;
            if (s.props.value(QStringLiteral("Name")).toString() == m_ssid) {
                m_service = s.path;
                wlog(QStringLiteral("found %1, state %2, %3 ms after JoinWifi")
                         .arg(s.path, s.props.value(QStringLiteral("State")).toString()).arg(m_clock.elapsed()));
                return true;
            }
        }
        m_listed = all.size();
        return false;
    }

    void scan()
    {
        const uint gen = m_gen;
        ++m_scans;
        wlog(QStringLiteral("scan %1/%2").arg(m_scans).arg(MaxScans));
        QDBusMessage m = QDBusMessage::createMethodCall(QLatin1String(ConnmanService), QLatin1String(WifiTech),
                                                        QLatin1String(TechIface), QStringLiteral("Scan"));
        auto *w = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(m, 8000), this);
        connect(w, &QDBusPendingCallWatcher::finished, this, [this, w, gen] {
            w->deleteLater();
            if (gen != m_gen)
                return;
            const QDBusMessage r = w->reply();
            if (r.type() == QDBusMessage::ErrorMessage)
                wlog(QStringLiteral("Scan failed: %1: %2").arg(r.errorName(), r.errorMessage()));
            lookup();
        });
    }

    void lookup()
    {
        if (findService()) {
            connectService();
            return;
        }
        wlog(QStringLiteral("%1 not in the service list (%2 services)").arg(m_ssid).arg(m_listed));
        if (m_scans >= MaxScans) {
            finish(false, QStringLiteral("network %1 not found").arg(m_ssid));
            return;
        }
        const uint gen = m_gen;
        QTimer::singleShot(ScanRetryMs, this, [this, gen] {
            if (gen == m_gen)
                scan();
        });
    }

    void connectService()
    {
        const uint gen = m_gen;
        saveToDisk();       // from here on a crash must forget the network again
        if (!m_pass.isEmpty()) {
            const QDBusMessage r = connmanCall(m_service, ConnServiceIface, QStringLiteral("SetProperty"),
                                               QVariantList() << QStringLiteral("Passphrase")
                                                              << QVariant::fromValue(QDBusVariant(m_pass)));
            if (r.type() == QDBusMessage::ErrorMessage) {
                finish(false, QStringLiteral("cannot set the passphrase: %1: %2").arg(r.errorName(), r.errorMessage()));
                return;
            }
            wlog(QStringLiteral("passphrase set"));
        }
        wlog(QStringLiteral("Connect %1").arg(m_service));
        QDBusMessage m = QDBusMessage::createMethodCall(QLatin1String(ConnmanService), m_service,
                                                        QLatin1String(ConnServiceIface), QStringLiteral("Connect"));
        auto *w = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(m, ConnectMs), this);
        connect(w, &QDBusPendingCallWatcher::finished, this, [this, w, gen] {
            w->deleteLater();
            if (gen != m_gen)
                return;
            const QDBusMessage reply = w->reply();
            if (reply.type() == QDBusMessage::ErrorMessage) {
                wlog(QStringLiteral("Connect failed: %1: %2").arg(reply.errorName(), reply.errorMessage()));
                if (!reply.errorName().contains(QLatin1String("AlreadyConnected"))) {
                    finish(false, QStringLiteral("connman Connect failed: %1: %2")
                                      .arg(reply.errorName(), reply.errorMessage()));
                    return;
                }
            } else {
                wlog(QStringLiteral("Connect returned"));
            }
            poll();
        });
        m_poll.start();
    }

    bool writeP2pJoinConf(uint freq) const
    {
        QString conf = QStringLiteral("ctrl_interface=%1\ndevice_name=MediaShare\ndevice_type=10-0050F204-5\n"
                                      "p2p_no_group_iface=1\nnetwork={\n"
                                      "    ssid=%2\n    scan_ssid=1\n")
                           .arg(QLatin1String(P2pJoinCtrlDir), QString::fromLatin1(m_ssidBytes.toHex()));
        if (m_pass.isEmpty()) {
            conf += QStringLiteral("    key_mgmt=NONE\n");
        } else {
            conf += QStringLiteral("    key_mgmt=WPA-PSK\n    psk=%1\n")
                        .arg(WifiScanPlan::wpaPskHex(m_ssid, m_pass));
        }
        if (freq > 0)
            conf += QStringLiteral("    scan_freq=%1\n").arg(freq);
        conf += QStringLiteral("}\n");
        return writeProtectedFile(p2pJoinConfPath(), conf.toUtf8());
    }

    void pollP2pJoin()
    {
        if (!m_joining || m_dhcpStarted)
            return;
        if (m_supp.state() != QProcess::Running) {
            finish(false, QStringLiteral("%1 wpa_supplicant exited").arg(m_ifname));
            return;
        }
        const QMap<QString, QString> st = p2pFields(
            p2pCtrl(m_ifname, QStringList() << QStringLiteral("status"), P2pJoinCtrlDir));
        if (st.value(QStringLiteral("wpa_state")) == QLatin1String("COMPLETED")) {
            m_poll.stop();
            wlog(QStringLiteral("%1 associated to %2 (%3 MHz) in %4 ms")
                     .arg(m_ifname, m_ssid, st.value(QStringLiteral("freq"))).arg(m_clock.elapsed()));
            m_powerSave = powerSaveOff(m_ifname, true);
            if (!m_powerSave.isEmpty())
                saveToDisk();
            startP2pDhcp();
            return;
        }
        if (m_freq > 0 && !m_widenedScan && m_clock.elapsed() >= 5000) {
            m_widenedScan = true;
            wlog(QStringLiteral("%1 not associated on %2 MHz after 5 s, scanning all channels")
                     .arg(m_ifname).arg(m_freq));
            if (writeP2pJoinConf(0)) {
                p2pCtrl(m_ifname, QStringList() << QStringLiteral("reconfigure"), P2pJoinCtrlDir);
                p2pCtrl(m_ifname, QStringList() << QStringLiteral("scan"), P2pJoinCtrlDir);
            }
        }
    }

    void startP2pDhcp()
    {
        const QString udhcpc = tool(QStringLiteral("udhcpc"));
        if (udhcpc.isEmpty()) {
            finish(false, QStringLiteral("udhcpc is not installed"));
            return;
        }
        m_dhcpStarted = true;
        m_dhcp.setProcessChannelMode(QProcess::MergedChannels);
        m_dhcp.start(udhcpc, QStringList() << QStringLiteral("-i") << m_ifname
                                          << QStringLiteral("-n") << QStringLiteral("-q") << QStringLiteral("-f")
                                          << QStringLiteral("-t") << QStringLiteral("6")
                                          << QStringLiteral("-T") << QStringLiteral("2")
                                          << QStringLiteral("-A") << QStringLiteral("1")
                                          << QStringLiteral("-p") << p2pJoinDhcpPidPath()
                                          << QStringLiteral("-s") << QLatin1String(P2pDhcpScript));
        if (!m_dhcp.waitForStarted(3000)) {
            m_dhcpStarted = false;
            finish(false, QStringLiteral("udhcpc did not start on %1").arg(m_ifname));
        }
    }

    void onDhcpFinished(int exitCode, QProcess::ExitStatus exitStatus)
    {
        if (!m_p2pJoin || !m_joining || !m_dhcpStarted)
            return;
        m_dhcpStarted = false;
        const QString dhcpOut = QString::fromLocal8Bit(m_dhcp.readAll()).trimmed();
        QString addrOut;
        const bool ok = exitStatus == QProcess::NormalExit && exitCode == 0
                        && run(QStringLiteral("ip"), QStringList() << QStringLiteral("-4") << QStringLiteral("-o")
                                                                   << QStringLiteral("addr") << QStringLiteral("show")
                                                                   << QStringLiteral("dev") << m_ifname, &addrOut)
                        && addrOut.contains(QLatin1String("inet "));
        if (ok) {
            wlog(QStringLiteral("%1 address ready in %2 ms: %3")
                     .arg(m_ifname).arg(m_clock.elapsed()).arg(addrOut));
            powerSaveOff(m_ifname, true);
            finish(true, QString());
        } else {
            if (!dhcpOut.isEmpty())
                wlog(QStringLiteral("udhcpc on %1: %2").arg(m_ifname, dhcpOut));
            finish(false, QStringLiteral("DHCP failed on %1").arg(m_ifname));
        }
    }

    void poll()
    {
        if (m_p2pJoin) {
            pollP2pJoin();
            return;
        }
        if (!m_joining || m_service.isEmpty())
            return;
        const QString state = connmanState(m_service);
        if (isUp(state)) {
            wlog(QStringLiteral("connected, state %1").arg(state));
            m_ifname = serviceIfname(m_service);
            m_powerSave = powerSaveOff(m_ifname);
            if (!m_powerSave.isEmpty())
                saveToDisk();
            finish(true, QString());
        } else if (state == QLatin1String("failure")) {
            finish(false, QStringLiteral("connman reports failure joining %1").arg(m_ssid));
        }
    }

    void finish(bool ok, const QString &reason)
    {
        if (!m_joining)
            return;
        m_joining = false;
        stopScanning();
        m_poll.stop();
        m_total.stop();
        if (!ok) {
            wlog(QStringLiteral("join failed: %1").arg(reason));
            leave();        // the lease is not held after a failed join
        }
        emit finished(ok, reason);
    }

    void saveToDisk()
    {
        QFile f(wifiStatePath());
        if (f.open(QIODevice::WriteOnly | QIODevice::Truncate))
            QTextStream(&f) << m_previous << '\n' << m_service << '\n' << m_ifname << '\n'
                            << m_powerSave << '\n' << (m_p2pJoin ? 1 : 0) << '\n';
    }

    QString m_ssid, m_pass, m_previous, m_service, m_ifname, m_powerSave;
    QByteArray m_ssidBytes;
    uint m_freq = 0;
    QString m_wpaIf;
    QList<QList<uint>> m_batches;
    int m_batchPos = 0, m_phase1Left = 0, m_nudges = 0, m_listed = 0;
    qint64 m_scanStartedMs = 0;
    bool m_scanPending = false, m_seen = false, m_signals = false;
    bool m_p2pJoin = false, m_widenedScan = false, m_dhcpStarted = false;
    QElapsedTimer m_clock;
    QTimer m_scanTimer;
    int m_scans = 0;
    uint m_gen = 0;             // invalidates callbacks of an earlier join
    bool m_busy = false;        // a join is running or its network is held
    bool m_joining = false;     // the reply to the caller is still owed
    QTimer m_poll, m_total;
    QProcess m_supp, m_dhcp;
};

// ---- Wi-Fi offer lease ----

const char OfferIf[] = "p2p-ms0";
const char OfferAddress[] = "192.168.49.1";
const char WpaBssIface[] = "fi.w1.wpa_supplicant1.BSS";
const int OfferTotalMs = 25000;     // the client waits 30 s
const int ApStartMs = 10000;
const int DefaultFrequency = 2437;

QString offerStatePath() { return stateFilePath(QStringLiteral("wifi-offer-state")); }
QString offerStateDir() { return QFileInfo(offerStatePath()).absolutePath(); }
QString dhcpConfPath() { return offerStateDir() + QStringLiteral("/udhcpd-p2p.conf"); }
QString dhcpLeasePath() { return offerStateDir() + QStringLiteral("/udhcpd-p2p.leases"); }
QString dhcpPidPath() { return offerStateDir() + QStringLiteral("/udhcpd-p2p.pid"); }

QVariant wpaGet(const QString &path, const char *iface, const QString &name)
{
    const QDBusMessage r = wpaCall(path, "org.freedesktop.DBus.Properties", QStringLiteral("Get"),
                                   QVariantList() << QLatin1String(iface) << name);
    if (r.type() != QDBusMessage::ReplyMessage || r.arguments().isEmpty())
        return QVariant();
    return r.arguments().at(0).value<QDBusVariant>().variant();
}

QByteArray randomBytes(int n)
{
    QFile f(QStringLiteral("/dev/urandom"));
    if (f.open(QIODevice::ReadOnly)) {
        const QByteArray b = f.read(n);
        if (b.size() == n)
            return b;
    }
    return QByteArray();
}

QString p2pConfPath() { return offerStateDir() + QStringLiteral("/p2p-supplicant.conf"); }
QString p2pPidPath() { return offerStateDir() + QStringLiteral("/p2p-supplicant.pid"); }

// One access point at a time, driven by the event loop. finished() is emitted once per start().
class WifiOffer : public QObject
{
    Q_OBJECT
public:
    struct State {
        QString ifname;
        QString wpaPath;
        bool firewall = false;
        qint64 pid = 0;
        bool p2p = false;       // own P2P wpa_supplicant instead of an access point on p2p-ms0
        qint64 p2pPid = 0;
    };

    explicit WifiOffer(QObject *parent = nullptr) : QObject(parent)
    {
        m_poll.setInterval(500);
        connect(&m_poll, &QTimer::timeout, this, &WifiOffer::pollState);
        m_total.setSingleShot(true);
        connect(&m_total, &QTimer::timeout, this, [this] { fail(QStringLiteral("timed out starting the group")); });
    }

    bool busy() const { return m_busy; }

    void start()
    {
        if (m_busy) {
            emit finished(false, QStringLiteral("another Wi-Fi offer is active"), QVariantList());
            return;
        }
        ++m_gen;
        m_busy = true;
        m_pending = true;
        m_state = State();
        m_state.ifname = QLatin1String(OfferIf);
        m_total.start(OfferTotalMs);
        if (leftover()) {
            wlog(QStringLiteral("removing a leftover offer"));
            teardown(readState(), nullptr, nullptr);
        }
        QFile phyFile(QStringLiteral("/sys/class/net/wlan0/phy80211/name"));
        const QString phy = phyFile.open(QIODevice::ReadOnly) ? QString::fromLatin1(phyFile.readAll()).trimmed() : QString();
        if (!QRegularExpression(QStringLiteral("^phy[0-9]+$")).match(phy).hasMatch()) {
            fail(QStringLiteral("Wi-Fi is off (no wlan0 phy)"));
            return;
        }
        const char *needed[] = {"iw", "ifconfig", "iptables", "udhcpd"};
        for (const char *t : needed) {
            if (tool(QLatin1String(t)).isEmpty()) {
                fail(QStringLiteral("%1 is not installed").arg(QLatin1String(t)));
                return;
            }
        }
        m_freq = chooseFrequency();
        if (p2pAvailable()) {
            startP2p();
            return;
        }
        // Credentials. The passphrase is never logged.
        static const char alnum[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789";
        const QByteArray r = randomBytes(2);
        const QByteArray pass = randomBytes(8);
        if (r.size() != 2 || pass.size() != 8) {
            fail(QStringLiteral("cannot obtain secure random bytes"));
            return;
        }
        m_ssid = QStringLiteral("DIRECT-") + QLatin1Char(alnum[quint8(r.at(0)) % 62])
                 + QLatin1Char(alnum[quint8(r.at(1)) % 62]) + QStringLiteral("-MediaShare");
        m_pass = QString::fromLatin1(pass.toHex());
        writeState();
        QString out;
        if (!run(QStringLiteral("iw"), QStringList() << QStringLiteral("phy") << phy << QStringLiteral("interface")
                                                     << QStringLiteral("add") << QLatin1String(OfferIf)
                                                     << QStringLiteral("type") << QStringLiteral("__p2pgo"), &out)) {
            fail(QStringLiteral("cannot create %1: %2").arg(QLatin1String(OfferIf), out));
            return;
        }
        wlog(QStringLiteral("created %1 on %2").arg(QLatin1String(OfferIf), phy));
        QVariantMap ifProps;
        ifProps.insert(QStringLiteral("Ifname"), QLatin1String(OfferIf));
        ifProps.insert(QStringLiteral("Driver"), QStringLiteral("nl80211"));
        const QDBusMessage ci = wpaCall(QLatin1String(WpaPath), WpaIface, QStringLiteral("CreateInterface"),
                                        QVariantList() << ifProps);
        if (ci.type() != QDBusMessage::ReplyMessage || ci.arguments().isEmpty()) {
            fail(QStringLiteral("wpa_supplicant CreateInterface failed: %1").arg(ci.errorMessage()));
            return;
        }
        m_state.wpaPath = ci.arguments().at(0).value<QDBusObjectPath>().path();
        writeState();
        wlog(QStringLiteral("wpa_supplicant interface %1").arg(m_state.wpaPath));
        beginAp(m_freq, true);
    }

    // Ends the lease. An offer still being started is cancelled and fails with "offer cancelled".
    void release(bool loopRunning = true)
    {
        Q_UNUSED(loopRunning);
        const bool wasPending = m_pending;
        ++m_gen;
        m_poll.stop();
        m_total.stop();
        m_pending = false;
        if (!m_busy)
            return;
        wlog(QStringLiteral("releasing the offer on %1").arg(m_state.ifname));
        m_busy = false;
        teardown(m_state, &m_dhcp, &m_supp);
        m_state = State();
        if (wasPending)
            emit finished(false, QStringLiteral("offer cancelled"), QVariantList());
    }

    // Repairs what a crashed run left behind.
    static void repairFromDisk()
    {
        if (!leftover())
            return;
        wlog(QStringLiteral("repairing Wi-Fi offer state left by an earlier run"));
        teardown(readState(), nullptr, nullptr);
    }

signals:
    void finished(bool ok, const QString &reason, const QVariantList &result);

private:
    static bool leftover()
    {
        return QFileInfo::exists(offerStatePath()) || QFileInfo::exists(p2pPidPath())
               || QFileInfo::exists(QStringLiteral("/sys/class/net/%1").arg(QLatin1String(OfferIf)));
    }

    // Lines: interface, wpa_supplicant D-Bus path, firewall rule set, udhcpd pid, P2P mode, P2P
    // wpa_supplicant pid. Files written before P2P mode existed have only the first four.
    static State readState()
    {
        State s;
        QFile f(offerStatePath());
        if (f.open(QIODevice::ReadOnly)) {
            QTextStream in(&f);
            s.ifname = in.readLine();
            s.wpaPath = in.readLine();
            s.firewall = in.readLine().toInt() != 0;
            s.pid = in.readLine().toLongLong();
            s.p2p = in.readLine().toInt() != 0;
            s.p2pPid = in.readLine().toLongLong();
        }
        if (!validIfname(s.ifname))
            s.ifname = s.p2p ? QString() : QLatin1String(OfferIf);
        return s;
    }

    void writeState()
    {
        if (m_dhcp.state() == QProcess::Running)
            m_state.pid = m_dhcp.processId();
        if (m_supp.state() == QProcess::Running)
            m_state.p2pPid = m_supp.processId();
        QFile f(offerStatePath());
        if (f.open(QIODevice::WriteOnly | QIODevice::Truncate))
            QTextStream(&f) << m_state.ifname << '\n' << m_state.wpaPath << '\n' << (m_state.firewall ? 1 : 0)
                            << '\n' << m_state.pid << '\n' << (m_state.p2p ? 1 : 0) << '\n' << m_state.p2pPid << '\n';
    }

    // Starts the own wpa_supplicant on p2p0; pollP2p() then creates the group.
    void startP2p()
    {
        m_state.p2p = true;
        m_state.ifname.clear();     // named by wpa_supplicant once the group exists
        writeState();
        const QString conf = QStringLiteral("ctrl_interface=%1\ndevice_name=MediaShare\ndevice_type=10-0050F204-5\n"
                                            "config_methods=virtual_push_button\np2p_go_intent=15\n"
                                            "p2p_ssid_postfix=-MediaShare\n").arg(QLatin1String(P2pCtrlDir));
        if (!writeProtectedFile(p2pConfPath(), conf.toUtf8())) {
            fail(QStringLiteral("cannot write the P2P configuration"));
            return;
        }
        m_supp.setProcessChannelMode(QProcess::ForwardedChannels);
        m_supp.start(QLatin1String(P2pSupplicant), QStringList() << QStringLiteral("-i") << QLatin1String(P2pDevice)
                                                                  << QStringLiteral("-D") << QStringLiteral("nl80211")
                                                                  << QStringLiteral("-c") << p2pConfPath()
                                                                  << QStringLiteral("-P") << p2pPidPath());
        if (!m_supp.waitForStarted(3000)) {
            fail(QStringLiteral("P2P wpa_supplicant did not start"));
            return;
        }
        writeState();
        wlog(QStringLiteral("P2P wpa_supplicant started on %1").arg(QLatin1String(P2pDevice)));
        m_mayRetry = true;
        m_groupAdded = false;
        m_polls = 0;
        m_poll.start();
    }

    void pollP2p()
    {
        if (m_supp.state() != QProcess::Running) {
            fail(QStringLiteral("P2P wpa_supplicant exited"));
            return;
        }
        const QString dev = QLatin1String(P2pDevice);
        if (!m_groupAdded) {
            if (p2pCtrl(dev, QStringList() << QStringLiteral("ping")) == QLatin1String("PONG")) {
                const QString r = p2pCtrl(dev, QStringList() << QStringLiteral("p2p_group_add")
                                                             << QStringLiteral("freq=%1").arg(m_freq));
                if (r != QLatin1String("OK")) {
                    fail(QStringLiteral("p2p_group_add failed: %1").arg(r));
                    return;
                }
                wlog(QStringLiteral("P2P group requested on %1 MHz").arg(m_freq));
                m_groupAdded = true;
                m_polls = 0;
                return;
            }
        } else {
            if (m_state.ifname.isEmpty()) {
                for (const QString &line : p2pCtrl(dev, QStringList() << QStringLiteral("interface")).split(QLatin1Char('\n'))) {
                    const QString name = line.trimmed();
                    if (name.startsWith(QLatin1String(P2pGroupPrefix)) && validIfname(name)) {
                        m_state.ifname = name;
                        writeState();
                    }
                }
            }
            if (!m_state.ifname.isEmpty()) {
                const QMap<QString, QString> st = p2pFields(p2pCtrl(m_state.ifname, QStringList() << QStringLiteral("status")));
                if (st.value(QStringLiteral("wpa_state")) == QLatin1String("COMPLETED")
                    && st.value(QStringLiteral("mode")) == QLatin1String("P2P GO")) {
                    m_ssid = st.value(QStringLiteral("ssid"));
                    m_freq = st.value(QStringLiteral("freq")).toInt();
                    m_pass = p2pCtrl(m_state.ifname, QStringList() << QStringLiteral("p2p_get_passphrase"));
                    m_poll.stop();
                    if (m_ssid.isEmpty() || m_freq <= 0 || m_pass.size() < 8 || !validPassphrase(m_pass)) {
                        fail(QStringLiteral("P2P group has no usable credentials"));
                        return;
                    }
                    wlog(QStringLiteral("P2P group is up on %1").arg(m_state.ifname));
                    continueSetup();
                    return;
                }
            }
        }
        if (++m_polls * m_poll.interval() < ApStartMs)
            return;
        m_poll.stop();
        if (m_groupAdded && m_mayRetry && m_freq != DefaultFrequency) {
            wlog(QStringLiteral("P2P group not up after %1 s, retrying on %2 MHz").arg(ApStartMs / 1000).arg(DefaultFrequency));
            p2pCtrl(dev, QStringList() << QStringLiteral("p2p_group_remove")
                                       << (m_state.ifname.isEmpty() ? QStringLiteral("*") : m_state.ifname));
            m_state.ifname.clear();
            writeState();
            m_freq = DefaultFrequency;
            m_mayRetry = false;
            m_groupAdded = false;
            m_polls = 0;
            m_poll.start();
            return;
        }
        fail(QStringLiteral("P2P group did not start"));
    }

    // The group's channel: wlan0's own when it is a plain 2.4 GHz channel or a non-DFS 5 GHz one,
    // else channel 6. The same radio serves wlan0, so a different channel would cost the station link.
    int chooseFrequency()
    {
        const QDBusMessage gi = wpaCall(QLatin1String(WpaPath), WpaIface, QStringLiteral("GetInterface"),
                                        QVariantList() << QStringLiteral("wlan0"));
        if (gi.type() != QDBusMessage::ReplyMessage || gi.arguments().isEmpty())
            return DefaultFrequency;
        const QString wlan = gi.arguments().at(0).value<QDBusObjectPath>().path();
        const QString bss = wpaGet(wlan, WpaIfIface, QStringLiteral("CurrentBSS")).value<QDBusObjectPath>().path();
        if (bss.isEmpty() || bss == QLatin1String("/"))
            return DefaultFrequency;
        const int f = wpaGet(bss, WpaBssIface, QStringLiteral("Frequency")).toInt();
        if ((f >= 2412 && f <= 2472) || f == 5180 || f == 5200 || f == 5220 || f == 5240)
            return f;
        return DefaultFrequency;
    }

    void beginAp(int freq, bool mayRetry)
    {
        m_freq = freq;
        m_mayRetry = mayRetry;
        QVariantMap net;
        net.insert(QStringLiteral("ssid"), m_ssid);
        net.insert(QStringLiteral("psk"), m_pass);
        net.insert(QStringLiteral("mode"), 2);
        net.insert(QStringLiteral("frequency"), freq);
        net.insert(QStringLiteral("key_mgmt"), QStringLiteral("WPA-PSK"));
        net.insert(QStringLiteral("proto"), QStringLiteral("RSN"));
        net.insert(QStringLiteral("pairwise"), QStringLiteral("CCMP"));
        net.insert(QStringLiteral("group"), QStringLiteral("CCMP"));
        const QDBusMessage an = wpaCall(m_state.wpaPath, WpaIfIface, QStringLiteral("AddNetwork"),
                                        QVariantList() << net);
        if (an.type() != QDBusMessage::ReplyMessage || an.arguments().isEmpty()) {
            fail(QStringLiteral("access point did not start (AddNetwork: %1)").arg(an.errorMessage()));
            return;
        }
        const QDBusObjectPath netPath = an.arguments().at(0).value<QDBusObjectPath>();
        const QDBusMessage sn = wpaCall(m_state.wpaPath, WpaIfIface, QStringLiteral("SelectNetwork"),
                                        QVariantList() << QVariant::fromValue(netPath));
        if (sn.type() != QDBusMessage::ReplyMessage) {
            fail(QStringLiteral("access point did not start (SelectNetwork: %1)").arg(sn.errorMessage()));
            return;
        }
        wlog(QStringLiteral("access point requested: %1 on %2 MHz").arg(m_ssid).arg(freq));
        m_polls = 0;
        m_poll.start();
    }

    void pollState()
    {
        if (!m_pending)
            return;
        if (m_state.p2p) {
            pollP2p();
            return;
        }
        const QString st = wpaGet(m_state.wpaPath, WpaIfIface, QStringLiteral("State")).toString();
        if (st == QLatin1String("completed")) {
            m_poll.stop();
            wlog(QStringLiteral("access point is up"));
            continueSetup();
            return;
        }
        if (++m_polls * m_poll.interval() < ApStartMs)
            return;
        m_poll.stop();
        wlog(QStringLiteral("access point state %1 after %2 s").arg(st).arg(ApStartMs / 1000));
        if (m_mayRetry && m_freq != DefaultFrequency) {
            wlog(QStringLiteral("retrying on %1 MHz").arg(DefaultFrequency));
            wpaCall(m_state.wpaPath, WpaIfIface, QStringLiteral("RemoveAllNetworks"));
            beginAp(DefaultFrequency, false);
            return;
        }
        fail(QStringLiteral("access point did not start (state %1)").arg(st));
    }

    void continueSetup()
    {
        QString out;
        // After "completed": the switch to AP mode may reset the interface.
        if (!run(QStringLiteral("ifconfig"), QStringList() << m_state.ifname << QLatin1String(OfferAddress)
                                                           << QStringLiteral("netmask") << QStringLiteral("255.255.255.0")
                                                           << QStringLiteral("up"), &out)) {
            fail(QStringLiteral("cannot set the address: %1").arg(out));
            return;
        }
        if (!run(QStringLiteral("iptables"), dhcpRule(QStringLiteral("-I"), m_state.ifname), &out)) {
            fail(QStringLiteral("cannot open the DHCP port: %1").arg(out));
            return;
        }
        m_state.firewall = true;
        writeState();
        const QString conf = QStringLiteral("interface %1\nstart 192.168.49.2\nend 192.168.49.20\nmax_leases 19\n"
                                            "option subnet 255.255.255.0\nlease_file %2\npidfile %3\n")
                                 .arg(m_state.ifname, dhcpLeasePath(), dhcpPidPath());
        if (!writeProtectedFile(dhcpConfPath(), conf.toUtf8())) {
            fail(QStringLiteral("DHCP server did not start"));
            return;
        }
        m_dhcp.setProcessChannelMode(QProcess::MergedChannels);
        m_dhcp.start(tool(QStringLiteral("udhcpd")), QStringList() << QStringLiteral("-f") << dhcpConfPath());
        if (!m_dhcp.waitForStarted(3000)) {
            fail(QStringLiteral("DHCP server did not start"));
            return;
        }
        writeState();
        const uint gen = m_gen;
        QTimer::singleShot(500, this, [this, gen] {
            if (gen != m_gen || !m_pending)
                return;
            if (m_dhcp.state() != QProcess::Running) {
                wlog(QStringLiteral("udhcpd output: %1").arg(QString::fromLocal8Bit(m_dhcp.readAll()).trimmed()));
                fail(QStringLiteral("DHCP server did not start"));
                return;
            }
            m_pending = false;
            m_total.stop();
            wlog(QStringLiteral("offer up on %1: %2 %3 MHz").arg(m_state.ifname, m_ssid).arg(m_freq));
            emit finished(true, QString(), QVariantList() << m_state.ifname << m_ssid << m_pass
                                                           << uint(m_freq) << QLatin1String(OfferAddress));
        });
    }

    static QStringList dhcpRule(const QString &op, const QString &ifname)
    {
        return QStringList() << op << QStringLiteral("INPUT") << QStringLiteral("-i") << ifname
                             << QStringLiteral("-p") << QStringLiteral("udp") << QStringLiteral("--dport")
                             << QStringLiteral("67") << QStringLiteral("-j") << QStringLiteral("ACCEPT");
    }

    // After a failure everything is already torn down.
    void fail(const QString &reason)
    {
        if (!m_busy)
            return;
        wlog(QStringLiteral("offer failed: %1").arg(reason));
        const bool wasPending = m_pending;
        ++m_gen;
        m_poll.stop();
        m_total.stop();
        m_pending = false;
        m_busy = false;
        teardown(m_state, &m_dhcp, &m_supp);
        m_state = State();
        if (wasPending)
            emit finished(false, reason, QVariantList());
    }

    // Order: udhcpd, firewall, wpa_supplicant interface (or the own P2P instance), kernel interface,
    // state files.
    static void teardown(const State &s, QProcess *own, QProcess *ownSupp)
    {
        stopHelperProcess(own, dhcpPidPath(), "udhcpd-p2p.conf", 2000, s.pid);
        QString out;
        for (int i = 0; i < 3 && !s.ifname.isEmpty()
                        && run(QStringLiteral("iptables"), dhcpRule(QStringLiteral("-C"), s.ifname), &out); ++i) {
            wlog(QStringLiteral("removing the DHCP firewall rule"));
            run(QStringLiteral("iptables"), dhcpRule(QStringLiteral("-D"), s.ifname), &out);
        }
        if (s.p2p || QFileInfo::exists(p2pPidPath()))
            stopP2p(s, ownSupp);
        if (!s.p2p)
            removeAp(s);
        QFile::remove(offerStatePath());
        QFile::remove(dhcpConfPath());
        QFile::remove(dhcpPidPath());
        QFile::remove(dhcpLeasePath());
        wlog(QStringLiteral("offer torn down"));
    }

    // Stops the own wpa_supplicant, deletes a group interface it left and gives p2p0 back its type.
    static void stopP2p(const State &s, QProcess *own)
    {
        if (!s.ifname.isEmpty())
            p2pCtrl(QLatin1String(P2pDevice), QStringList() << QStringLiteral("p2p_group_remove") << s.ifname);
        stopHelperProcess(own, p2pPidPath(), "p2p-supplicant.conf", 3000, s.p2pPid);
        QString out;
        // Only this instance creates p2p-p2p0-* (the system wpa_supplicant has no P2P support).
        const QStringList left = QDir(QStringLiteral("/sys/class/net")).entryList(
            QStringList() << QLatin1String(P2pGroupPrefix) + QLatin1Char('*'), QDir::AllEntries | QDir::System);
        for (const QString &name : left) {
            wlog(QStringLiteral("deleting %1").arg(name));
            run(QStringLiteral("iw"), QStringList() << QStringLiteral("dev") << name << QStringLiteral("del"), &out);
        }
        restoreP2pDeviceType();
        QDir(QLatin1String(P2pCtrlDir)).removeRecursively();
        QFile::remove(p2pConfPath());
        QFile::remove(p2pPidPath());
    }

    // Removes the system wpa_supplicant's access point interface and p2p-ms0.
    static void removeAp(const State &s)
    {
        QString out;
        QString path = s.wpaPath;
        if (path.isEmpty() || wpaCall(path, WpaIfIface, QStringLiteral("RemoveAllNetworks")).type() == QDBusMessage::ErrorMessage) {
            // empty or stale: look the interface up by name
            const QDBusMessage gi = wpaCall(QLatin1String(WpaPath), WpaIface, QStringLiteral("GetInterface"),
                                            QVariantList() << QLatin1String(OfferIf));
            path = (gi.type() == QDBusMessage::ReplyMessage && !gi.arguments().isEmpty())
                       ? gi.arguments().at(0).value<QDBusObjectPath>().path() : QString();
        }
        if (!path.isEmpty()) {
            wlog(QStringLiteral("removing the wpa_supplicant interface"));
            wpaCall(QLatin1String(WpaPath), WpaIface, QStringLiteral("RemoveInterface"),
                    QVariantList() << QVariant::fromValue(QDBusObjectPath(path)));
        }
        if (QFileInfo::exists(QStringLiteral("/sys/class/net/%1").arg(QLatin1String(OfferIf)))) {
            wlog(QStringLiteral("deleting %1").arg(QLatin1String(OfferIf)));
            run(QStringLiteral("iw"), QStringList() << QStringLiteral("dev") << QLatin1String(OfferIf)
                                                    << QStringLiteral("del"), &out);
        }
    }

    State m_state;
    QString m_ssid, m_pass;
    int m_freq = DefaultFrequency;
    int m_polls = 0;
    bool m_mayRetry = false;
    bool m_groupAdded = false;  // p2p_group_add accepted
    uint m_gen = 0;             // invalidates callbacks of an earlier start
    bool m_busy = false;        // an offer is starting or its group is held
    bool m_pending = false;     // the reply to the caller is still owed
    QTimer m_poll, m_total;
    QProcess m_dhcp;
    QProcess m_supp;            // own P2P wpa_supplicant
};

} // namespace

class Btd : public QObject, public QDBusContext
{
    Q_OBJECT
public:
    Btd()
        : m_watcher(QString(), QDBusConnection::systemBus(), QDBusServiceWatcher::WatchForUnregistration)
    {
        connect(&m_watcher, &QDBusServiceWatcher::serviceUnregistered, this, [this](const QString &name) {
            if (m_holders.contains(name)) {
                log("holder %s went away", name);
                release(name);
            }
            if (name == m_wifiHolder) {
                log("Wi-Fi holder %s went away", name);
                leaveWifi(name);
            }
            if (name == m_offerHolder) {
                log("Wi-Fi offer holder %s went away", name);
                releaseOffer(name);
            }
        });
        connect(&m_wifi, &WifiLease::finished, this, &Btd::wifiFinished);
        connect(&m_offer, &WifiOffer::finished, this, &Btd::offerFinished);
        restoreFromDisk();
        WifiLease::repairFromDisk();
        WifiOffer::repairFromDisk();
    }

    ~Btd() override
    {
        m_offer.release(false);
        m_wifi.leave(false);
        restore();
    }

    // Starts a Wi-Fi join for the caller. The reply to the D-Bus call is sent from wifiFinished().
    void joinWifi(const QString &ssid, const QString &pass, uint freq)
    {
        const QString who = caller();
        if (who.isEmpty()) {
            fail(QStringLiteral("cannot identify the caller"));
            return;
        }
        const int ssidLen = ssid.toUtf8().size();
        if (ssidLen < 1 || ssidLen > 32) {
            fail(QStringLiteral("network name must be 1 to 32 bytes"));
            return;
        }
        if (!validPassphrase(pass)) {
            fail(QStringLiteral("invalid passphrase"));      // never logged
            return;
        }
        if (!m_wifiHolder.isEmpty()) {
            fail(QStringLiteral("another Wi-Fi join is active"));
            return;
        }
        if (m_offer.busy()) {
            fail(QStringLiteral("a Wi-Fi offer is active"));
            return;
        }
        if (!watch(who)) {
            fail(QStringLiteral("caller disconnected"));
            return;
        }
        setDelayedReply(true);
        m_wifiMessage = message();
        m_wifiHolder = who;
        m_wifi.start(ssid, pass, freq);
    }

    void leaveWifi(const QString &who)
    {
        if (who.isEmpty() || who != m_wifiHolder)
            return;
        m_wifi.leave();     // answers a pending JoinWifi with an error through wifiFinished()
        m_wifiHolder.clear();
        unwatchIfIdle(who);
    }

    // Starts the Wi-Fi offer for the caller. The reply to the D-Bus call is sent from offerFinished().
    void offerWifi()
    {
        const QString who = caller();
        if (who.isEmpty()) {
            fail(QStringLiteral("cannot identify the caller"));
            return;
        }
        if (!m_offerHolder.isEmpty() || m_offer.busy()) {
            fail(QStringLiteral("another Wi-Fi offer is active"));
            return;
        }
        if (m_wifi.busy()) {
            fail(QStringLiteral("a Wi-Fi join is active"));
            return;
        }
        if (!watch(who)) {
            fail(QStringLiteral("caller disconnected"));
            return;
        }
        setDelayedReply(true);
        m_offerMessage = message();
        m_offerHolder = who;
        m_offer.start();
    }

    void releaseOffer(const QString &who)
    {
        if (who.isEmpty() || who != m_offerHolder)
            return;
        m_offer.release();      // answers a pending OfferWifi with an error through offerFinished()
        m_offerHolder.clear();
        unwatchIfIdle(who);
    }

    // Unique bus name of the caller of the D-Bus slot being run, empty when unknown. The context is
    // set on the exported object (this), not on the adaptor.
    QString caller()
    {
        return calledFromDBus() ? message().service() : QString();
    }

    void fail(const QString &error)
    {
        if (calledFromDBus())
            sendErrorReply(QDBusError::Failed, error);
    }

    // Cheap and read only.
    QString probe()
    {
        QString reason;
        const QString adapter = findAdapter(&reason);
        QJsonObject o;
        o.insert(QStringLiteral("apiVersion"), int(ApiVersion));
        o.insert(QStringLiteral("available"), !adapter.isEmpty());
        o.insert(QStringLiteral("reasonCode"), adapter.isEmpty() ? QStringLiteral("no-adapter") : QString());
        o.insert(QStringLiteral("reasonText"), reason);
        o.insert(QStringLiteral("adapter"), adapter);
        o.insert(QStringLiteral("discoverable"),
                 adapter.isEmpty() ? false : getProp(adapter, QStringLiteral("Discoverable")).toBool());
        o.insert(QStringLiteral("holders"), m_holders.size());
        o.insert(QStringLiteral("offering"), m_offer.busy());
        o.insert(QStringLiteral("p2pJoin"), p2pJoinSupported());
        return QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact));
    }

    bool acquire(const QString &who, QString *error)
    {
        log("acquire requested by %s", who);
        if (m_holders.contains(who))
            return true;
        if (!m_active) {
            QString reason;
            const QString adapter = findAdapter(&reason);
            if (adapter.isEmpty()) {
                *error = reason;
                return false;
            }
            log("adapter is %s", adapter);
            m_adapter = adapter;
            m_prevDiscoverable = getProp(adapter, QStringLiteral("Discoverable")).toBool();
            m_prevTimeout = getProp(adapter, QStringLiteral("DiscoverableTimeout")).toUInt();
            log("saving state");
            saveToDisk();
            log("state saved");
            // No timeout while held: the lease, not BlueZ, decides when this ends.
            if (!setProp(adapter, QStringLiteral("DiscoverableTimeout"), QVariant::fromValue(uint(0)), error)
                || !setProp(adapter, QStringLiteral("Discoverable"), true, error)) {
                restore();
                return false;
            }
            setKernelNobondJustWorks(true);
            m_active = true;
            log("adapter %s made connectable (was discoverable=%s)", m_adapter,
                m_prevDiscoverable ? "true" : "false");
        }
        m_holders.insert(who);
        if (!watch(who)) {
            release(who);
            *error = QStringLiteral("caller disconnected");
            return false;
        }
        return true;
    }

    void release(const QString &who)
    {
        if (!m_holders.remove(who))
            return;
        unwatchIfIdle(who);
        if (m_holders.isEmpty())
            restore();
    }

private slots:
    void wifiFinished(bool ok, const QString &reason)
    {
        if (!m_wifiMessage.service().isEmpty()) {
            QDBusMessage reply = ok ? m_wifiMessage.createReply()
                                    : m_wifiMessage.createErrorReply(QDBusError::Failed, reason);
            QDBusConnection::systemBus().send(reply);
            m_wifiMessage = QDBusMessage();
        }
        if (!ok && !m_wifiHolder.isEmpty()) {
            const QString who = m_wifiHolder;
            m_wifiHolder.clear();
            unwatchIfIdle(who);
        }
    }

    void offerFinished(bool ok, const QString &reason, const QVariantList &result)
    {
        if (!m_offerMessage.service().isEmpty()) {
            QDBusMessage reply = ok ? m_offerMessage.createReply(result)
                                    : m_offerMessage.createErrorReply(QDBusError::Failed, reason);
            QDBusConnection::systemBus().send(reply);
            m_offerMessage = QDBusMessage();
        }
        if (!ok && !m_offerHolder.isEmpty()) {
            const QString who = m_offerHolder;
            m_offerHolder.clear();
            unwatchIfIdle(who);
        }
    }

private:
    bool watch(const QString &who)
    {
        m_watcher.addWatchedService(who);
        QDBusConnectionInterface *iface = QDBusConnection::systemBus().interface();
        if (iface && iface->isServiceRegistered(who))
            return true;
        m_watcher.removeWatchedService(who);
        return false;
    }

    // Stop watching a bus name once it holds no lease of any kind.
    void unwatchIfIdle(const QString &who)
    {
        if (!m_holders.contains(who) && who != m_wifiHolder && who != m_offerHolder)
            m_watcher.removeWatchedService(who);
    }

    static void log(const char *fmt, const QString &a = QString(), const QString &b = QString())
    {
        fprintf(stderr, "mediashare-btd: ");
        fprintf(stderr, fmt, qPrintable(a), qPrintable(b));
        fprintf(stderr, "\n");
        fflush(stderr);
    }

    QString findAdapter(QString *reason)
    {
        QDBusInterface om(QLatin1String(BluezService), QStringLiteral("/"),
                          QStringLiteral("org.freedesktop.DBus.ObjectManager"), QDBusConnection::systemBus());
        om.setTimeout(3000);
        if (!om.isValid()) {
            *reason = QStringLiteral("BlueZ is not running");
            return QString();
        }
        QDBusReply<ManagedObjects> reply = om.call(QStringLiteral("GetManagedObjects"));
        if (!reply.isValid()) {
            *reason = QStringLiteral("cannot query BlueZ: ") + reply.error().message();
            return QString();
        }
        const ManagedObjects objs = reply.value();
        for (auto it = objs.constBegin(); it != objs.constEnd(); ++it) {
            if (it.value().contains(QLatin1String(AdapterIface)))
                return it.key().path();
        }
        *reason = QStringLiteral("no Bluetooth adapter");
        return QString();
    }

    QVariant getProp(const QString &adapter, const QString &name)
    {
        QDBusInterface props(QLatin1String(BluezService), adapter,
                             QStringLiteral("org.freedesktop.DBus.Properties"), QDBusConnection::systemBus());
        props.setTimeout(3000);
        QDBusReply<QVariant> r = props.call(QStringLiteral("Get"), QLatin1String(AdapterIface), name);
        return r.isValid() ? r.value() : QVariant();
    }

    bool setProp(const QString &adapter, const QString &name, const QVariant &value, QString *error)
    {
        QDBusInterface props(QLatin1String(BluezService), adapter,
                             QStringLiteral("org.freedesktop.DBus.Properties"), QDBusConnection::systemBus());
        props.setTimeout(3000);
        QDBusMessage r = props.call(QStringLiteral("Set"), QLatin1String(AdapterIface), name,
                                    QVariant::fromValue(QDBusVariant(value)));
        if (r.type() == QDBusMessage::ErrorMessage) {
            if (error)
                *error = QStringLiteral("cannot set %1: %2").arg(name, r.errorMessage());
            return false;
        }
        return true;
    }

    static void setKernelNobondJustWorks(bool enabled)
    {
        QFile f(QStringLiteral("/sys/module/bluetooth/parameters/allow_nobond_justworks"));
        if (!f.exists())
            return;
        if (f.open(QIODevice::WriteOnly | QIODevice::Truncate))
            f.write(enabled ? "Y\n" : "N\n");
        else
            log("WARNING: cannot write allow_nobond_justworks: %s", f.errorString());
    }

    bool restore()
    {
        setKernelNobondJustWorks(false);
        if (m_adapter.isEmpty())
            return true;
        // BlueZ can answer "Busy" while the adapter changes mode, and the write must not be lost:
        // that would leave the phone visible. Write, read back, retry.
        bool ok = false;
        for (int attempt = 0; attempt < 8 && !ok; ++attempt) {
            if (attempt)
                QThread::msleep(300);
            QString err;
            setProp(m_adapter, QStringLiteral("Discoverable"), m_prevDiscoverable, &err);
            setProp(m_adapter, QStringLiteral("DiscoverableTimeout"), QVariant::fromValue(m_prevTimeout), &err);
            ok = getProp(m_adapter, QStringLiteral("Discoverable")).toBool() == m_prevDiscoverable;
        }
        if (ok)
            log("adapter %s restored", m_adapter);
        else
            log("WARNING: could not restore adapter %s", m_adapter);
        m_adapter.clear();
        m_active = false;
        if (ok)
            QFile::remove(stateFilePath());     // keep the file on failure: the next start retries
        return ok;
    }

    void saveToDisk()
    {
        QFile f(stateFilePath());
        if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            QTextStream(&f) << m_adapter << '\n' << (m_prevDiscoverable ? 1 : 0) << '\n' << m_prevTimeout << '\n';
        }
    }

    void restoreFromDisk()
    {
        setKernelNobondJustWorks(false);
        QFile f(stateFilePath());
        if (!f.open(QIODevice::ReadOnly))
            return;
        QTextStream in(&f);
        const QString adapter = in.readLine();
        const int disc = in.readLine().toInt();
        const uint timeout = in.readLine().toUInt();
        f.close();
        if (!adapter.isEmpty()) {
            log("adapter is %s", adapter);
            m_adapter = adapter;
            m_prevDiscoverable = disc != 0;
            m_prevTimeout = timeout;
            log("repairing adapter state left by an earlier run");
            restore();
        }
    }

    QDBusServiceWatcher m_watcher;
    WifiLease m_wifi;
    QString m_wifiHolder;
    QDBusMessage m_wifiMessage;
    WifiOffer m_offer;
    QString m_offerHolder;
    QDBusMessage m_offerMessage;
    QSet<QString> m_holders;
    QString m_adapter;
    bool m_active = false;
    bool m_prevDiscoverable = false;
    uint m_prevTimeout = 0;
};

class BtdAdaptor : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.mediashare.Bluetooth1")
    Q_PROPERTY(uint ApiVersion READ apiVersion)
public:
    explicit BtdAdaptor(Btd *btd) : QDBusAbstractAdaptor(btd), m_btd(btd) {}
    uint apiVersion() const { return ApiVersion; }

public slots:
    QString Probe() { return m_btd->probe(); }

    void AcquireConnectable()
    {
        const QString who = m_btd->caller();
        QString error;
        if (who.isEmpty())
            m_btd->fail(QStringLiteral("cannot identify the caller"));
        else if (!m_btd->acquire(who, &error))
            m_btd->fail(error);
    }

    void ReleaseConnectable()
    {
        const QString who = m_btd->caller();
        if (!who.isEmpty())
            m_btd->release(who);
    }

    void JoinWifi(const QString &ssid, const QString &passphrase, uint frequencyMHz)
    {
        m_btd->joinWifi(ssid, passphrase, frequencyMHz);
    }

    void LeaveWifi() { m_btd->leaveWifi(m_btd->caller()); }

    // The reply (ifname, ssid, passphrase, frequency, address) is sent later by Btd::offerFinished;
    // the signature only describes it for introspection.
    QString OfferWifi(QString &ssid, QString &passphrase, uint &frequencyMHz, QString &address)
    {
        Q_UNUSED(ssid);
        Q_UNUSED(passphrase);
        Q_UNUSED(frequencyMHz);
        Q_UNUSED(address);
        m_btd->offerWifi();
        return QString();
    }

    void ReleaseWifiOffer() { m_btd->releaseOffer(m_btd->caller()); }

private:
    Btd *m_btd;
};

static int signalFd[2] = { -1, -1 };

static void onSignal(int)
{
    const char byte = 1;
    if (signalFd[0] >= 0 && write(signalFd[0], &byte, 1) < 0) { }
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    qDBusRegisterMetaType<InterfaceMap>();
    qDBusRegisterMetaType<ManagedObjects>();
    qDBusRegisterMetaType<ScanChannel>();
    qDBusRegisterMetaType<QList<ScanChannel>>();
    qDBusRegisterMetaType<QList<QByteArray>>();
    if (socketpair(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0, signalFd) != 0) {
        fprintf(stderr, "mediashare-btd: cannot create signal socket\n");
        return 1;
    }
    QSocketNotifier signalNotifier(signalFd[1], QSocketNotifier::Read);
    QObject::connect(&signalNotifier, &QSocketNotifier::activated, &app, [&] {
        char bytes[32];
        while (read(signalFd[1], bytes, sizeof(bytes)) > 0) { }
        signalNotifier.setEnabled(false);
        app.quit();
    });
    signal(SIGTERM, onSignal);
    signal(SIGINT, onSignal);

    QDBusConnection bus = QDBusConnection::systemBus();
    if (!bus.isConnected()) {
        fprintf(stderr, "mediashare-btd: no system bus\n");
        return 1;
    }
    Btd btd;
    new BtdAdaptor(&btd);
    if (!bus.registerObject(QLatin1String(ObjectPath), &btd, QDBusConnection::ExportAdaptors)
        || !bus.registerService(QLatin1String(ServiceName))) {
        fprintf(stderr, "mediashare-btd: cannot own %s\n", ServiceName);
        return 1;
    }
    const int rc = app.exec();
    signal(SIGTERM, SIG_DFL);
    signal(SIGINT, SIG_DFL);
    close(signalFd[0]);
    close(signalFd[1]);
    return rc;
}

#include "btd.moc"
