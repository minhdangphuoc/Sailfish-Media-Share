#pragma once

#include <QDir>
#include <QObject>
#include <QSettings>
#include <QVariantMap>

namespace MediaShare {

// Daemon configuration, kept in one INI file in the data dir.
// Keys: deviceName, receiveMode, saveDir, sortPictures, pin, firstRunDone (set by the UI
// when the user closed its first-use explanation).
class Settings : public QObject
{
    Q_OBJECT
public:
    explicit Settings(const QString &dataDir, QObject *parent = nullptr);

    static QString defaultDataDir();   // honours $MEDIASHARE_DATA_DIR

    QString dataDir() const { return m_dir; }
    QString deviceName() const { return value("deviceName").toString(); }
    QString receiveMode() const { return value("receiveMode").toString(); }
    QString saveDir() const { return value("saveDir").toString(); }
    bool sortPictures() const { return value("sortPictures").toBool(); }
    QString pin() const { return value("pin").toString(); }

    QVariantMap all() const;
    QVariant value(const QString &key) const;
    // False for an unknown key or an invalid value. Emits changed() when the value changed.
    bool set(const QString &key, const QVariant &value);

    bool protocolEnabled(const QString &id) const;
    void setProtocolEnabled(const QString &id, bool enabled);


signals:
    void changed(const QString &key, const QVariant &value);

private:
    QVariant defaultFor(const QString &key) const;

    QString m_dir;
    mutable QSettings m_ini;
};

} // namespace MediaShare
