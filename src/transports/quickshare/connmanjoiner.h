#pragma once

// NetworkJoiner on Sailfish OS: joins a Wi-Fi network (the peer's Wi-Fi Direct group or hotspot)
// and goes back to the previous network on leave(). connman refuses that to unprivileged callers
// (PermissionDenied), so the join is done by the privileged Media Share Bluetooth add-on
// (mediashare-btd, JoinWifi / LeaveWifi, API version 2).

#include "upgrade.h"

#include <QString>

namespace MediaShare {
namespace QuickShare {

class ConnmanJoiner : public NetworkJoiner
{
    Q_OBJECT
public:
    explicit ConnmanJoiner(QObject *parent = nullptr);
    ~ConnmanJoiner() override;

    QString unavailableReason() const override;
    bool canCoexistWithLan() const override;
    bool busy() const override { return m_busy; }
    void join(const QString &ssid, const QString &password, int frequencyMHz) override;
    void leave() override;

private:
    uint m_gen = 0;           // ignores the reply of a call that leave() has superseded
    bool m_busy = false;
};

} // namespace QuickShare
} // namespace MediaShare
