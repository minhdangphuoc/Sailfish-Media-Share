#pragma once

#include "service.h"

#include <QDBusAbstractAdaptor>
#include <QDBusVariant>

class QDBusServiceWatcher;

namespace MediaShare {

// org.mediashare.MediaShare1, exactly as in docs/dbus-api.md. Every public slot and signal
// here is exported on the bus; keep helpers private.
// The call context (caller, error replies) comes from the Service, see service.h.
class Adaptor : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.mediashare.MediaShare1")
public:
    explicit Adaptor(Service *service);

public slots:
    QList<QVariantMap> GetPeers();
    QString Send(const QString &peerId, const QStringList &files, const QString &transportId);
    QString SendText(const QString &peerId, const QString &text);
    void Accept(const QString &transferId);
    void Reject(const QString &transferId);
    void Cancel(const QString &transferId);
    QString Retry(const QString &transferId);
    void SetUiActive(bool active);
    QList<QVariantMap> GetTransfers();
    QList<QVariantMap> GetHistory(int limit);
    void ClearHistory();
    void RemoveHistory(const QString &id);
    QList<QVariantMap> GetProtocols();
    void SetProtocolEnabled(const QString &id, bool enabled);
    void RefreshPeers();
    void AddPeerByAddress(const QString &address);
    QVariantMap RunSelfTest(const QString &protocolId);
    QVariantMap GetSettings();
    void SetSetting(const QString &key, const QDBusVariant &value);

signals:
    void PeerAdded(const QVariantMap &peer);
    void PeerChanged(const QVariantMap &peer);
    void PeerRemoved(const QString &id);
    void IncomingRequest(const QVariantMap &transfer);
    void TransferChanged(const QVariantMap &transfer);
    void ProtocolChanged(const QVariantMap &protocol);
    void SettingChanged(const QString &key, const QDBusVariant &value);

private:
    void touchClient();   // marks the caller as a connected UI client
    QString watchCaller();  // the caller's bus name, watched until it leaves; empty off the bus
    void fail(const char *name, const QString &msg);

    Service *m_s;
    QDBusServiceWatcher *m_watcher;
};

} // namespace MediaShare
