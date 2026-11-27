#include "receiveserverfactory.h"

#include "receiveserver.h"
#include "settings.h"

namespace MediaShare {

LocalSend::ReceiveServer *createLocalSendReceiveServer(Settings *settings, QObject *parent)
{
    auto *server = new LocalSend::ReceiveServer(parent);
    LocalSend::ReceiveServer::Config cfg = server->config();
    cfg.dataDir = settings->dataDir();
    cfg.saveDir = settings->saveDir();
    cfg.pin = settings->pin();
    server->setConfig(cfg);
    // Follow settings changes live: the next incoming transfer uses the new values.
    QObject::connect(settings, &Settings::changed, server, [server, settings](const QString &key) {
        if (key == QLatin1String("saveDir"))
            server->setSaveDir(settings->saveDir());
        else if (key == QLatin1String("pin"))
            server->setPin(settings->pin());
    });
    return server;
}

} // namespace MediaShare
