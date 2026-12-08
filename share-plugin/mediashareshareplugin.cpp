#include "mediashareshareplugin.h"
#include "mediasharelink.h"
#include "mediasharepluginfo.h"

#include <QCoreApplication>
#include <QLocale>
#include <QTimer>
#include <QTranslator>
#include <QtQml>

// The app's id-based catalogue (media-share*.qm), installed in /usr/share/translations as well.
// Loaded once for the process that shows the share sheet; null when no catalogue was found.
QTranslator *MediaShareSharePlugin::catalogue()
{
    static QTranslator *translator = nullptr;
    static bool tried = false;
    if (!tried) {
        tried = true;
        const QString dir = QStringLiteral("/usr/share/translations");
        QTranslator *t = new QTranslator;
        if (t->load(QLocale(), QStringLiteral("media-share"), QStringLiteral("-"), dir, QStringLiteral(".qm"))
                || t->load(QStringLiteral("media-share"), dir)) {
            translator = t;
        } else {
            delete t;
        }
    }
    return translator;
}

MediaShareSharePlugin::MediaShareSharePlugin()
{
    // The sharing plugins are loaded by the process that shows the share sheet (SharingPluginLoader
    // in libnemotransferengine), so the sheet's QML (ui/share/MediaShareShare.qml) can import
    // this type and its qsTrId() calls find the catalogue installed below.
    qmlRegisterType<MediaShareLink>("org.mediashare.share", 1, 0, "DaemonLink");

    if (QTranslator *translator = catalogue()) {
        translator->moveToThread(QCoreApplication::instance()->thread());
        // Installed from the application's thread, whichever thread loads the plugin.
        QTimer::singleShot(0, QCoreApplication::instance(), [translator]() {
            QCoreApplication::installTranslator(translator);
        });
    }
}

MediaShareSharePlugin::~MediaShareSharePlugin()
{
}

SharingPluginInfoV2 *MediaShareSharePlugin::infoObject()
{
    return new MediaSharePluginInfo;
}

QString MediaShareSharePlugin::pluginId() const
{
    return QStringLiteral("MediaShare-Share-Method");
}
