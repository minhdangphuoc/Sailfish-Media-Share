#pragma once

#include <QObject>
#include <QSqlDatabase>
#include <QSqlError>
#include <QVariantMap>

namespace MediaShare {

// Finished transfers, in SQLite.
class History : public QObject
{
    Q_OBJECT
public:
    explicit History(const QString &dataDir, QObject *parent = nullptr);
    ~History();

    bool isOpen() const { return m_db.isOpen(); }
    void add(const QString &direction, const QString &peerName, const QString &protocol,
             const QString &summary, qint64 size, const QString &result,
             const QString &errorCode = QString(), qint64 bytesDone = 0, int fileCount = 0,
             const QStringList &paths = QStringList());
    // Newest first. limit <= 0 means all.
    QList<QVariantMap> list(int limit) const;
    void clear();
    void remove(const QString &id);

private:
    QSqlDatabase m_db;
    QString m_conn;
};

} // namespace MediaShare
