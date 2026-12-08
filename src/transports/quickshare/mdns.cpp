#include "mdns.h"

#include <QDataStream>
#include <QNetworkAddressEntry>

namespace MediaShare {
namespace QuickShare {

static const quint16 MdnsPort = 5353;
static const char MdnsGroup[] = "224.0.0.251";
static const int MaxRecordsPerSection = 256;

// ---- codec ----

static void putName(QByteArray &out, const QString &name)
{
    const QStringList labels = name.split(QLatin1Char('.'), QString::SkipEmptyParts);
    for (const QString &l : labels) {
        const QByteArray b = l.toUtf8().left(63);
        out.append(char(b.size()));
        out.append(b);
    }
    out.append('\0');
}

static void put16(QByteArray &o, quint16 v) { o.append(char(v >> 8)); o.append(char(v & 0xff)); }
static void put32(QByteArray &o, quint32 v) { put16(o, quint16(v >> 16)); put16(o, quint16(v & 0xffff)); }

static void putRecord(QByteArray &out, const DnsRecord &r)
{
    putName(out, r.name);
    put16(out, r.type);
    put16(out, r.cls);
    put32(out, r.ttl);
    QByteArray rd;
    switch (r.type) {
    case DnsPtr: putName(rd, r.target); break;
    case DnsSrv:
        put16(rd, 0);               // priority
        put16(rd, 0);               // weight
        put16(rd, r.port);
        putName(rd, r.target);
        break;
    case DnsTxt:
        if (r.txt.isEmpty())
            rd.append('\0');
        for (const QByteArray &s : r.txt) {
            const QByteArray t = s.left(255);
            rd.append(char(t.size()));
            rd.append(t);
        }
        break;
    case DnsA: put32(rd, r.address.toIPv4Address()); break;
    default: break;
    }
    put16(out, quint16(rd.size()));
    out.append(rd);
}

QByteArray encodeDnsMessage(const DnsMessage &m)
{
    QByteArray out;
    put16(out, m.id);
    put16(out, m.flags);
    put16(out, quint16(m.questions.size()));
    put16(out, quint16(m.answers.size()));
    put16(out, quint16(m.authorities.size()));
    put16(out, quint16(m.additionals.size()));
    for (const DnsQuestion &q : m.questions) {
        putName(out, q.name);
        put16(out, q.type);
        put16(out, q.cls);
    }
    for (const DnsRecord &r : m.answers) putRecord(out, r);
    for (const DnsRecord &r : m.authorities) putRecord(out, r);
    for (const DnsRecord &r : m.additionals) putRecord(out, r);
    return out;
}

namespace {

struct Cursor {
    const QByteArray &d;
    int pos;
    bool u8(quint8 *v) { if (pos + 1 > d.size()) return false; *v = quint8(d.at(pos++)); return true; }
    bool u16(quint16 *v)
    {
        if (pos + 2 > d.size()) return false;
        *v = quint16((quint8(d.at(pos)) << 8) | quint8(d.at(pos + 1)));
        pos += 2;
        return true;
    }
    bool u32(quint32 *v)
    {
        quint16 a, b;
        if (!u16(&a) || !u16(&b)) return false;
        *v = (quint32(a) << 16) | b;
        return true;
    }
};

// Reads a possibly compressed name starting at *pos; advances *pos past the in-place part.
bool readName(const QByteArray &d, int *pos, QString *name)
{
    QStringList labels;
    int p = *pos;
    int end = -1;
    int jumps = 0;
    int total = 0;
    for (;;) {
        if (p >= d.size()) return false;
        const quint8 len = quint8(d.at(p));
        if ((len & 0xC0) == 0xC0) {
            if (p + 2 > d.size()) return false;
            const int off = ((len & 0x3F) << 8) | quint8(d.at(p + 1));
            if (end < 0) end = p + 2;
            if (++jumps > 16 || off >= d.size()) return false;
            p = off;
            continue;
        }
        if (len & 0xC0) return false;
        p++;
        if (len == 0) break;
        if (p + len > d.size()) return false;
        total += len + 1;
        if (total > 255) return false;
        labels << QString::fromUtf8(d.mid(p, len));
        p += len;
    }
    *pos = end >= 0 ? end : p;
    *name = labels.join(QLatin1Char('.'));
    return true;
}

bool readRecord(const QByteArray &d, int *pos, DnsRecord *r)
{
    if (!readName(d, pos, &r->name)) return false;
    Cursor c{d, *pos};
    quint16 rdlen;
    if (!c.u16(&r->type) || !c.u16(&r->cls) || !c.u32(&r->ttl) || !c.u16(&rdlen)) return false;
    const int rdStart = c.pos;
    if (rdStart + rdlen > d.size()) return false;
    int p = rdStart;
    switch (r->type) {
    case DnsPtr:
        if (!readName(d, &p, &r->target)) return false;
        break;
    case DnsSrv: {
        Cursor s{d, rdStart};
        quint16 prio, weight;
        if (!s.u16(&prio) || !s.u16(&weight) || !s.u16(&r->port)) return false;
        p = s.pos;
        if (!readName(d, &p, &r->target)) return false;
        break;
    }
    case DnsTxt: {
        int q = rdStart;
        while (q < rdStart + rdlen) {
            const int len = quint8(d.at(q++));
            if (q + len > rdStart + rdlen) return false;
            if (len > 0) r->txt << d.mid(q, len);
            q += len;
        }
        break;
    }
    case DnsA:
        if (rdlen != 4) return false;
        r->address = QHostAddress((quint32(quint8(d.at(rdStart))) << 24) | (quint32(quint8(d.at(rdStart + 1))) << 16)
                                  | (quint32(quint8(d.at(rdStart + 2))) << 8) | quint8(d.at(rdStart + 3)));
        break;
    default: break;
    }
    *pos = rdStart + rdlen;
    return true;
}

} // namespace

bool decodeDnsMessage(const QByteArray &data, DnsMessage *out)
{
    *out = DnsMessage();
    Cursor c{data, 0};
    quint16 qd, an, ns, ar;
    if (!c.u16(&out->id) || !c.u16(&out->flags) || !c.u16(&qd) || !c.u16(&an) || !c.u16(&ns) || !c.u16(&ar))
        return false;
    if (qd > MaxRecordsPerSection || an > MaxRecordsPerSection || ns > MaxRecordsPerSection
        || ar > MaxRecordsPerSection)
        return false;
    int pos = c.pos;
    for (int i = 0; i < qd; ++i) {
        DnsQuestion q;
        if (!readName(data, &pos, &q.name)) return false;
        Cursor k{data, pos};
        if (!k.u16(&q.type) || !k.u16(&q.cls)) return false;
        pos = k.pos;
        out->questions << q;
    }
    auto readSection = [&](int n, QList<DnsRecord> *list) {
        for (int i = 0; i < n; ++i) {
            DnsRecord r;
            if (!readRecord(data, &pos, &r)) return false;
            list->append(r);
        }
        return true;
    };
    return readSection(an, &out->answers) && readSection(ns, &out->authorities)
           && readSection(ar, &out->additionals);
}

// ---- Mdns ----

QList<QNetworkInterface> Mdns::usableInterfaces()
{
    QList<QNetworkInterface> out;
    const auto all = QNetworkInterface::allInterfaces();
    for (const QNetworkInterface &i : all) {
        const auto f = i.flags();
        if (!(f & QNetworkInterface::IsUp) || !(f & QNetworkInterface::IsRunning)
            || !(f & QNetworkInterface::CanMulticast) || (f & QNetworkInterface::IsLoopBack)
            || (f & QNetworkInterface::IsPointToPoint))
            continue;
        if (!ipv4Addresses(i).isEmpty())
            out << i;
    }
    return out;
}

QList<QHostAddress> Mdns::ipv4Addresses(const QNetworkInterface &iface)
{
    QList<QHostAddress> out;
    const auto entries = iface.addressEntries();
    for (const QNetworkAddressEntry &e : entries) {
        if (e.ip().protocol() == QAbstractSocket::IPv4Protocol)
            out << e.ip();
    }
    return out;
}

Mdns::Mdns(QObject *parent) : QObject(parent)
{
    qRegisterMetaType<MediaShare::QuickShare::Mdns::Found>("MediaShare::QuickShare::Mdns::Found");
    connect(&m_socket, &QUdpSocket::readyRead, this, &Mdns::onReadyRead);
    m_announceTimer.setInterval(1000);
    connect(&m_announceTimer, &QTimer::timeout, this, [this] {
        if (m_announcesLeft > 0) {
            sendAnnouncement(false);
            if (--m_announcesLeft == 0)
                m_announceTimer.setInterval(60000);   // then every minute
        } else {
            sendAnnouncement(false);
        }
    });
    connect(&m_queryTimer, &QTimer::timeout, this, &Mdns::onQueryTimer);
    m_sweepTimer.setInterval(5000);
    connect(&m_sweepTimer, &QTimer::timeout, this, &Mdns::sweep);
}

Mdns::~Mdns() { stop(); }

bool Mdns::start()
{
    if (m_running)
        return true;
    if (!m_socket.bind(QHostAddress::AnyIPv4, MdnsPort, QUdpSocket::ShareAddress | QUdpSocket::ReuseAddressHint))
        return false;
    m_socket.setSocketOption(QAbstractSocket::MulticastTtlOption, 255);
    m_socket.setSocketOption(QAbstractSocket::MulticastLoopbackOption, 1);
    m_running = true;
    joinGroups();
    m_sweepTimer.start();
    if (m_advertising)
        advertise(m_service);
    if (!m_browseType.isEmpty())
        browse(m_browseType);
    return true;
}

void Mdns::stop()
{
    if (!m_running)
        return;
    if (m_advertising)
        sendAnnouncement(true);
    m_announceTimer.stop();
    m_queryTimer.stop();
    m_sweepTimer.stop();
    m_socket.close();
    m_running = false;
    const QStringList instances = m_entries.keys();
    m_entries.clear();
    m_hostAddrs.clear();
    for (const QString &i : instances)
        emit serviceLost(i);
}

void Mdns::joinGroups()
{
    m_ifaces = usableInterfaces();
    const QHostAddress group(QString::fromLatin1(MdnsGroup));
    for (const QNetworkInterface &i : m_ifaces)
        m_socket.joinMulticastGroup(group, i);   // a repeat join fails harmlessly
}

void Mdns::refresh()
{
    if (!m_running)
        return;
    joinGroups();
    if (m_advertising)
        advertise(m_service);
    if (!m_browseType.isEmpty())
        browse(m_browseType);
}

void Mdns::queryOnce()
{
    if (!m_running || m_browseType.isEmpty())
        return;
    sendQuery(buildQuery(typeLocal()));
}

void Mdns::advertise(const Service &service)
{
    m_service = service;
    m_advertising = true;
    if (!m_running)
        return;
    m_announcesLeft = 3;
    m_announceTimer.setInterval(1000);
    sendAnnouncement(false);
    m_announceTimer.start();
}

void Mdns::stopAdvertising()
{
    if (m_advertising && m_running)
        sendAnnouncement(true);
    m_advertising = false;
    m_announceTimer.stop();
}

void Mdns::browse(const QString &type)
{
    m_browseType = type;
    if (!m_running)
        return;
    m_queryIntervalMs = 1000;
    sendQuery(buildQuery(typeLocal()));
    m_queryTimer.start(m_queryIntervalMs);
}

void Mdns::onQueryTimer()
{
    sendQuery(buildQuery(typeLocal()));
    m_queryIntervalMs = qMin(m_queryIntervalMs * 2, 30000);
    m_queryTimer.start(m_queryIntervalMs);
}

DnsMessage Mdns::buildQuery(const QString &typeLocalName)
{
    DnsMessage m;
    DnsQuestion q;
    q.name = typeLocalName;
    q.type = DnsPtr;
    q.cls = 1;
    m.questions << q;
    return m;
}

DnsMessage Mdns::buildAnnouncement(const Service &s, const QList<QHostAddress> &addrs, bool goodbye)
{
    const QString typeName = s.type + QLatin1String(".local");
    const QString instName = s.instance + QLatin1Char('.') + typeName;
    const QString hostName = s.host + QLatin1String(".local");
    DnsMessage m;
    m.flags = 0x8400;                            // response, authoritative
    DnsRecord ptr;
    ptr.name = typeName; ptr.type = DnsPtr; ptr.cls = 1; ptr.ttl = goodbye ? 0 : 4500; ptr.target = instName;
    m.answers << ptr;
    DnsRecord srv;
    srv.name = instName; srv.type = DnsSrv; srv.cls = 0x8001; srv.ttl = goodbye ? 0 : 120;
    srv.port = s.port; srv.target = hostName;
    m.additionals << srv;
    DnsRecord txt;
    txt.name = instName; txt.type = DnsTxt; txt.cls = 0x8001; txt.ttl = goodbye ? 0 : 4500; txt.txt = s.txt;
    m.additionals << txt;
    for (const QHostAddress &a : addrs) {
        DnsRecord ar;
        ar.name = hostName; ar.type = DnsA; ar.cls = 0x8001; ar.ttl = goodbye ? 0 : 120; ar.address = a;
        m.additionals << ar;
    }
    return m;
}

void Mdns::sendOn(const QNetworkInterface &iface, const DnsMessage &m)
{
    m_socket.setMulticastInterface(iface);
    m_socket.writeDatagram(encodeDnsMessage(m), QHostAddress(QString::fromLatin1(MdnsGroup)), MdnsPort);
}

void Mdns::sendQuery(const DnsMessage &q)
{
    if (!m_running)
        return;
    for (const QNetworkInterface &i : m_ifaces)
        sendOn(i, q);
}

void Mdns::sendAnnouncement(bool goodbye)
{
    if (!m_running)
        return;
    for (const QNetworkInterface &i : m_ifaces)
        sendOn(i, buildAnnouncement(m_service, ipv4Addresses(i), goodbye));
}

void Mdns::onReadyRead()
{
    while (m_socket.hasPendingDatagrams()) {
        QByteArray buf;
        buf.resize(int(m_socket.pendingDatagramSize()));
        m_socket.readDatagram(buf.data(), buf.size());
        DnsMessage m;
        if (buf.size() > 12 && buf.size() <= 9000 && decodeDnsMessage(buf, &m))
            handle(m);
    }
}

void Mdns::handle(const DnsMessage &m)
{
    if (!m.isResponse()) {
        respondTo(m);
        return;
    }
    QList<QString> touched;
    for (const DnsRecord &r : m.answers) ingest(r, &touched);
    for (const DnsRecord &r : m.additionals) ingest(r, &touched);
    for (const QString &i : touched)
        maybeEmit(i);
}

void Mdns::respondTo(const DnsMessage &query)
{
    if (!m_advertising)
        return;
    const QString typeName = (m_service.type + QLatin1String(".local")).toLower();
    const QString instName = (m_service.instance + QLatin1Char('.') + typeName).toLower();
    const QString hostName = (m_service.host + QLatin1String(".local")).toLower();
    for (const DnsQuestion &q : query.questions) {
        const QString n = q.name.toLower();
        if ((n == typeName && (q.type == DnsPtr || q.type == DnsAny))
            || (n == instName && (q.type == DnsSrv || q.type == DnsTxt || q.type == DnsAny))
            || (n == hostName && (q.type == DnsA || q.type == DnsAny))) {
            sendAnnouncement(false);     // the announcement carries PTR, SRV, TXT and A
            return;
        }
    }
}

void Mdns::ingest(const DnsRecord &r, QList<QString> *touched)
{
    if (m_browseType.isEmpty())
        return;
    const QString tl = typeLocal().toLower();
    const QString suffix = QLatin1Char('.') + tl;
    const QDateTime now = QDateTime::currentDateTime();
    const int ttlCap = 120;

    if (r.type == DnsPtr && r.name.toLower() == tl) {
        if (!r.target.toLower().endsWith(suffix))
            return;
        const QString inst = r.target.left(r.target.size() - suffix.size());
        if (inst.isEmpty() || inst == m_service.instance)
            return;                                         // ignore our own advertisement
        if (r.ttl == 0) {
            if (m_entries.remove(inst) > 0)
                emit serviceLost(inst);
            return;
        }
        if (!m_entries.contains(inst) && m_entries.size() >= 256)
            return;
        Entry &e = m_entries[inst];
        e.expiry = now.addSecs(qMin<int>(int(r.ttl), ttlCap));
        touched->append(inst);
        return;
    }
    if (r.name.toLower().endsWith(suffix)) {
        const QString inst = r.name.left(r.name.size() - suffix.size());
        auto it = m_entries.find(inst);
        if (it == m_entries.end())
            return;
        if (r.type == DnsSrv && r.ttl > 0) {
            it->host = r.target.toLower();
            it->port = r.port;
            it->haveSrv = true;
            touched->append(inst);
        } else if (r.type == DnsTxt && r.ttl > 0) {
            it->txt.clear();
            for (const QByteArray &s : r.txt) {
                const int eq = s.indexOf('=');
                if (eq > 0)
                    it->txt.insert(QString::fromUtf8(s.left(eq)), s.mid(eq + 1));
            }
            it->haveTxt = true;
            touched->append(inst);
        }
        return;
    }
    if (r.type == DnsA && r.ttl > 0) {
        const QString host = r.name.toLower();
        bool referenced = false;
        for (auto it = m_entries.constBegin(); it != m_entries.constEnd(); ++it)
            referenced |= it->host == host;
        if (!referenced || (!m_hostAddrs.contains(host) && m_hostAddrs.size() >= 256))
            return;
        QList<QHostAddress> &list = m_hostAddrs[host];
        if (!list.contains(r.address) && list.size() < 16)
            list << r.address;
        for (auto it = m_entries.constBegin(); it != m_entries.constEnd(); ++it) {
            if (it->host == r.name.toLower())
                touched->append(it.key());
        }
    }
}

void Mdns::maybeEmit(const QString &instance)
{
    auto it = m_entries.find(instance);
    if (it == m_entries.end())
        return;
    Entry &e = *it;
    const QDateTime now = QDateTime::currentDateTime();
    if (!e.haveSrv || !e.haveTxt || m_hostAddrs.value(e.host).isEmpty()) {
        if (!e.lastResolve.isValid() || e.lastResolve.msecsTo(now) > 1000) {
            e.lastResolve = now;
            DnsMessage q;
            DnsQuestion qi;
            qi.name = instance + QLatin1Char('.') + typeLocal();
            qi.type = DnsAny;
            q.questions << qi;
            if (e.haveSrv) {
                DnsQuestion qa;
                qa.name = e.host; qa.type = DnsA;
                q.questions << qa;
            }
            sendQuery(q);
        }
        return;
    }
    Found f;
    f.instance = instance;
    f.host = e.host;
    f.port = e.port;
    f.addresses = m_hostAddrs.value(e.host);
    f.txt = e.txt;
    QStringList parts;
    for (const QHostAddress &a : f.addresses) parts << a.toString();
    const QString key = e.host + QLatin1Char('|') + QString::number(e.port) + QLatin1Char('|')
                        + parts.join(QLatin1Char(',')) + QLatin1Char('|') + QString::fromLatin1(e.txt.value(QStringLiteral("n")));
    if (key == e.emittedKey)
        return;
    e.emittedKey = key;
    emit serviceFound(f);
}

void Mdns::sweep()
{
    const QDateTime now = QDateTime::currentDateTime();
    QStringList gone;
    for (auto it = m_entries.constBegin(); it != m_entries.constEnd(); ++it) {
        if (it->expiry < now)
            gone << it.key();
    }
    for (const QString &g : gone) {
        m_entries.remove(g);
        emit serviceLost(g);
    }
    for (auto it = m_hostAddrs.begin(); it != m_hostAddrs.end();) {
        bool referenced = false;
        for (auto entry = m_entries.constBegin(); entry != m_entries.constEnd(); ++entry)
            referenced |= entry->host == it.key();
        if (!referenced) it = m_hostAddrs.erase(it); else ++it;
    }
}

} // namespace QuickShare
} // namespace MediaShare
