import importlib.util
import unittest
from pathlib import Path

spec = importlib.util.spec_from_file_location('probe_decode', Path(__file__).resolve().parents[1] / 'decode-awdl-probe-trace.py')
m = importlib.util.module_from_spec(spec)
spec.loader.exec_module(m)
BEGIN = '[1.0] [ T1] AWDL probe begin v=1 epoch=1 cap=256'
PACKET = ('[1.1] AWDL probe v=1 epoch=1 n=1 stage=0 seq=17 ipid=1234 '
          'fmt=1 data=1 reorder=0 wlan=6 sta=0 dv=1 dw2=0x60000000 tag=0123456789abcdef')
END = '[1.2] AWDL probe end v=1 epoch=1 ingress=1 sanity=0 host=0 null=0 logged=1'


class ProbeTraceDecode(unittest.TestCase):
    def test_complete_and_zero_event_sessions(self):
        result = m.decode([BEGIN, PACKET, END])
        self.assertTrue(result[0]['complete'])
        self.assertEqual(result[0]['sequences_by_tag']['0123456789abcdef']['decoded_ingress'], [17])
        self.assertEqual(result[0]['records'][0]['test_tag'], '0123456789abcdef')
        empty = END.replace('ingress=1', 'ingress=0').replace('logged=1', 'logged=0')
        self.assertTrue(m.decode([BEGIN, empty])[0]['complete'])

    def test_missing_duplicated_and_corrupt_records_are_not_negative_evidence(self):
        cases = [[], [PACKET, END], [BEGIN, PACKET], [BEGIN, END],
                 [BEGIN, PACKET, PACKET, END], [BEGIN, BEGIN, END],
                 [BEGIN, PACKET.replace('epoch=1', 'epoch=2'), END],
                 [BEGIN, PACKET.replace('seq=17', 'seq=600'), END],
                 [BEGIN, PACKET.replace('dv=1', 'dv=0'), END],
                 [BEGIN, PACKET.replace('stage=0', 'stage=4'), END],
                 [BEGIN, PACKET, END.replace('ingress=1', 'ingress=0')],
                 [BEGIN.replace('v=1', 'v=2'), END]]
        for lines in cases:
            with self.subTest(lines=lines), self.assertRaises(ValueError):
                m.decode(lines)

    def test_cap_is_reported_as_incomplete(self):
        records = [PACKET.replace('n=1 ', f'n={n} ') for n in range(1, 257)]
        end = END.replace('ingress=1', 'ingress=300').replace('logged=1', 'logged=256')
        self.assertFalse(m.decode([BEGIN, *records, end])[0]['complete'])

    def test_missing_descriptor_is_unknown(self):
        packet = PACKET.replace('dv=1', 'dv=0').replace('0x60000000', '0x00000000')
        self.assertIsNone(m.decode([BEGIN, packet, END])[0]['records'][0]['descriptor_dw2'])

    def test_different_test_nonces_stay_separate(self):
        second = PACKET.replace('n=1 ', 'n=2 ').replace('seq=17 ', 'seq=18 ').replace(
            'tag=0123456789abcdef', 'tag=fedcba9876543210')
        end = END.replace('ingress=1', 'ingress=2').replace('logged=1', 'logged=2')
        result = m.decode([BEGIN, PACKET, second, end])[0]['sequences_by_tag']
        self.assertEqual(result['0123456789abcdef']['decoded_ingress'], [17])
        self.assertEqual(result['fedcba9876543210']['decoded_ingress'], [18])


if __name__ == '__main__':
    unittest.main()
