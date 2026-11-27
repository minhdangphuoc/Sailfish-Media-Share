"""Offline regression test for the optional host RX record decoder."""
import pathlib
import struct
import subprocess
import sys
import tempfile


def record(kind, payload):
    return struct.pack('<IBBHIHH', 0x44D9C99A, 1, 0, 0, 0, kind, len(payload)) + payload


with tempfile.TemporaryDirectory() as tmp:
    root = pathlib.Path(tmp)
    frame = bytes([0xd0]) + bytes(i % 256 for i in range(1123))
    good = record(0xa001, bytes([1, 0, 128, 0]) + frame)
    bad = record(0xa001, bytes([2, 0, 128, 0]) + frame)
    short = record(0xa001, bytes([1, 0, 128, 0]) + bytes(23))
    status = record(0xa002, struct.pack('<6I', 1, 2, 3, 4, 5, 6))
    raw = root / 'capture.raw'
    pcap = root / 'capture.pcap'
    early = record(0xa003, struct.pack('<7I', 11, 12, 13, 14, 15, 16, 17))
    raw.write_bytes(good + bad + short + status + early)
    result = subprocess.run([sys.argv[1], '-R', str(raw), '-w', str(pcap), '-q'],
                            check=True, capture_output=True, text=True)
    data = pcap.read_bytes()
    _, _, caplen, length = struct.unpack_from('<4I', data, 24)
    rtlen = struct.unpack_from('<H', data, 42)[0]
    assert caplen == length == len(frame) + rtlen
    assert data[40 + rtlen:] == frame
    assert 'host_frames=1' in result.stderr
    assert 'raw_data=3' in result.stderr
    assert 'exported=5 dropped=6' in result.stderr
    assert 'early_mgmt=11 null=12 length=13 icv=14 vendor127=15 apple_awdl=16 awdl_bssid=17' in result.stderr
print('host RX decoder: complete payload preserved, invalid records rejected, counters decoded')
