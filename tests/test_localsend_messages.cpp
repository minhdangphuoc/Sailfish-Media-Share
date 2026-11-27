#include "messages.h"
#include "httpserver.h"

#include <QJsonObject>
#include <QTcpSocket>
#include <QtTest>

using namespace MediaShare::LocalSend;

class TestLocalSendMessages : public QObject
{
    Q_OBJECT

private slots:
    void devicePortMustBeValid();
    void duplicateTransferEncodingRejected();
};

void TestLocalSendMessages::devicePortMustBeValid()
{
    QJsonObject object;
    object[QStringLiteral("alias")] = QStringLiteral("phone");
    object[QStringLiteral("fingerprint")] = QStringLiteral("abc");
    DeviceInfo info;

    QVERIFY(DeviceInfo::fromJson(object, &info));
    QCOMPARE(info.port, DefaultPort);
    for (double invalid : { -1.0, 0.0, 1.5, 65536.0, 1e20 }) {
        object[QStringLiteral("port")] = invalid;
        QVERIFY(!DeviceInfo::fromJson(object, &info));
    }
    object[QStringLiteral("port")] = 65535;
    QVERIFY(DeviceInfo::fromJson(object, &info));
    QCOMPARE(info.port, quint16(65535));
    QVERIFY(!DeviceInfo::fromJson(object, nullptr));
}

void TestLocalSendMessages::duplicateTransferEncodingRejected()
{
    bool handled = false;
    HttpServer server(HttpOptions{}, [&handled](HttpConnection *conn, const HttpRequest &) {
        handled = true;
        conn->respond(200, QByteArrayLiteral("text/plain"), QByteArrayLiteral("ok"));
    });
    QVERIFY(server.listen(QHostAddress::LocalHost, 0));

    QTcpSocket client;
    client.connectToHost(QHostAddress::LocalHost, server.serverPort());
    QVERIFY(client.waitForConnected(2000));
    client.write("POST /api/localsend/v2/upload HTTP/1.1\r\n"
                 "Host: localhost\r\n"
                 "Transfer-Encoding: gzip\r\n"
                 "Transfer-Encoding: chunked\r\n\r\n0\r\n\r\n");
    client.flush();
    QTRY_VERIFY_WITH_TIMEOUT(client.bytesAvailable() > 0, 2000);
    const QByteArray resp = client.readAll();
    QVERIFY(resp.startsWith("HTTP/1.1 400 "));
    QVERIFY(!handled);
}

QTEST_MAIN(TestLocalSendMessages)
#include "test_localsend_messages.moc"
