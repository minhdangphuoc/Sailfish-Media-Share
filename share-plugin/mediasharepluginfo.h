#ifndef MEDIASHAREPLUGINFO_H
#define MEDIASHAREPLUGINFO_H

#include <sharingplugininfov2.h>

class MediaSharePluginInfo : public SharingPluginInfoV2
{
    Q_OBJECT
public:
    MediaSharePluginInfo();
    ~MediaSharePluginInfo() override;

    QList<SharingMethodInfo> info() const override;
    void query(const SharingContentHints &contentHints) override;
    void cancelQuery() override;

private:
    QList<SharingMethodInfo> m_infoList;
};

#endif
