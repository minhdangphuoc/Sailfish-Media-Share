"""Bounds/accounting checks for observation-only ICS records."""
import importlib.util,struct,unittest
from pathlib import Path
p=Path(__file__).resolve().parents[1]/'decode-awdl-visit.py'
spec=importlib.util.spec_from_file_location('decode',p);decoder=importlib.util.module_from_spec(spec);spec.loader.exec_module(decoder)
class DiagnosticDecoderTests(unittest.TestCase):
 def summary(self,end=True):
  b=bytearray(336);b[0]=1;b[1]=end;struct.pack_into('<IQ',b,4,7,100 if end else 1)
  if end:
   struct.pack_into('<6I',b,16,100,32,32,0,68,0)
   struct.pack_into('<I',b,40+32*4,100);struct.pack_into('<7I',b,296,100,0,100,100,0,0,0)
  return b
 def sample(self):
  b=bytearray(64);b[0]=1;b[2]=3;b[3]=32;struct.pack_into('<IQIIHHHH',b,4,7,50,1,0x60000000,0x80,0,24,128);b[35]=255;b[40]=36;b[41]=2;return b
 def test_complete_valid_and_short_records(self):
  for kind,body in [(0xa006,self.sample()),(0xa007,self.summary())]:
   self.assertIsNotNone(decoder.decode_payload(kind,body))
   for n in range(len(body)):
    with self.assertRaises(ValueError):decoder.decode_payload(kind,body[:n])
   with self.assertRaises(ValueError):decoder.decode_payload(kind,body+b'\0')
 def test_invalid_versions_reserved_fields_and_sample_budget(self):
  for pos,val in [(0,2),(1,1),(2,128),(3,255),(4,0),(16,0),(16,33),(36,2),(37,2),(38,2),(39,8),(42,1),(63,1)]:
   b=self.sample();b[pos]=val
   with self.assertRaises(ValueError,msg=(pos,val)):decoder.decode_payload(0xa006,b)
 def test_summary_accounting_and_missing_session_evidence(self):
  b=self.summary();result=decoder.decode_payload(0xa007,b);self.assertEqual(result['total'],100)
  self.assertEqual(result['flag_counts']['ndata'],100)
  self.assertEqual(decoder.decode_payload(0xa007,self.summary(False))['phase'],'begin')
  for offset,value in [(4,0),(20,33),(24,31),(28,1),(32,67),(36,101),(40,101),(296,99),(300,101)]:
   changed=bytearray(b);struct.pack_into('<I',changed,offset,value)
   with self.assertRaises(ValueError,msg=(offset,value)):decoder.decode_payload(0xa007,changed)
  changed=self.summary(False);changed[16]=1
  with self.assertRaises(ValueError):decoder.decode_payload(0xa007,changed)
 def test_summary_reserved_and_lengths(self):
  for offset in [2,3,324,335]:
   b=self.summary();b[offset]=1
   with self.assertRaises(ValueError):decoder.decode_payload(0xa007,b)
 def test_complete_session_requires_begin_end_and_all_written_samples(self):
  begin=decoder.decode_payload(0xa007,self.summary(False))
  end=decoder.decode_payload(0xa007,self.summary())
  samples=[]
  for i in range(1,33):
   b=self.sample();struct.pack_into('<I',b,16,i);samples.append(decoder.decode_payload(0xa006,b))
  records=[begin,*samples,end]
  self.assertEqual(decoder.validate_rx_diagnostic_session(records)['total'],100)
  for changed in [[],records[1:],records[:-1],records[:5]+records[6:],records+[end]]:
   with self.assertRaises(ValueError):decoder.validate_rx_diagnostic_session(changed)
  bad=[dict(r) for r in records];bad[1]['epoch']=8
  with self.assertRaises(ValueError):decoder.validate_rx_diagnostic_session(bad)
  bad=[dict(r) for r in records];bad[-1]['failed']=1
  with self.assertRaises(ValueError):decoder.validate_rx_diagnostic_session(bad)
  # A complete zero-event session is distinct from missing records.
  zero=decoder.decode_payload(0xa007,self.summary(False));zero['phase']='end'
  self.assertEqual(decoder.validate_rx_diagnostic_session([begin,zero])['total'],0)
if __name__=='__main__':unittest.main()
