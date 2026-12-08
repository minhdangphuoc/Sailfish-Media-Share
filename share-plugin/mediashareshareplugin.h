#ifndef MEDIASHARESHAREPLUGIN_H
#define MEDIASHARESHAREPLUGIN_H

#include <QObject>
#include <sharingplugininterfacev2.h>

class QTranslator;

class Q_DECL_EXPORT MediaShareSharePlugin : public QObject, public SharingPluginInterfaceV2
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID "org.sailfishos.SharingPluginInterfaceV2/1.0")
    Q_INTERFACES(SharingPluginInterfaceV2)
public:
    MediaShareSharePlugin();
    ~MediaShareSharePlugin() override;

    SharingPluginInfoV2 *infoObject() override;
    QString pluginId() const override;

    static QTranslator *catalogue();
};

#endif
