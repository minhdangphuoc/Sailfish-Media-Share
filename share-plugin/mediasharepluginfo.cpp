#include "mediasharepluginfo.h"
#include "mediashareshareplugin.h"

#include <QTranslator>

MediaSharePluginInfo::MediaSharePluginInfo()
{
}

MediaSharePluginInfo::~MediaSharePluginInfo()
{
}

QList<SharingMethodInfo> MediaSharePluginInfo::info() const
{
    return m_infoList;
}

void MediaSharePluginInfo::cancelQuery()
{
}

void MediaSharePluginInfo::query(const SharingContentHints &contentHints)
{
    Q_UNUSED(contentHints)
    m_infoList.clear();

    SharingMethodInfo info;

    // Same id as the launcher name (ui/src/main.cpp). Asked from the catalogue directly: it may
    // not be installed in the application yet, and without a catalogue qtTrId() would give the id.
    QTranslator *catalogue = MediaShareSharePlugin::catalogue();
    const QString name = catalogue ? catalogue->translate(nullptr, "media_share-ap-name") : QString();
    info.setDisplayName(name.isEmpty() ? QStringLiteral("Media Share") : name);
    info.setMethodId(QStringLiteral("MediaShare-Share-Method"));
    info.setMethodIcon(QStringLiteral("image://theme/icon-m-share"));
    info.setShareUIPath(QStringLiteral("/usr/share/nemo-transferengine/plugins/sharing/MediaShareShare.qml"));
    info.setCapabilities(QStringList() << QStringLiteral("image/*")
                                       << QStringLiteral("video/*")
                                       << QStringLiteral("audio/*")
                                       << QStringLiteral("application/*")
                                       << QStringLiteral("text/*")
                                       << QStringLiteral("inode/directory"));
    info.setSupportsMultipleFiles(true);
    m_infoList << info;

    emit infoReady();
}
