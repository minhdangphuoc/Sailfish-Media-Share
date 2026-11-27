#pragma once

#include <QCryptographicHash>
#include <QFile>
#include <QIODevice>
#include <QString>

namespace MediaShare {

constexpr int ChunkSize = 64 * 1024;   // upper bound for any single read or buffered write

// No path separators, no control characters, no leading dot, capped length, never empty.
QString sanitizeFileName(const QString &name);

// Writes incoming data to "<dir>/<name>.part" and renames it on finish().
// The final name gets a numeric suffix if it already exists.
class FileSink
{
public:
    FileSink(const QString &dir, const QString &name);
    ~FileSink();

    bool open(QString *error = nullptr);
    bool write(const QByteArray &chunk);
    // expectedSha256 (lowercase hex) is checked when not empty.
    bool finish(const QString &expectedSha256 = QString(), QString *error = nullptr);
    void abort();                       // closes and deletes the .part file

    qint64 bytesWritten() const { return m_written; }
    QString finalPath() const { return m_finalPath; }   // valid after finish()
    QString partPath() const { return m_partPath; }

private:
    QString m_dir;
    QString m_name;
    QString m_partPath;
    QString m_finalPath;
    QFile m_file;
    QCryptographicHash m_hash{QCryptographicHash::Sha256};
    qint64 m_written = 0;
};

// Read-only QIODevice over a file that hands out at most ChunkSize bytes per read,
// so an HTTP client can stream it.
class FileSource : public QIODevice
{
    Q_OBJECT
public:
    explicit FileSource(const QString &path, QObject *parent = nullptr);

    bool open(OpenMode mode = ReadOnly) override;
    void close() override;
    qint64 size() const override { return m_file.size(); }
    bool seek(qint64 pos) override;
    bool isSequential() const override { return false; }

protected:
    qint64 readData(char *data, qint64 maxlen) override;
    qint64 writeData(const char *, qint64) override { return -1; }

private:
    QFile m_file;
};

} // namespace MediaShare
