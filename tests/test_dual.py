import asyncio
import contextlib
import csv
import io
import json
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile
from types import SimpleNamespace
from unittest import TestCase, main
from unittest.mock import patch
import zlib

ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/"pc"))
import protocol as p
import monitor as m

def args(d,mode="stream"):
    return SimpleNamespace(output=Path(d),mode=mode,seconds=6,pa=25,demo=True,
        manual=False,debug=False,ws=None,ndjson=False,address=None)

class Dual(TestCase):
    def setUp(self):
        d=tempfile.TemporaryDirectory()
        self.d=d.name
        self.addCleanup(d.cleanup)
        logger=patch.object(m,"log",lambda *a:None)
        logger.start()
        self.addCleanup(logger.stop)

    def test_c_wire_to_python(self):
        exe=Path(self.d)/"fixture"
        subprocess.run(["cc","-std=c11","-Wall","-Wextra","-Werror",str(ROOT/"tests"/"fixture.c"),"-o",str(exe)],check=True)
        for i,line in enumerate(subprocess.check_output([str(exe)]).splitlines()):
            blob,crc=line.split()
            value=bytes.fromhex(blob.decode())
            sid,k,rows=p.decode(value)
            self.assertEqual(sid,42)
            self.assertEqual(rows[0][:2],[70000,5000000000])
            self.assertEqual(len(rows),[5,6,13,16][i])
            self.assertEqual(zlib.crc32(value[10:]),int(crc))
            if k=="ppg": self.assertEqual(rows[0][2:],[262143,0x12345])
            else: self.assertEqual(rows[0][2:5],[0xc00000,-8388608,8388607])

    def test_corrupt(self):
        a=m.simulate_batch(0,1,3,"stream")
        for v in (a[:1],a[:-1],bytes([0])+a[1:],a[:18]+b"\0"+a[19:]):
            with self.assertRaises((ValueError,struct.error)): p.decode(v)

    def test_gap_duplicate(self):
        s=p.Stream()
        for first in (1,7,7):
            encoded=m.simulate_batch(0,first,3,"stream")
            s.add("ecg",encoded,p.decode(encoded)[2])
        self.assertEqual(s.missing,3)
        self.assertEqual(s.out_of_order,3)
        self.assertGreater(s.time_errors,0)

    def test_modes(self):
        for mode in p.MODES:
            c=m.Capture(args(self.d,mode))
            asyncio.run(m.demo(c,fast=True))
            self.assertEqual(c.finish(),0)
            r=json.loads((c.path/"summary.json").read_text())
            self.assertEqual(r["meta"]["source"],"synthetic")
            for k,n in (("ecg",3000),("ppg",580)):
                with (c.path/(k+".csv")).open() as f:
                    self.assertEqual(sum(1 for _ in f),n+1)
            self.assertEqual(r["streams"]["ppg"]["first_us"],210000)

    def test_bad_crc_shutdown_and_loss(self):
        c=m.Capture(args(self.d))
        asyncio.run(m.demo(c,fast=True))
        for field in ("ecg_crc","ppg_crc","shutdown_ok","overflow","tx_drop","ppg_n","max_id"):
            altered=c.stats.copy()
            altered[field]^=1
            self.assertFalse(p.evaluate(c.streams,c.status,altered)["engineering_pass"],field)
        c.receive(None,b"bad")
        self.assertEqual(c.finish(),1)

    def test_status(self):
        raw=p.STATUS_WIRE.pack(1,2,1,0,35,247,25,0,1000,180)
        self.assertEqual(p.parse_status(raw)["mode"],"selftest")
        self.assertEqual(p.STATS_WIRE.size,132)
        x=[0]*len(p.KEYS)
        x[-3:-1]=[123,1]
        self.assertEqual(p.parse_stats(p.STATS_WIRE.pack(*x))["mark_us"],2**32+123)

    def test_mock_ble(self):
        # Exercising start, data subscription, CRC readback and terminal state.
        class Scanner:
            @staticmethod
            async def find_device_by_name(name,timeout):
                assert name==p.NAME
                return object()
        class Client:
            def __init__(self,*a,**kw):
                self.state=0
                self.is_connected=True
                self.subscribed=False
                self.data={k:0 for k in p.KEYS}
            async def __aenter__(self): return self
            async def __aexit__(self,*a): self.is_connected=False
            async def start_notify(self,u,cb):
                assert u==p.DATA
                self.cb=cb
                self.subscribed=True
            async def read_gatt_char(self,u):
                if u==p.STATUS:
                    return p.STATUS_WIRE.pack(1,self.state,0,0,int(self.state>0),247,25,
                          0 if self.subscribed else 15,self.data["ecg_n"],self.data["ppg_n"])
                assert u==p.STATS
                return p.STATS_WIRE.pack(*(self.data[k] for k in p.KEYS))
            async def write_gatt_char(self,u,v,response):
                assert u==p.CONTROL and response
                if v==b"\x02":
                    self.state=4
                    self.data["shutdown_ok"]=1
                    return
                assert v==bytes([1,0,25])
                self.state=2
                self.data.update(session=1,ads_id=115,max_id=21,resp1=2,resp2=3,rld=44,irq=100)
                for i in range(51):
                    for kind,k in enumerate(("ecg","ppg")):
                        if kind and i<10: continue
                        pkt=m.simulate_batch(kind,self.data[k+"_n"]+1,2 if kind else 10,"stream")
                        self.cb(None,pkt)
                        self.data[k+"_n"]+=pkt[1]
                        self.data[k+"_tx"]+=pkt[1]
                        self.data[k+"_crc"]=zlib.crc32(pkt[10:],self.data[k+"_crc"])
        a=args(self.d)
        a.seconds=1
        a.demo=False
        with patch.dict(sys.modules,{"bleak":SimpleNamespace(BleakScanner=Scanner,BleakClient=Client)}):
            self.assertEqual(asyncio.run(m.run(a)),0)

    def test_window_and_marker(self):
        from windows import Windows
        w=Windows(1)
        result=[]
        for i in range(61):
            for kind in (0,1):
                if kind and i<10: continue
                first=(i-10)*2+1 if kind else i*10+1
                _,k,rows=p.decode(m.simulate_batch(kind,first,2 if kind else 10,"stream"))
                result.extend(w.feed(dict(schema="ens491.dual.v1",run="test",source="synthetic",
                                          mode="stream",type=k,session=1,rows=rows)))
        self.assertEqual(len(result),1)
        self.assertEqual(len(result[0]["ecg"]),500)
        self.assertEqual(len(result[0]["ppg"]),100)
        self.assertIn("synthetic",result[0]["flags"])
        c=m.Capture(args(self.d))
        asyncio.run(m.demo(c,fast=True))
        c.update(c.status,dict(c.stats,marks=2,mark_us=123))
        c.finish()
        msgs=[json.loads(x) for x in (c.path/"events.ndjson").read_text().splitlines()]
        self.assertEqual([e["missed"] for e in msgs if e["type"]=="marker"],[1])

    def test_missing_and_partial(self):
        c=m.Capture(args(self.d))
        c.receive(None,m.simulate_batch(0,1,3,"stream"))
        c.failure="disconnected"
        self.assertEqual(c.finish(),1)
        self.assertTrue((c.path/"ecg.csv").exists())

if __name__=="__main__": main()
