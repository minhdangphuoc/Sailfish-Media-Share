#include <QCoreApplication>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QSslError>
#include <cstdio>
int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    QNetworkAccessManager nam;
    QByteArray body = argc > 2 ? QByteArray(argv[2]) : QByteArray("{\"alias\":\"x\",\"version\":\"2.1\",\"deviceModel\":\"m\",\"deviceType\":\"mobile\",\"fingerprint\":\"abcdef\",\"port\":53317,\"protocol\":\"https\",\"download\":false}");
    QNetworkRequest req(QUrl(QString::fromLatin1(argc > 1 ? argv[1] : "https://127.0.0.1:53317/api/localsend/v2/register")));
    req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    QNetworkReply *r = nam.post(req, body);
    QObject::connect(r, &QNetworkReply::sslErrors, r, [r](const QList<QSslError> &) { r->ignoreSslErrors(); });
    QObject::connect(r, &QNetworkReply::finished, &app, [&] {
        printf("finished err=%d status=%d body=%s\n", int(r->error()), r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt(), r->readAll().constData());
        app.quit();
    });
    return app.exec();
}
