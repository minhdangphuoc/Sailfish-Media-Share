#pragma once

// Client of the optional privileged Bluetooth helper (docs/quickshare-bluetooth-addon-api.md).
// While Quick Share receives, it asks the helper to keep the adapter connectable so an Android
// phone can page us. Without the helper the Bluetooth receive path cannot work, and
// unavailableReason() says so; sending over Bluetooth does not need it.

#include <QObject>
#include <QString>

namespace MediaShare {
namespace QuickShare {

// Reads the helper's Probe() JSON. Empty string when usable, otherwise a short reason.
QString btConnectableReasonFromProbe(const QByteArray &json, int minApiVersion = 1);
// True when Probe() JSON reports API >= 5 and non-disruptive p2p0 JoinWifi support.
bool btP2pJoinFromProbe(const QByteArray &json);
// Queries org.mediashare.Bluetooth1.Probe (cached for 5 s). Empty when usable at >= minApiVersion.
QString btAddonUnavailableReason(int minApiVersion, const QString &missingMessage);
bool btAddonSupportsP2pJoin();

class BtConnectable : public QObject
{
    Q_OBJECT
public:
    explicit BtConnectable(QObject *parent = nullptr);
    ~BtConnectable() override;

    // Empty when the helper is installed and sees an adapter. Cached for a few seconds.
    QString unavailableReason();
    // Hold / release the connectable lease. Safe to call repeatedly.
    void acquire();
    void release();
    bool held() const { return m_held; }

private:
    bool m_held = false;
};

} // namespace QuickShare
} // namespace MediaShare
