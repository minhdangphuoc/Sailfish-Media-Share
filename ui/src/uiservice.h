#ifndef UISERVICE_H
#define UISERVICE_H

#include <QObject>
#include <QStringList>
#include <QVariantList>

// D-Bus object org.mediashare.ui /org/mediashare/ui. The share plugin and
// the command line use it to hand file URLs to the running (or newly
// activated) UI, which then opens the Send-to page. The daemon's notifications
// use openTransfer as their tap action.
class UiService : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.mediashare.ui")

public:
    explicit UiService(QObject *parent = nullptr);
    bool registerOnBus();

public slots:
    void openFiles(const QStringList &files);
    // Nemo.DBus (QML) sends a JS array as "av", so accept that form too.
    void openFiles(const QVariantList &files);
    // Brings the app to the front on its transfers page, scrolled to the given transfer.
    void openTransfer(const QString &id);
    void openTransfers();

signals:
    void filesReceived(const QStringList &files);
    // id is empty when no particular transfer is meant
    void transfersRequested(const QString &transferId);
};

#endif
