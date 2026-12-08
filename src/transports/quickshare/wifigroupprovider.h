#pragma once

// UpgradeProvider on Sailfish OS: the privileged Media Share Bluetooth add-on (mediashare-btd,
// OfferWifi / ReleaseWifiOffer, API version 3) opens a Wi-Fi Direct style access point on its own
// interface; this class listens on the group address and hands the peer's connection to Connection.

#include "upgrade.h"

#include <QString>
#include <QTcpServer>

namespace MediaShare {
namespace QuickShare {

class WifiGroupProvider : public UpgradeProvider
{
    Q_OBJECT
public:
    explicit WifiGroupProvider(QObject *parent = nullptr);
    ~WifiGroupProvider() override;

    QString unavailableReason() const override;
    bool offer(QString *err) override;
    void stop() override;

    // The WIFI_DIRECT path offered to the peer. Public for the tests.
    static UpgradePath pathFor(const QString &ssid, const QString &passphrase, int frequencyMHz,
                               const QString &address, quint16 port);

private:
    QTcpServer m_server;
    uint m_gen = 0;           // ignores the reply of a call that stop() has superseded
    bool m_busy = false;      // the add-on holds our offer lease
};

} // namespace QuickShare
} // namespace MediaShare
