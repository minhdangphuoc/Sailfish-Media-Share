import importlib.util
from pathlib import Path
import struct
import unittest

spec = importlib.util.spec_from_file_location('decoder', Path(__file__).parents[1]/'decode-awdl-visit.py')
mod = importlib.util.module_from_spec(spec)
spec.loader.exec_module(mod)


def wrap(kind, body):
    return struct.pack('<4sB7xHH', mod.MAGIC, 1, kind, len(body))+body


def event(kind=1, channel=44, dwell=20, reason=0):
    return struct.pack('<BBBBHBBQ', 1, kind, channel, 1 if channel==6 else 2, dwell, reason, 0, 123456789)


def rx(flags=3):
    return struct.pack('<BBbBBB2xQI', 2, flags, -42, 44, 2, 0, 123456790, 77 if flags&1 else 0)+bytes(range(24))


class DecodeTests(unittest.TestCase):
    def test_every_split_and_mixed_records(self):
        stream = wrap(0xa005,event())+wrap(0xa004,rx())+wrap(0xa005,event(2))+wrap(12,b'firmware')
        for cut in range(len(stream)+1):
            decoder = mod.Decoder()
            decoded = decoder.feed(stream[:cut])+decoder.feed(stream[cut:])
            self.assertTrue(decoder.finish())
            self.assertEqual([x['kind'] for x in decoded], ['channel_event','rx','channel_event'])
            self.assertEqual(decoded[0]['event'], 'arrived')
            self.assertEqual(decoded[1]['source'], '0a:0b:0c:0d:0e:0f')
            self.assertEqual(decoded[1]['rssi_dbm'], -42)
            self.assertEqual(decoded[1]['hardware_timestamp'], 77)
            self.assertEqual(decoded[1]['channel'],44)
            self.assertEqual(decoded[2]['event'],'returned')
            self.assertEqual(decoder.unknown,1)

    def test_bytewise_and_complete_frame_limits(self):
        body=rx()+b'x'*(2048-24)
        decoder=mod.Decoder();decoded=[]
        for b in wrap(0xa004,body):decoded+=decoder.feed(bytes([b]))
        self.assertTrue(decoder.finish());self.assertEqual(decoded[0]['length'],2048)
        with self.assertRaises(ValueError):mod.decode_payload(0xa004,body+b'x')
        with self.assertRaises(ValueError):mod.decode_payload(0xa004,rx()[:-1])

    def test_optional_metadata_and_legacy_frame(self):
        decoded=mod.decode_payload(0xa004,rx(0))
        self.assertIsNone(decoded['hardware_timestamp']);self.assertIsNone(decoded['rssi_dbm'])
        legacy=mod.decode_payload(0xa001,bytes([1,0,128,0])+bytes(24))
        self.assertIsNone(legacy['channel']);self.assertEqual(legacy['metadata_version'],1)
        bad=bytearray(rx(0));bad[16]=1
        with self.assertRaises(ValueError):mod.decode_payload(0xa004,bad)

    def test_event_domains_and_metadata_rejections(self):
        for channel in [6,44,149]:
            for kind in [1,2,3,4]:
                for dwell in [20,250]:
                    self.assertEqual(mod.decode_payload(0xa005,event(kind,channel,dwell))['channel'],channel)
            for reason in [1,2,3,4,5]:
                dec=mod.decode_payload(0xa005,event(5,channel,20,reason))
                self.assertEqual(dec['event'],'disabled')
                self.assertEqual(dec['reason'],reason)
        for pos,value in [(0,2),(1,6),(2,36),(3,1),(6,1),(7,1)]:
            body=bytearray(event());body[pos]=value
            with self.assertRaises(ValueError):mod.decode_payload(0xa005,body)
        for kind in [1,2,3,4]:
            with self.assertRaises(ValueError):mod.decode_payload(0xa005,event(kind,44,20,1))
        for bad_reason in [0,6,255]:
            with self.assertRaises(ValueError):mod.decode_payload(0xa005,event(5,44,20,bad_reason))
        for dwell in [0,19,5001,65535]:
            with self.assertRaises(ValueError):mod.decode_payload(0xa005,event(dwell=dwell))
        for dwell in [251,5000]:
            result=mod.decode_payload(0xa005,event(dwell=dwell))
            self.assertFalse(result['visit_dwell_eligible'])
        self.assertTrue(mod.decode_payload(0xa005,event(dwell=20))['visit_dwell_eligible'])
        for pos,value in [(0,1),(1,4),(4,4),(6,1),(7,1)]:
            body=bytearray(rx());body[pos]=value
            with self.assertRaises(ValueError):mod.decode_payload(0xa004,body)

    def test_corruption_truncation_and_record_version_fail_evidence(self):
        good=wrap(0xa005,event())
        for cut in range(1,len(good)):
            d=mod.Decoder();d.feed(good[:cut]);self.assertFalse(d.finish())
        d=mod.Decoder();self.assertEqual(len(d.feed(b'garbage'+good)),1)
        self.assertFalse(d.finish());self.assertEqual(d.resync_bytes,7)
        bad=bytearray(good);bad[4]=2
        d=mod.Decoder();self.assertEqual(d.feed(bad),[]);self.assertFalse(d.finish())
        for body in [b'',event()[:-1],event()+b'x']:
            d=mod.Decoder();d.feed(wrap(0xa005,body));self.assertFalse(d.finish())


if __name__=='__main__':unittest.main()
