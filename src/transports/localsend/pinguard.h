#pragma once

#include <QByteArray>
#include <QDateTime>
#include <QHash>
#include <QHostAddress>
#include <QList>
#include <QString>

namespace MediaShare {
namespace LocalSend {

// Checks a PIN and rate-limits wrong guesses per source address.
class PinGuard
{
public:
    enum Result { Ok, Wrong, Limited };

    void setPin(const QString &pin) { m_pin = pin; }
    void setLimits(int attempts, int windowMs) { m_attempts = attempts; m_windowMs = windowMs; }
    bool required() const { return !m_pin.isEmpty(); }

    Result check(const QHostAddress &from, const QString &given)
    {
        if (m_pin.isEmpty())
            return Ok;
        if (given.isEmpty())
            return Wrong;
        const qint64 now = QDateTime::currentMSecsSinceEpoch();
        QHostAddress network = from;
        if (from.protocol() == QAbstractSocket::IPv6Protocol) {
            Q_IPV6ADDR bytes = from.toIPv6Address();
            for (int i = 8; i < 16; ++i) bytes[i] = 0;
            network = QHostAddress(bytes);
        }
        const QString key = network.toString();
        while (!m_global.isEmpty() && now - m_global.first() > m_windowMs)
            m_global.removeFirst();
        if (m_global.size() >= m_attempts * 20)
            return Limited;
        for (auto it = m_fails.begin(); it != m_fails.end();) {
            while (!it.value().isEmpty() && now - it.value().first() > m_windowMs)
                it.value().removeFirst();
            if (it.value().isEmpty()) it = m_fails.erase(it); else ++it;
        }
        if (!m_fails.contains(key) && m_fails.size() >= 256)
            return Limited;
        QList<qint64> &fails = m_fails[key];
        while (!fails.isEmpty() && now - fails.first() > m_windowMs)
            fails.removeFirst();
        if (fails.size() >= m_attempts)
            return Limited;
        if (equal(given.toUtf8(), m_pin.toUtf8()))
            return Ok;
        fails << now;
        m_global << now;
        return Wrong;
    }

private:
    static bool equal(const QByteArray &a, const QByteArray &b)
    {
        int diff = a.size() ^ b.size();
        for (int i = 0; i < b.size(); ++i)
            diff |= (i < a.size() ? a[i] : 0) ^ b[i];
        return diff == 0;
    }
    QString m_pin;
    int m_attempts = 3;
    int m_windowMs = 60000;
    QHash<QString, QList<qint64>> m_fails;
    QList<qint64> m_global;
};

} // namespace LocalSend
} // namespace MediaShare
