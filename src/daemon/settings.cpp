#include "settings.h"

#include <QDateTime>
#include <QHostInfo>
#include <QStandardPaths>

namespace MediaShare {

static const QStringList Keys = { "deviceName", "receiveMode", "saveDir", "sortPictures",
                                  "pin", "firstRunDone" };
static const QStringList BoolKeys = { "sortPictures", "firstRunDone" };
static const QStringList Modes = { "off", "app" };

QString Settings::defaultDataDir()
{
    const QByteArray env = qgetenv("MEDIASHARE_DATA_DIR");
    if (!env.isEmpty())
        return QString::fromLocal8Bit(env);
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)
           + QStringLiteral("/org.mediashare/media-share");
}

Settings::Settings(const QString &dataDir, QObject *parent)
    : QObject(parent), m_dir(dataDir),
      m_ini((QDir().mkpath(dataDir), dataDir + QStringLiteral("/config.ini")), QSettings::IniFormat)
{
}

QVariant Settings::defaultFor(const QString &key) const
{
    if (key == "deviceName") {
        const QString h = QHostInfo::localHostName();
        return h.isEmpty() ? QStringLiteral("Sailfish") : h;
    }
    if (key == "receiveMode") return QStringLiteral("app");
    if (key == "saveDir")
        return QDir::homePath() + QStringLiteral("/Downloads/MediaShare");
    if (BoolKeys.contains(key)) return false;
    return QString();   // pin: none
}

QVariant Settings::value(const QString &key) const
{
    QVariant v = m_ini.value(QStringLiteral("settings/") + key, defaultFor(key));
    if (key == QLatin1String("receiveMode") && !Modes.contains(v.toString()))
        return QStringLiteral("app");
    return v;
}

QVariantMap Settings::all() const
{
    QVariantMap m;
    for (const QString &k : Keys)
        m.insert(k, value(k));
    // QSettings returns bools as strings from an INI file.
    for (const QString &k : BoolKeys)
        m[k] = value(k).toBool();
    return m;
}

bool Settings::set(const QString &key, const QVariant &v)
{
    if (!Keys.contains(key))
        return false;
    QVariant nv = v;
    if (key == "receiveMode") {
        if (!Modes.contains(v.toString()))
            return false;
        nv = v.toString();
    } else if (BoolKeys.contains(key)) {
        if (v.type() != QVariant::Bool)
            return false;
    } else {
        if (v.type() != QVariant::String)
            return false;
        nv = v.toString().trimmed();
        if (key == "deviceName" && nv.toString().isEmpty())
            nv = defaultFor(key);
        if (key == "saveDir") {
            const QString dir = QDir::cleanPath(nv.toString());
            const QString home = QDir::cleanPath(QDir::homePath());
            if (!QDir::isAbsolutePath(dir)
                || (dir != home && !dir.startsWith(home + QLatin1Char('/'))))
                return false;
            nv = dir;
        }
        if (key == "pin" && nv.toString().size() > 32)
            return false;
    }
    const QVariant old = value(key);
    const bool isBool = BoolKeys.contains(key);
    if (isBool ? old.toBool() == nv.toBool() : old == nv)
        return true;
    m_ini.setValue(QStringLiteral("settings/") + key, nv);
    m_ini.sync();
    emit changed(key, isBool ? QVariant(nv.toBool()) : nv);
    return true;
}

bool Settings::protocolEnabled(const QString &id) const
{
    return m_ini.value(QStringLiteral("protocols/") + id, id != QLatin1String("airdrop")).toBool();
}

void Settings::setProtocolEnabled(const QString &id, bool enabled)
{
    m_ini.setValue(QStringLiteral("protocols/") + id, enabled);
    m_ini.sync();
}

} // namespace MediaShare
