import importlib.util
import json
import socket
import signal
import time
import subprocess
import tempfile
import threading
import unittest
from pathlib import Path

TOOLS=Path(__file__).resolve().parents[1]
spec=importlib.util.spec_from_file_location('echo',TOOLS/'awdl-data-echo.py')
echo=importlib.util.module_from_spec(spec)
spec.loader.exec_module(echo)
TOKEN='0123456789abcdef'


class DataProbeTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.folder=tempfile.TemporaryDirectory()
        cls.binary=Path(cls.folder.name)/'probe'
        subprocess.run(['cc','-std=c11','-Wall','-Wextra','-Werror',str(TOOLS/'awdl-data-probe.c'),'-o',str(cls.binary)],check=True)

    @classmethod
    def tearDownClass(cls):
        cls.folder.cleanup()

    def run_client(self, faulty):
        with socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as server:
            server.bind(('127.0.0.1',0))
            server.settimeout(4)
            errors=[]
            def respond():
                try:
                    held=None
                    for _ in range(4):
                        data,peer=server.recvfrom(513)
                        seq=int.from_bytes(data[24:28],'big')
                        if faulty=='silent':
                            continue
                        if not faulty:
                            server.sendto(data,peer)
                        elif seq==0:
                            held=data
                        elif seq==2:
                            server.sendto(data[:-1]+bytes([data[-1]^1]),peer)
                        elif seq==3:
                            server.sendto(data,peer)
                            server.sendto(held,peer)
                            server.sendto(held,peer)
                except Exception as e:
                    errors.append(e)
            thread=threading.Thread(target=respond)
            thread.start()
            run=subprocess.run([str(self.binary),'127.0.0.1',str(server.getsockname()[1]),TOKEN,'4','100','-'],capture_output=True,text=True,timeout=5)
            thread.join(5)
            self.assertFalse(thread.is_alive())
            self.assertFalse(errors,errors)
        return run,json.loads(run.stdout.splitlines()[-1])

    def test_ordinary_echo_has_zero_loss_or_duplicates(self):
        run,result=self.run_client(False)
        self.assertEqual(run.returncode,0,run.stderr)
        self.assertEqual(result['sent'],4)
        self.assertEqual(result['unique'],4)
        self.assertEqual(result['lost'],0)
        self.assertEqual(result['duplicates'],0)

    def test_detects_loss_duplicate_corruption_and_reorder_separately(self):
        run,result=self.run_client(True)
        self.assertEqual(run.returncode,1)
        for key,value in dict(unique=2,lost=2,duplicates=1,invalid=1,out_of_order=1).items():
            self.assertEqual(result[key],value,(key,result))

    def test_no_replies_has_missing_latency_not_zero_latency(self):
        run,result=self.run_client('silent')
        self.assertEqual(run.returncode,1)
        self.assertEqual(result['lost'],4)
        for key in ['p50_ms','p95_ms','max_ms']:
            self.assertIsNone(result[key])

    def test_term_stops_sending_drains_and_reports_interrupted_counts(self):
        first=threading.Event();stopped=threading.Event();received=[];errors=[]
        with socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as server:
            server.bind(('127.0.0.1',0));server.settimeout(0.1)
            def respond():
                try:
                    until=time.monotonic()+2
                    while time.monotonic()<until:
                        try:
                            data,peer=server.recvfrom(513)
                            break
                        except socket.timeout:
                            continue
                    else:
                        raise RuntimeError('client did not send')
                    received.append(data);first.set()
                    if not stopped.wait(2):raise RuntimeError('stop not signalled')
                    time.sleep(0.15)
                    server.sendto(data,peer)
                    until=time.monotonic()+1.2
                    while time.monotonic()<until:
                        try:data,peer=server.recvfrom(513)
                        except socket.timeout:continue
                        received.append(data);server.sendto(data,peer)
                except Exception as error:errors.append(error)
            thread=threading.Thread(target=respond);thread.start()
            process=subprocess.Popen([str(self.binary),'127.0.0.1',str(server.getsockname()[1]),TOKEN,'20','100','-'],stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True)
            self.assertTrue(first.wait(2))
            began=time.monotonic();process.send_signal(signal.SIGTERM);stopped.set()
            time.sleep(0.8)
            if process.poll() is None:process.send_signal(signal.SIGTERM)
            stdout,stderr=process.communicate(timeout=3);elapsed=time.monotonic()-began
            thread.join(3)
            self.assertFalse(thread.is_alive());self.assertFalse(errors,errors)
        result=json.loads(stdout.splitlines()[-1])
        self.assertEqual(process.returncode,1,stderr)
        self.assertTrue(result['interrupted']);self.assertTrue(result['drain_completed'])
        self.assertEqual(result['planned'],20);self.assertLess(result['attempted'],20)
        self.assertEqual(result['sent'],len(received));self.assertEqual(result['unique'],len(received));self.assertEqual(result['lost'],0)
        self.assertGreater(elapsed,1.8);self.assertLess(elapsed,2.6)

    def test_int_aborts_without_drain_and_keeps_loss_unknown(self):
        with socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as server:
            server.bind(('127.0.0.1',0));server.settimeout(2)
            process=subprocess.Popen([str(self.binary),'127.0.0.1',str(server.getsockname()[1]),TOKEN,'20','100','-'],stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True)
            server.recvfrom(513)
            began=time.monotonic();process.send_signal(signal.SIGINT)
            stdout,stderr=process.communicate(timeout=2)
        result=json.loads(stdout.splitlines()[-1])
        self.assertLess(time.monotonic()-began,1)
        self.assertEqual(process.returncode,1,stderr);self.assertTrue(result['interrupted'])
        self.assertFalse(result['drain_completed']);self.assertIsNone(result['lost'])
        self.assertGreaterEqual(result['outstanding_at_abort'],1)

    def test_responder_never_echoes_a_repeated_request_twice(self):
        events=[]
        with socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as server,socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as client:
            server.bind(('127.0.0.1',0))
            client.settimeout(0.2)
            thread=threading.Thread(target=echo.serve,args=(server,TOKEN,0.6),kwargs={'emit':lambda text,**_:events.append(json.loads(text))})
            thread.start()
            client.sendto(echo.packet(TOKEN,0),server.getsockname())
            self.assertEqual(client.recv(513),echo.packet(TOKEN,0))
            client.sendto(echo.packet(TOKEN,0),server.getsockname())
            client.sendto(echo.packet('fedcba9876543210',1),server.getsockname())
            with self.assertRaises(socket.timeout):
                client.recv(513)
            thread.join(2)
        result=events[-1]
        self.assertEqual(result['echoed'],1)
        self.assertEqual(result['duplicate_requests'],1)
        self.assertEqual(result['invalid'],1)
        requests=[event for event in events if event['event']=='request']
        self.assertGreater(requests[0]['echo_send_realtime_ns'],0)
        self.assertIsNone(requests[1]['echo_send_realtime_ns'])

    def test_invalid_client_bounds_fail_before_any_traffic(self):
        valid=['127.0.0.1','41494',TOKEN,'4','100','-']
        for index,bad in [(0,'8.8.8.8'),(1,'0'),(2,'bad'),(3,'601'),(4,'0'),(5,'eth0')]:
            args=valid.copy();args[index]=bad
            run=subprocess.run([str(self.binary),*args],capture_output=True,timeout=2)
            self.assertEqual(run.returncode,2,(index,run))

    def test_invalid_server_bind_or_duration_is_rejected(self):
        for opts in [['--bind','0.0.0.0'],['--bind','127.0.0.1','--seconds','181']]:
            run=subprocess.run(['python3',str(TOOLS/'awdl-data-echo.py'),*opts,'--token',TOKEN],capture_output=True,timeout=2)
            self.assertEqual(run.returncode,2)


if __name__=='__main__':
    unittest.main()
