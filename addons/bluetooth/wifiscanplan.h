#pragma once

// Channel plan of the frequency-directed Wi-Fi join (docs/quickshare-bluetooth-addon-api.md).
// Header-only and QtCore only so that it can be unit-tested without D-Bus.

#include <QList>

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

} // namespace WifiScanPlan
