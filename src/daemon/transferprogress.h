#pragma once

#include <QString>
#include <QtGlobal>

namespace MediaShare {

// Speed, time remaining and the stalled flag of one running transfer. Pure: the caller
// passes the time, so tests need no clock. Feed it on every progress report and at
// least once a second (the service's tick), so the speed falls to 0 when nothing moves.
class ProgressTracker
{
public:
    static const int SampleMs = 1000;         // one speed sample per second
    static const int StalledMs = 5000;        // no byte for this long = stalled
    static const int EtaMinMs = 3000;         // no time remaining before this much data
    static const qint64 EtaMinBytes = 1024 * 1024;

    // Transferring began (or began again) with `done` bytes already counted.
    void start(qint64 nowMs, qint64 done);
    void update(qint64 nowMs, qint64 done);
    bool isStarted() const { return m_started; }

    bool stalled(qint64 nowMs) const;
    // Smoothed (moving average over the samples, alpha 0.3); 0 when stalled.
    qint64 bytesPerSec(qint64 nowMs) const;
    // Seconds left, or -1 when it must not be shown.
    qint64 etaSec(qint64 nowMs, qint64 done, qint64 total, bool totalExact) const;

private:
    qint64 m_startMs = 0;
    qint64 m_sampleMs = 0;
    qint64 m_sampleBytes = 0;
    qint64 m_lastByteMs = 0;
    qint64 m_lastDone = 0;
    double m_speed = 0;
    bool m_haveSpeed = false;
    bool m_started = false;
};

// The stable reason code of a finished transfer (docs/dbus-api.md, errorCode).
// `state` is the daemon's state word; `transportCode` is what the transport set, if
// anything; `error` is the transport's English text.
QString transferErrorCode(bool isSend, const QString &state, const QString &transportCode,
                          const QString &error, bool cancelledByUser);

} // namespace MediaShare
