#include "filetransfer.h"

#include <QDir>
#include <QFileInfo>

#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <unistd.h>

namespace MediaShare {

QString sanitizeFileName(const QString &name)
{
    QString s;
    for (QChar c : name) {
        if (c == QLatin1Char('/') || c == QLatin1Char('\\') || c == QLatin1Char(':')
            || c.unicode() < 0x20 || c.unicode() == 0x7f)
            s += QLatin1Char('_');
        else
            s += c;
    }
    int start = 0;
    while (start < s.size() && (s[start] == QLatin1Char('.') || s[start].isSpace()))
        ++start;
    s = s.mid(start).trimmed();

    // Cap at 200 UTF-8 bytes, keeping a short extension.
    if (s.toUtf8().size() > 200) {
        int dot = s.lastIndexOf(QLatin1Char('.'));
        QString ext = (dot > 0 && s.size() - dot <= 16) ? s.mid(dot) : QString();
        QString base = s.left(ext.isEmpty() ? s.size() : dot);
        while (!base.isEmpty() && (base + ext).toUtf8().size() > 200)
            base.chop(1);
        s = base + ext;
    }
    return s.isEmpty() ? QStringLiteral("file") : s;
}

static QString uniqueName(const QString &dir, const QString &name)
{
    auto taken = [&](const QString &n) {
        const QString path = dir + QLatin1Char('/') + n;
        const QString part = path + QStringLiteral(".part");
        return QFileInfo::exists(path) || QFileInfo(path).isSymLink()
            || QFileInfo::exists(part) || QFileInfo(part).isSymLink();
    };
    if (!taken(name))
        return name;
    int dot = name.lastIndexOf(QLatin1Char('.'));
    QString base = dot > 0 ? name.left(dot) : name;
    QString ext = dot > 0 ? name.mid(dot) : QString();
    for (int i = 1;; ++i) {
        QString candidate = QStringLiteral("%1-%2%3").arg(base).arg(i).arg(ext);
        if (!taken(candidate))
            return candidate;
    }
}

FileSink::FileSink(const QString &dir, const QString &name)
    : m_dir(dir), m_name(sanitizeFileName(name)) {}

FileSink::~FileSink() { abort(); }

bool FileSink::open(QString *error)
{
    if (!QDir().mkpath(m_dir)) {
        if (error) *error = QStringLiteral("cannot create %1").arg(m_dir);
        return false;
    }
    m_name = uniqueName(m_dir, m_name);
    m_partPath = m_dir + QLatin1Char('/') + m_name + QStringLiteral(".part");
    const int fd = ::open(m_partPath.toLocal8Bit().constData(), O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW, 0600);
    if (fd < 0) {
        if (error) *error = QString::fromLocal8Bit(std::strerror(errno));
        m_partPath.clear();
        return false;
    }
    if (!m_file.open(fd, QIODevice::WriteOnly, QFileDevice::AutoCloseHandle)) {
        if (error) *error = m_file.errorString();
        ::close(fd);
        QFile::remove(m_partPath);
        m_partPath.clear();
        return false;
    }
    return true;
}

bool FileSink::write(const QByteArray &chunk)
{
    // Callers pass what the socket delivered; split anything larger than the bound.
    for (int off = 0; off < chunk.size(); off += ChunkSize) {
        QByteArray part = chunk.mid(off, ChunkSize);
        if (m_file.write(part) != part.size())
            return false;
        m_hash.addData(part);
        m_written += part.size();
    }
    return true;
}

bool FileSink::finish(const QString &expectedSha256, QString *error)
{
    m_file.close();
    if (!expectedSha256.isEmpty()
        && QString::fromLatin1(m_hash.result().toHex()) != expectedSha256.toLower()) {
        if (error) *error = QStringLiteral("sha256 mismatch");
        abort();
        return false;
    }
    QString name = m_name;
    if (QFile::exists(m_dir + QLatin1Char('/') + name))
        name = uniqueName(m_dir, m_name);
    const QString dest = m_dir + QLatin1Char('/') + name;
    if (!QFile::rename(m_partPath, dest)) {
        if (error) *error = QStringLiteral("cannot rename to %1").arg(dest);
        return false;
    }
    m_finalPath = dest;
    m_partPath.clear();
    return true;
}

void FileSink::abort()
{
    if (m_partPath.isEmpty())
        return;
    m_file.close();
    QFile::remove(m_partPath);
    m_partPath.clear();
}

FileSource::FileSource(const QString &path, QObject *parent)
    : QIODevice(parent), m_file(path) {}

bool FileSource::open(OpenMode mode)
{
    if (!(mode & ReadOnly) || (mode & WriteOnly) || !m_file.open(QIODevice::ReadOnly))
        return false;
    return QIODevice::open(mode);
}

void FileSource::close()
{
    m_file.close();
    QIODevice::close();
}

bool FileSource::seek(qint64 pos)
{
    return m_file.seek(pos) && QIODevice::seek(pos);
}

qint64 FileSource::readData(char *data, qint64 maxlen)
{
    return m_file.read(data, qMin<qint64>(maxlen, ChunkSize));
}

} // namespace MediaShare
