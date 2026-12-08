#include "transferprogress.h"

namespace MediaShare {

void ProgressTracker::start(qint64 nowMs, qint64 done)
{
    m_started = true;
    m_startMs = nowMs;
    m_sampleMs = nowMs;
    m_sampleBytes = done;
    m_lastByteMs = nowMs;
    m_lastDone = done;
    m_speed = 0;
    m_haveSpeed = false;
}

void ProgressTracker::update(qint64 nowMs, qint64 done)
{
    if (!isStarted()) {
        start(nowMs, done);
        return;
    }
    if (done != m_lastDone) {
        // A total that was corrected downwards is not progress, but it is not a stall either.
        m_lastDone = done;
        m_lastByteMs = nowMs;
    }
    const qint64 dt = nowMs - m_sampleMs;
    // The first sample comes early so a speed is there after half a second.
    if (dt < (m_haveSpeed ? SampleMs : SampleMs / 2))
        return;
    const double now = double(qMax<qint64>(0, done - m_sampleBytes)) * 1000.0 / double(dt);
    m_speed = m_haveSpeed ? 0.3 * now + 0.7 * m_speed : now;
    m_haveSpeed = true;
    m_sampleMs = nowMs;
    m_sampleBytes = done;
}

bool ProgressTracker::stalled(qint64 nowMs) const
{
    return isStarted() && nowMs - m_lastByteMs >= StalledMs;
}

qint64 ProgressTracker::bytesPerSec(qint64 nowMs) const
{
    return !m_haveSpeed || stalled(nowMs) ? 0 : qint64(m_speed + 0.5);
}

qint64 ProgressTracker::etaSec(qint64 nowMs, qint64 done, qint64 total, bool totalExact) const
{
    if (!isStarted() || !totalExact || total <= 0 || done >= total || stalled(nowMs))
        return -1;
    if (nowMs - m_startMs < EtaMinMs)
        return -1;
    if (done < EtaMinBytes && done * 100 < total * 2)
        return -1;
    const qint64 speed = bytesPerSec(nowMs);
    if (speed <= 0)
        return -1;
    return (total - done + speed - 1) / speed;
}

QString transferErrorCode(bool isSend, const QString &state, const QString &transportCode,
                          const QString &error, bool cancelledByUser)
{
    if (state == QLatin1String("rejected"))
        return isSend ? QStringLiteral("declined-by-peer") : QStringLiteral("declined-by-user");
    if (state == QLatin1String("cancelled"))
        return cancelledByUser ? QStringLiteral("cancelled-by-user")
                               : QStringLiteral("cancelled-by-peer");
    if (state != QLatin1String("failed"))
        return QString();
    if (!transportCode.isEmpty())
        return transportCode;

    // Transports report English text. The order matters: the first match wins.
    struct Rule { const char *text; const char *code; };
    static const Rule rules[] = {
        { "not answered in time", "not-answered" },
        { "did not answer", "no-answer-from-peer" },
        { "no answer", "no-answer-from-peer" },
        { "declined", "declined-by-peer" },
        { "rejected the connection", "declined-by-peer" },
        { "did not accept", "declined-by-peer" },
        { "withdrawn", "cancelled-by-peer" },
        { "not enough space", "no-space" },
        { "no space", "no-space" },
        { "pin required", "pin-required" },
        { "busy", "peer-busy" },
        { "too many requests", "peer-busy" },
        { "sha256", "checksum" },
        { "checksum", "checksum" },
        { "cannot read", "file-unreadable" },
        { "read error", "file-unreadable" },
        { "changed while sending", "file-unreadable" },
        { "write error", "write-failed" },
        { "cannot create file", "write-failed" },
        { "cannot finish file", "write-failed" },
        { "cannot write", "write-failed" },
        { "stopped", "service-stopped" },
        { "not running", "service-stopped" },
        { "not available", "service-stopped" },
        { "connect timed out", "peer-unreachable" },
        { "connection refused", "peer-unreachable" },
        { "host not found", "peer-unreachable" },
        { "unreachable", "peer-unreachable" },
        { "no address", "peer-unreachable" },
        { "timed out", "link-lost" },
        { "stalled", "link-lost" },
        { "network error", "link-lost" },
        { "connection closed", "link-lost" },
        { "disconnected", "link-lost" },
        { "link was lost", "link-lost" },
        { "link lost", "link-lost" },
        { "ended early", "link-lost" },
    };
    const QString text = error.toLower() + QLatin1Char(' ');
    for (const Rule &r : rules)
        if (text.contains(QLatin1String(r.text)))
            return QString::fromLatin1(r.code);
    return QStringLiteral("unknown");
}

} // namespace MediaShare
