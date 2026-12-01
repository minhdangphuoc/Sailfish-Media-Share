#pragma once

// Channel plan of the frequency-directed Wi-Fi join (docs/quickshare-bluetooth-addon-api.md).
// Header-only and QtCore only so that it can be unit-tested without D-Bus.

#include <QByteArray>
#include <QCryptographicHash>
#include <QList>
#include <QMessageAuthenticationCode>
#include <QString>

namespace WifiScanPlan {

const int MaxScanChannels = 9;   // the MediaTek driver answers requests of 10 or more channels from its scan cache

inline bool validFrequency(uint f) { return (f >= 2412 && f <= 2484) || (f >= 5160 && f <= 5885); }

// Fallback channel lists, scanned in turn after the offered channel alone; each has at most MaxScanChannels entries.
inline QList<QList<uint>> fallbackBatches(uint offered)   // offered: a valid frequency or 0 (unknown)
{
    QList<QList<uint>> b;
    b << (QList<uint>() << 2412 << 2417 << 2422 << 2427 << 2432 << 2437 << 2442)
      << (QList<uint>() << 2447 << 2452 << 2457 << 2462 << 2467 << 2472);
    if (offered == 0 || offered >= 5000)
        b << (QList<uint>() << 5180 << 5200 << 5220 << 5240)
          << (QList<uint>() << 5745 << 5765 << 5785 << 5805 << 5825);
    if (offered != 0)
        b << (QList<uint>() << offered);
    return b;
}

inline QByteArray pbkdf2HmacSha1(const QByteArray &password, const QByteArray &salt,
                                  int iterations = 4096, int dkLen = 32)
{
    QByteArray out;
    out.reserve(dkLen);
    for (quint32 block = 1; out.size() < dkLen; ++block) {
        QByteArray init = salt;
        init.append(char((block >> 24) & 0xff));
        init.append(char((block >> 16) & 0xff));
        init.append(char((block >> 8) & 0xff));
        init.append(char(block & 0xff));
        QByteArray u = QMessageAuthenticationCode::hash(init, password, QCryptographicHash::Sha1);
        QByteArray t = u;
        for (int i = 1; i < iterations; ++i) {
            u = QMessageAuthenticationCode::hash(u, password, QCryptographicHash::Sha1);
            for (int j = 0; j < t.size(); ++j)
                t[j] = char(uchar(t[j]) ^ uchar(u[j]));
        }
        out.append(t);
    }
    out.truncate(dkLen);
    return out;
}

// 64-hex raw PSK or IEEE 802.11i PBKDF2-HMAC-SHA1 derived hex key for wpa_supplicant.conf.
inline QString wpaPskHex(const QString &ssid, const QString &pass)
{
    if (pass.size() == 64) {
        bool allHex = true;
        for (const QChar c : pass) {
            const ushort u = c.unicode();
            const bool hex = (u >= '0' && u <= '9') || (u >= 'a' && u <= 'f') || (u >= 'A' && u <= 'F');
            if (!hex) {
                allHex = false;
                break;
            }
        }
        if (allHex)
            return pass.toLower();
    }
    return QString::fromLatin1(pbkdf2HmacSha1(pass.toUtf8(), ssid.toUtf8(), 4096, 32).toHex());
}

} // namespace WifiScanPlan
