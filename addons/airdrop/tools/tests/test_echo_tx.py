import errno
import importlib.util
import json
from pathlib import Path
import socket
import struct
import threading
import unittest

spec = importlib.util.spec_from_file_location('echo', Path(__file__).resolve().parents[1] / 'awdl-data-echo.py')
echo = importlib.util.module_from_spec(spec)
spec.loader.exec_module(echo)


class FakeSocket:
    def __init__(self, ancillary, flags=0):
        self.messages = [(b'', ancillary, flags, None)]

    def gettimeout(self):
        return 0.1

    def setblocking(self, value):
        assert value is False

    def settimeout(self, value):
        assert value == 0.1

    def recvmsg(self, *args):
        if not self.messages:
            raise BlockingIOError()
        return self.messages.pop(0)


class TxTests(unittest.TestCase):
    def test_unsupported_timestamping_fails_before_ready(self):
        class Unsupported:
            def setsockopt(self, *args):
                raise OSError('unsupported')
        events = []
        with self.assertRaises(OSError):
            echo.serve(Unsupported(), '0123456789abcdef', 1,
                       lambda *args, **kwargs: events.append(args), tx_software=True)
        self.assertEqual(events, [])

    def metadata(self, ident=0, origin=4, ns=123):
        return [(socket.SOL_SOCKET, echo.TX_TIMESTAMPING, struct.pack('=6q', 1, ns, 0, 0, 0, 0)),
                (socket.SOL_IP, 11, struct.pack('=IBBBBII', errno.ENOMSG, origin, 0, 0, 0, 0, ident))]

    def test_metadata_maps_tx_id_to_packet_sequence(self):
        events = []
        echo.drain_tx(FakeSocket(self.metadata()), [(37, 1000000000)], set(), lambda text, **_: events.append(json.loads(text)))
        self.assertEqual(events[0]['seq'], 37)
        self.assertEqual(events[0]['realtime_ns'], 1000000123)

    def test_bad_metadata_is_never_delivery_evidence(self):
        for meta, flags, seen in [(self.metadata(ident=1), 0, set()),
                                  (self.metadata(origin=2), 0, set()),
                                  (self.metadata(ns=1000000000), 0, set()),
                                  (self.metadata(), socket.MSG_CTRUNC, set()),
                                  ([], 0, set()), (self.metadata(), 0, {0})]:
            with self.subTest(meta=meta, flags=flags, seen=seen), self.assertRaises(ValueError):
                echo.drain_tx(FakeSocket(meta, flags), [(3, 1000)], seen, lambda *a, **kw: None)

    def test_actual_unprivileged_loopback_timestamps_and_duplicate_guard(self):
        events, errors, ready = [], [], threading.Event()
        def emit(text, **_):
            events.append(json.loads(text))
            if events[-1]['event'] == 'ready':
                ready.set()
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as server, socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as client:
            server.bind(('127.0.0.1', 0))
            client.settimeout(2)
            def run():
                try:
                    echo.serve(server, '0123456789abcdef', 1, emit, tx_software=True)
                except Exception as error:
                    errors.append(error)
            thread = threading.Thread(target=run)
            thread.start()
            self.assertTrue(ready.wait(2), errors)
            for index, seq in enumerate([7, 7, 2, 9]):
                packet = echo.packet('0123456789abcdef', seq)
                client.sendto(packet, server.getsockname())
                if index != 1:
                    self.assertEqual(client.recv(513), packet)
            thread.join(3)
            self.assertFalse(thread.is_alive())
            self.assertEqual(errors, [])
        stamps = [e for e in events if e['event'] == 'tx_software']
        self.assertEqual([(e['seq'], e['tx_id']) for e in stamps], [(7, 0), (2, 1), (9, 2)])
        self.assertEqual(events[-1]['tx_timestamped'], 3)
        self.assertEqual(events[-1]['tx_timestamp_missing'], 0)
        self.assertEqual(events[-1]['duplicate_requests'], 1)


if __name__ == '__main__':
    unittest.main()
