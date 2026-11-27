#pragma once

// Minimal Protocol Buffers writer and reader (proto2 wire format), just enough for the
// Quick Share messages in messages.cpp. Not a general library: no groups, no packed
// repeated fields, no unknown-field preservation.

#include <QByteArray>
#include <QString>

namespace MediaShare {
namespace QuickShare {

class PbWriter
{
public:
    void varint(int field, quint64 v) { tag(field, 0); rawVarint(v); }
    void int32(int field, qint32 v) { varint(field, quint64(qint64(v))); }   // negative -> 10 bytes
    void int64(int field, qint64 v) { varint(field, quint64(v)); }
    void boolean(int field, bool v) { varint(field, v ? 1 : 0); }
    void bytes(int field, const QByteArray &b) { tag(field, 2); rawVarint(quint64(b.size())); m_buf += b; }
    void string(int field, const QString &s) { bytes(field, s.toUtf8()); }
    void message(int field, const PbWriter &w) { bytes(field, w.m_buf); }
    const QByteArray &data() const { return m_buf; }

private:
    void tag(int field, int wireType) { rawVarint((quint64(field) << 3) | quint64(wireType)); }
    void rawVarint(quint64 v)
    {
        while (v >= 0x80) {
            m_buf.append(char((v & 0x7f) | 0x80));
            v >>= 7;
        }
        m_buf.append(char(v));
    }
    QByteArray m_buf;
};

// Iterates over the fields of one message. next() returns false at the end or on malformed
// input; check ok() afterwards to tell them apart. Wire types 0, 1, 2 and 5 are accepted.
class PbReader
{
public:
    explicit PbReader(const QByteArray &data) : m_d(data) {}

    bool next()
    {
        if (!m_ok || m_pos >= m_d.size())
            return false;
        quint64 key;
        if (!readVarint(&key)) return fail();
        m_field = int(key >> 3);
        m_wire = int(key & 7);
        if (m_field <= 0) return fail();
        m_varint = 0;
        m_bytes.clear();
        switch (m_wire) {
        case 0:
            if (!readVarint(&m_varint)) return fail();
            break;
        case 1:
            if (!skipFixed(8)) return fail();
            break;
        case 5:
            if (!skipFixed(4)) return fail();
            break;
        case 2: {
            quint64 len;
            if (!readVarint(&len) || len > quint64(m_d.size() - m_pos)) return fail();
            m_bytes = m_d.mid(m_pos, int(len));
            m_pos += int(len);
            break;
        }
        default:
            return fail();
        }
        return true;
    }

    bool ok() const { return m_ok; }
    int field() const { return m_field; }
    int wireType() const { return m_wire; }
    quint64 varint() const { return m_varint; }
    qint32 int32() const { return qint32(qint64(m_varint)); }
    qint64 int64() const { return qint64(m_varint); }
    bool boolean() const { return m_varint != 0; }
    const QByteArray &bytes() const { return m_bytes; }
    QString string() const { return QString::fromUtf8(m_bytes); }
    bool isBytes() const { return m_wire == 2; }
    bool isVarint() const { return m_wire == 0; }

private:
    bool fail() { m_ok = false; return false; }
    bool skipFixed(int n)
    {
        if (m_d.size() - m_pos < n) return false;
        m_pos += n;
        return true;
    }
    bool readVarint(quint64 *out)
    {
        quint64 v = 0;
        for (int shift = 0; shift < 70; shift += 7) {
            if (m_pos >= m_d.size()) return false;
            const quint8 b = quint8(m_d.at(m_pos++));
            v |= quint64(b & 0x7f) << shift;
            if (!(b & 0x80)) {
                *out = v;
                return true;
            }
        }
        return false;
    }

    QByteArray m_d;
    int m_pos = 0;
    bool m_ok = true;
    int m_field = 0;
    int m_wire = 0;
    quint64 m_varint = 0;
    QByteArray m_bytes;
};

} // namespace QuickShare
} // namespace MediaShare
