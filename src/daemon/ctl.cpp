// mediashare-ctl: command line client for the D-Bus API, for testing.
#include <QCoreApplication>
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusReply>
#include <QDBusVariant>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTimer>

typedef QList<QVariantMap> MapList;
Q_DECLARE_METATYPE(MapList)

static QJsonValue toJson(const QVariant &v);

static QJsonValue fromArg(const QDBusArgument &a)
{
    const QString sig = a.currentSignature();
    if (sig == "a{sv}") {
        QVariantMap m;
        a >> m;
        return toJson(m);
    }
    if (sig == "aa{sv}") {
        MapList l;
        a >> l;
        QJsonArray arr;
        for (const QVariantMap &m : l)
            arr << toJson(m);
        return arr;
    }
    if (sig == "as") {
        QStringList l;
        a >> l;
        return toJson(l);
    }
    return QJsonValue(QStringLiteral("<") + sig + ">");
}

static QJsonValue toJson(const QVariant &v)
{
    if (v.userType() == qMetaTypeId<QDBusArgument>())
        return fromArg(v.value<QDBusArgument>());
    if (v.userType() == qMetaTypeId<QDBusVariant>())
        return toJson(v.value<QDBusVariant>().variant());
    switch (int(v.type())) {
    case QVariant::Map: {
        QJsonObject o;
        const QVariantMap m = v.toMap();
        for (auto it = m.begin(); it != m.end(); ++it)
            o[it.key()] = toJson(it.value());
        return o;
    }
    case QVariant::List: {
        QJsonArray a;
        for (const QVariant &x : v.toList())
            a << toJson(x);
        return a;
    }
    case QVariant::StringList: {
        QJsonArray a;
        for (const QString &x : v.toStringList())
            a << x;
        return a;
    }
    case QVariant::Bool: return v.toBool();
    case QVariant::LongLong: case QVariant::ULongLong: return double(v.toLongLong());
    case QVariant::Int: case QVariant::UInt: return v.toInt();
    default: return v.toString();
    }
}

static void print(const QVariant &v)
{
    const QJsonValue j = toJson(v);
    QJsonDocument d = j.isArray() ? QJsonDocument(j.toArray()) : QJsonDocument(j.toObject());
    if (j.isArray() || j.isObject())
        printf("%s\n", d.toJson(QJsonDocument::Indented).constData());
    else
        printf("%s\n", qPrintable(j.toVariant().toString()));
}

static int usage()
{
    printf("usage: mediashare-ctl <command> [args]\n"
           "  peers | protocols | transfers | settings | self-test <proto>\n"
           "  history [limit] | clear-history | remove-history <id>\n"
           "  send <peerId> <file...> | send-via <transportId> <peerId> <file...> | send-text <peerId> <text>\n"
           "  accept <tid> | reject <tid> | cancel <tid> | retry <tid>\n"
           "  enable <proto> | disable <proto> | refresh | add-peer <address>\n"
           "  set <key> <value>\n"
           "  watch [seconds]    print signals\n");
    return 2;
}

class Watcher : public QObject
{
    Q_OBJECT
public slots:
    void peerAdded(const QVariantMap &m) { print2("PeerAdded", m); }
    void peerChanged(const QVariantMap &m) { print2("PeerChanged", m); }
    void peerRemoved(const QString &id) { printf("PeerRemoved %s\n", qPrintable(id)); fflush(stdout); }
    void incoming(const QVariantMap &m) { print2("IncomingRequest", m); }
    void transfer(const QVariantMap &m) { print2("TransferChanged", m); }
    void protocol(const QVariantMap &m) { print2("ProtocolChanged", m); }
    void setting(const QString &k, const QDBusVariant &v)
    {
        printf("SettingChanged %s=%s\n", qPrintable(k), qPrintable(v.variant().toString()));
        fflush(stdout);
    }
private:
    static void print2(const char *name, const QVariantMap &m)
    {
        printf("%s %s\n", name,
               QJsonDocument(toJson(m).toObject()).toJson(QJsonDocument::Compact).constData());
        fflush(stdout);
    }
};

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    qDBusRegisterMetaType<MapList>();
    const QStringList a = app.arguments().mid(1);
    if (a.isEmpty())
        return usage();

    QDBusInterface i(QStringLiteral("org.mediashare.MediaShare"), QStringLiteral("/org/mediashare/MediaShare"),
                     QStringLiteral("org.mediashare.MediaShare1"), QDBusConnection::sessionBus());
    if (!i.isValid()) {
        printf("cannot reach org.mediashare.MediaShare: %s\n", qPrintable(i.lastError().message()));
        return 1;
    }

    const QString cmd = a[0];
    QString method;
    QVariantList args;
    auto need = [&](int n) { return a.size() >= n + 1; };

    if (cmd == "watch") {
        Watcher w;
        QDBusConnection b = QDBusConnection::sessionBus();
        const QString s = "org.mediashare.MediaShare", p = "/org/mediashare/MediaShare",
                      f = "org.mediashare.MediaShare1";
        b.connect(s, p, f, "PeerAdded", &w, SLOT(peerAdded(QVariantMap)));
        b.connect(s, p, f, "PeerChanged", &w, SLOT(peerChanged(QVariantMap)));
        b.connect(s, p, f, "PeerRemoved", &w, SLOT(peerRemoved(QString)));
        b.connect(s, p, f, "IncomingRequest", &w, SLOT(incoming(QVariantMap)));
        b.connect(s, p, f, "TransferChanged", &w, SLOT(transfer(QVariantMap)));
        b.connect(s, p, f, "ProtocolChanged", &w, SLOT(protocol(QVariantMap)));
        b.connect(s, p, f, "SettingChanged", &w, SLOT(setting(QString,QDBusVariant)));
        i.call("GetPeers");   // counts as a UI client, keeps the daemon alive and running
        QTimer::singleShot(a.value(1, "10").toInt() * 1000, &app, &QCoreApplication::quit);
        return app.exec();
    }
    if (cmd == "peers") method = "GetPeers";
    else if (cmd == "protocols") method = "GetProtocols";
    else if (cmd == "transfers") method = "GetTransfers";
    else if (cmd == "settings") method = "GetSettings";
    else if (cmd == "refresh") method = "RefreshPeers";
    else if (cmd == "clear-history") method = "ClearHistory";
    else if (cmd == "history") { method = "GetHistory"; args << a.value(1, "50").toInt(); }
    else if (cmd == "remove-history" && need(1)) { method = "RemoveHistory"; args << a[1]; }
    else if (cmd == "self-test" && need(1)) { method = "RunSelfTest"; args << a[1]; }
    else if (cmd == "send" && need(2)) { method = "Send"; args << a[1] << QVariant(a.mid(2)) << QString(); }
    else if (cmd == "send-via" && need(3)) { method = "Send"; args << a[2] << QVariant(a.mid(3)) << a[1]; }
    else if (cmd == "send-text" && need(2)) { method = "SendText"; args << a[1] << a[2]; }
    else if (cmd == "accept" && need(1)) { method = "Accept"; args << a[1]; }
    else if (cmd == "reject" && need(1)) { method = "Reject"; args << a[1]; }
    else if (cmd == "cancel" && need(1)) { method = "Cancel"; args << a[1]; }
    else if (cmd == "retry" && need(1)) { method = "Retry"; args << a[1]; }
    else if (cmd == "enable" && need(1)) { method = "SetProtocolEnabled"; args << a[1] << true; }
    else if (cmd == "disable" && need(1)) { method = "SetProtocolEnabled"; args << a[1] << false; }
    else if (cmd == "add-peer" && need(1)) { method = "AddPeerByAddress"; args << a[1]; }
    else if (cmd == "set" && need(2)) {
        // Boolean for the bool setting, strings for everything else.
        QVariant v = a[2];
        if (a[1] == "sortPictures")
            v = (a[2] == "true" || a[2] == "1");
        method = "SetSetting";
        args << a[1] << QVariant::fromValue(QDBusVariant(v));
    } else {
        return usage();
    }

    QDBusMessage reply = i.callWithArgumentList(QDBus::Block, method, args);
    if (reply.type() == QDBusMessage::ErrorMessage) {
        printf("error: %s: %s\n", qPrintable(reply.errorName()), qPrintable(reply.errorMessage()));
        return 1;
    }
    for (const QVariant &v : reply.arguments())
        print(v);
    return 0;
}

#include "ctl.moc"
