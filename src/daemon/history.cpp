#include "history.h"

#include <QDateTime>
#include <QDir>
#include <QSqlQuery>
#include <QUuid>

namespace MediaShare {

History::History(const QString &dataDir, QObject *parent)
    : QObject(parent), m_conn(QUuid::createUuid().toString())
{
    QDir().mkpath(dataDir);
    m_db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), m_conn);
    m_db.setDatabaseName(dataDir + QStringLiteral("/history.sqlite"));
    if (!m_db.open()) {
        fprintf(stderr, "history: cannot open database: %s\n", qPrintable(m_db.lastError().text()));
        return;
    }
    QSqlQuery q(m_db);
    q.exec(QStringLiteral("CREATE TABLE IF NOT EXISTS history ("
                          "id INTEGER PRIMARY KEY AUTOINCREMENT, direction TEXT, peerName TEXT,"
                          "protocol TEXT, summary TEXT, size INTEGER, time INTEGER, result TEXT)"));
    // Columns added later; on a database that has them the statement just fails.
    q.exec(QStringLiteral("ALTER TABLE history ADD COLUMN errorCode TEXT"));
    q.exec(QStringLiteral("ALTER TABLE history ADD COLUMN bytesDone INTEGER"));
    q.exec(QStringLiteral("ALTER TABLE history ADD COLUMN fileCount INTEGER"));
    q.exec(QStringLiteral("ALTER TABLE history ADD COLUMN paths TEXT"));   // one path per line
}

History::~History()
{
    m_db.close();
    m_db = QSqlDatabase();
    QSqlDatabase::removeDatabase(m_conn);
}

void History::add(const QString &direction, const QString &peerName, const QString &protocol,
                  const QString &summary, qint64 size, const QString &result,
                  const QString &errorCode, qint64 bytesDone, int fileCount, const QStringList &paths)
{
    if (!m_db.isOpen())
        return;
    QSqlQuery q(m_db);
    q.prepare(QStringLiteral("INSERT INTO history (direction, peerName, protocol, summary, size, time, result,"
                             " errorCode, bytesDone, fileCount, paths) VALUES (?,?,?,?,?,?,?,?,?,?,?)"));
    q.addBindValue(direction);
    q.addBindValue(peerName);
    q.addBindValue(protocol);
    q.addBindValue(summary);
    q.addBindValue(size);
    q.addBindValue(QDateTime::currentMSecsSinceEpoch());
    q.addBindValue(result);
    q.addBindValue(errorCode);
    q.addBindValue(bytesDone);
    q.addBindValue(fileCount);
    q.addBindValue(paths.join(QLatin1Char('\n')));
    q.exec();
}

QList<QVariantMap> History::list(int limit) const
{
    QList<QVariantMap> out;
    if (!m_db.isOpen())
        return out;
    QSqlQuery q(m_db);
    q.prepare(QStringLiteral("SELECT id, direction, peerName, protocol, summary, size, time, result,"
                             " errorCode, bytesDone, fileCount, paths FROM history ORDER BY id DESC LIMIT ?"));
    q.addBindValue(limit > 0 ? limit : -1);
    q.exec();
    while (q.next()) {
        QVariantMap m;
        m["id"] = q.value(0).toString();
        m["direction"] = q.value(1).toString();
        m["peerName"] = q.value(2).toString();
        m["protocol"] = q.value(3).toString();
        m["summary"] = q.value(4).toString();
        m["size"] = q.value(5).toLongLong();
        m["time"] = q.value(6).toLongLong();
        m["result"] = q.value(7).toString();
        // Null in rows written before these columns existed.
        m["errorCode"] = q.value(8).toString();
        m["bytesDone"] = q.value(9).toLongLong();
        m["fileCount"] = q.value(10).toInt();
        m["paths"] = q.value(11).toString().split(QLatin1Char('\n'), QString::SkipEmptyParts);
        out << m;
    }
    return out;
}

void History::clear()
{
    if (m_db.isOpen())
        QSqlQuery(m_db).exec(QStringLiteral("DELETE FROM history"));
}

void History::remove(const QString &id)
{
    if (!m_db.isOpen())
        return;
    QSqlQuery q(m_db);
    q.prepare(QStringLiteral("DELETE FROM history WHERE id = ?"));
    q.addBindValue(id.toLongLong());
    q.exec();
}

} // namespace MediaShare
