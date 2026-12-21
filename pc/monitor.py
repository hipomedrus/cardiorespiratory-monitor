#!/usr/bin/env python3
"""BLE to CSV and optional local WebSocket/NDJSON bridge. Bench only."""
import argparse
import asyncio
import contextlib
import csv
from datetime import datetime, timezone
import json
import math
import os
from pathlib import Path
import signal
import struct
import sys
import time
import uuid
import zlib
from protocol import (NAME, CONTROL, DATA, STATUS, STATS, MODES, HEAD, SCALE, FIELDS,
                      Stream, decode, parse_status, parse_stats, evaluate)

def log(*a):
    print(*a,file=sys.stderr,flush=True)

class Capture:
    def __init__(self,args):
        self.args=args
        self.run=uuid.uuid4().hex
        self.origin="synthetic" if args.demo else "bench"
        self.path=args.output/(datetime.now().strftime("%Y%m%d_%H%M%S_")+self.run[:8])
        self.path.mkdir(parents=True,mode=0o700)
        self.files={k:open(self.path/(k+".csv"),"w",newline="",encoding="utf8") for k in FIELDS}
        self.writers={k:csv.writer(f) for k,f in self.files.items()}
        for k,w in self.writers.items(): w.writerow(FIELDS[k])
        self.events=open(self.path/"events.ndjson","w",encoding="utf8")
        self.streams={k:Stream() for k in FIELDS}
        self.status={}
        self.stats={}
        self.bad=0
        self.sid=None
        self.last_mark=0
        self.failure=None
        self.clients=set()
        self.stop=asyncio.Event()
        self.meta=dict(type="meta",schema="ens491.dual.v1",run=self.run,source=self.origin,
                       created_utc=datetime.now(timezone.utc).isoformat(),fields=FIELDS,
                       nominal_sps={"ecg":500,"ppg":100},timestamp="session_us",
                       ecg_scale_mv_per_count=SCALE,ecg_channel="ch2_mv",mode=args.mode,
                       device=NAME,clinical_use=False)
        log("Capture directory",self.path.resolve())
        if args.manual: self.meta["mode"]="pending"
        self.emit(self.meta)

    def emit(self,event,record=True):
        event.update(run=self.run,source=self.origin,schema="ens491.dual.v1")
        if record or self.clients or self.args.ndjson:
            line=json.dumps(event,separators=(",",":"),allow_nan=False)
            if record: print(line,file=self.events,flush=True)
            if self.args.ndjson: print(line,flush=True)
            for q in list(self.clients):
                try: q.put_nowait(line)
                except asyncio.QueueFull:
                    self.clients.discard(q)
                    while not q.empty(): q.get_nowait()
                    q.put_nowait(None)
                    log("WebSocket subscriber too slow, closing it")

    async def subscriber(self, ws):
        q=asyncio.Queue(maxsize=100)
        self.clients.add(q)
        try:
            await ws.send(json.dumps(self.meta))
            if self.status:
                await ws.send(json.dumps(dict(type="status",status=self.status,device=self.stats,
                    source=self.origin,run=self.run,schema=self.meta["schema"])))
            while True:
                try: line=await asyncio.wait_for(q.get(),1)
                except asyncio.TimeoutError:
                    if ws.close_code is not None: break
                    continue
                if line is None:
                    await ws.close(1013,"slow consumer")
                    break
                await ws.send(line)
        finally: self.clients.discard(q)

    def receive(self,char,value):
        try:
            packet=bytes(value)
            sid,k,rows=decode(packet)
            if self.sid is None: self.sid=sid
            if sid!=self.sid: raise ValueError("Unexpected session")
            s=self.streams[k]
            gap=rows[0][0]!=s.last+1
            s.add(k,packet,rows)
            self.writers[k].writerows(rows)
            self.emit(dict(type=k,session=sid,mode=self.meta["mode"],gap_before=gap,rows=rows),False)
        except (ValueError,struct.error) as exc:
            self.bad+=1
            log("Packet rejected",exc)
        except Exception as exc:
            self.failure=str(exc)
            self.stop.set()

    def update(self,status,stats):
        if self.sid is not None and status["session"]!=self.sid:
            raise ValueError("Session changed during capture")
        if stats.get("session")!=status["session"]:
            raise ValueError("Status / stats session mismatch")
        self.sid=status["session"]
        first_update="session" not in self.meta
        self.meta.update(mode=status["mode"],session=self.sid,pa=status["pa"])
        if first_update: self.emit(self.meta)
        self.status=status
        self.stats=stats
        if stats.get("marks",0)>self.last_mark:
            self.emit(dict(type="marker",session=self.sid,number=stats["marks"],
                           t_us=stats.get("mark_us",0),missed=stats["marks"]-self.last_mark-1))
            self.last_mark=stats["marks"]
        received={k:s.summary() for k,s in self.streams.items()}
        self.emit(dict(type="status",status=status,device=stats,received=received))
        for f in self.files.values(): f.flush()
        log(status["state"]," | ".join(f"{k}={d['n']} ({d['hz']} Hz)" for k,d in received.items()))
        if self.args.debug:
            log("  IDs %02X/%02X RESP %02X/%02X RLD %02X MTU %d" %
                (stats["ads_id"],stats["max_id"],stats["resp1"],stats["resp2"],stats["rld"],status["mtu"]))
            log("  "+" ".join(f"{k}={stats[k]}" for k in
                ("stale","bad_status","queue_peak","queue_drop","tx_drop","irq","irq_timeout",
                 "overflow","alc","red_clip","ir_clip","ecg_clip","max_pending","adc_max_us","marks")))
            for k,d in received.items():
                log(f"  {k} min={d['minimum']} max={d['maximum']} missing={d['missing']} gaps={d['long_intervals']}")

    def finish(self):
        if self.sid!=self.status.get("session"): self.failure=self.failure or "Session mismatch"
        result=evaluate(self.streams,self.status,self.stats,self.bad,self.failure)
        result["meta"]=self.meta
        for f in self.files.values(): f.close()
        (self.path/"summary.json").write_text(json.dumps(result,indent=2,allow_nan=False)+"\n")
        self.emit(dict(type="end",summary=result))
        self.events.close()
        log("Source",self.origin,"| engineering checks", "PASS" if result["engineering_pass"] else "REVIEW")
        log("Failed checks",[k for k,v in result["checks"].items() if not v],"warnings",result["warnings"])
        if self.failure: log("Error",self.failure)
        if not self.args.demo and self.stats.get("shutdown_ok")!=1:
            log("Shutdown unconfirmed. Disconnect bench power and inspect the system.")
        return 0 if result["engineering_pass"] else 1

async def acquire(cap):
    from bleak import BleakClient,BleakScanner
    a=cap.args
    log("Looking for",a.address or NAME)
    dev=await (BleakScanner.find_device_by_address(a.address,timeout=20) if a.address else
               BleakScanner.find_device_by_name(NAME,timeout=20))
    if not dev: raise RuntimeError("Device not found")
    client_options={"timeout":45}
    if getattr(a,"pair",False): client_options["pair"]=True
    async with BleakClient(dev,**client_options) as client:
        async def status():
            return parse_status(await asyncio.wait_for(client.read_gatt_char(STATUS),5))
        async def stats():
            return parse_stats(await asyncio.wait_for(client.read_gatt_char(STATS),5))
        async def send(data):
            await asyncio.wait_for(client.write_gatt_char(CONTROL,data,response=True),5)
        log("Connected. Accept OS pairing if prompted.")
        deadline=time.monotonic()+30
        while True:
            s=await status()
            if s["readiness"] not in ("encryption_required","mtu_too_small"): break
            if time.monotonic()>deadline: raise RuntimeError(f"BLE not ready: {s}")
            await asyncio.sleep(0.25)
        if s["error"]=="shutdown":
            raise RuntimeError("Optical shutdown failed. Remove power and inspect the board.")
        prior=s["session"]
        await client.start_notify(DATA,cap.receive)
        s=await status()
        if s["readiness"]!="ok": raise RuntimeError(f"Cannot subscribe: {s}")
        if a.manual: log("Ready. BUTTON2 selects selftest/stream, BUTTON1 starts and stops.")
        else: await send(bytes([1,MODES.index(a.mode),a.pa]))
        started=None
        stop_at=None
        timeout=time.monotonic()+10
        last_debug=0
        startup_since=None
        last_sample_time=time.monotonic()
        previous=(0,0)
        complete=False
        try:
            while True:
                if not client.is_connected: raise RuntimeError("Disconnected, partial capture")
                s=await status()
                now=time.monotonic()
                if s["session"]==prior:
                    if cap.stop.is_set(): raise RuntimeError("Cancelled before start")
                    if not a.manual and now>=timeout: raise TimeoutError("No new session")
                    if a.manual: cap.meta["mode"]=s["mode"]
                    await asyncio.sleep(.15)
                    continue
                if s["state"] in ("done","error"):
                    await asyncio.sleep(.35)
                    cap.update(s,await stats())
                    complete=True
                    break
                if s["state"]=="running":
                    if started is None: started=now
                    # Device time drives requested duration, never arrival count.
                    if a.seconds and (cap.streams["ecg"].end>=a.seconds*1e6 or now-started>a.seconds+2):
                        cap.stop.set()
                    current=tuple(x.n for x in cap.streams.values())
                    if current!=previous:
                        previous=current
                        last_sample_time=now
                    elif now-started>3 and now-last_sample_time>3:
                        raise TimeoutError("No notifications for 3 s")
                elif s["state"]=="starting":
                    if startup_since is None: startup_since=now
                    if now-startup_since>10: raise TimeoutError("Sensor initialization timed out")
                if cap.stop.is_set() and stop_at is None:
                    await send(b"\x02")
                    stop_at=now
                if s["state"]=="stopping" and stop_at is None: stop_at=now
                if stop_at is not None and now-stop_at>6: raise TimeoutError("Stop failed")
                if now-last_debug>=1:
                    cap.update(s,await stats())
                    last_debug=now
                await asyncio.sleep(.20)
        finally:
            if not complete and client.is_connected:
                with contextlib.suppress(Exception): await send(b"\x02")

def simulate_batch(kind,first,n,mode):
    packet=bytearray(HEAD.pack(0x11+kind,n,1,first))
    for seq in range(first,first+n):
        t=(seq-1)*(10000 if kind else 2000)+(210000 if kind else 8000)
        packet.extend(struct.pack("<Q",t))
        if kind:
            for dc,amp in ((81000,800),(112000,1400)):
                packet.extend(int(dc+amp*math.sin(t/1e6*2*math.pi*1.2)).to_bytes(3,"big"))
        else:
            packet.extend(b"\xc0\x00\x00")
            v=1.0083 if t%1000000<500000 else -1.0083
            noise=.002*math.sin(t*2*math.pi*50/1e6)
            ch1=v if mode=="selftest" else -.053+noise
            ch2=v if mode=="selftest" else -.011+noise
            if mode=="stream": ch2+=.7*math.sin(t/1e6*2*math.pi*1.2)
            for mv in (ch1,ch2):
                packet.extend(round(mv/SCALE).to_bytes(3,"big",signed=True))
    return bytes(packet)

async def demo(cap,fast=False):
    from protocol import KEYS
    a=cap.args
    log("SYNTHETIC data only. No BLE device in use.")
    m={k:0 for k in KEYS}
    m.update(session=1,ads_id=0x73,max_id=0x15,resp1=2,resp2=3,rld=0 if a.mode=="selftest" else 44)
    status=dict(session=1,state="running",mode=a.mode,error="ok",mtu=247,pa=a.pa,readiness="ok",version=1)
    begin=time.monotonic()
    for i in range((a.seconds or 60)*50):
        if cap.stop.is_set(): break
        for k,name in enumerate(("ecg","ppg")):
            if k and i<10: continue
            n=2 if k else 10
            packet=simulate_batch(k,m[name+"_n"]+1,n,a.mode)
            m[name+"_n"]+=n
            m[name+"_tx"]+=n
            m[name+"_crc"]=zlib.crc32(packet[10:],m[name+"_crc"])
            cap.receive(None,packet)
        m.update(drdy=m["ecg_n"],irq=m["ppg_n"]+20)
        status.update(ecg_n=m["ecg_n"],ppg_n=m["ppg_n"])
        if i%50==0: cap.update(status.copy(),m.copy())
        if not fast: await asyncio.sleep(max(0,begin+(i+1)*.02-time.monotonic()))
    status["state"]="done"
    m["shutdown_ok"]=1
    cap.update(status,m)

async def run(a):
    cap=Capture(a)
    for sig in (signal.SIGINT,signal.SIGTERM):
        with contextlib.suppress(NotImplementedError):
            asyncio.get_running_loop().add_signal_handler(sig,cap.stop.set)
    server=None
    try:
        if a.ws:
            from websockets.asyncio.server import serve
            server=await serve(cap.subscriber,"127.0.0.1",a.ws,origins=[None]+a.origin,max_size=1024)
            log("Local WebSocket",f"ws://127.0.0.1:{a.ws}")
        if a.demo: await demo(cap)
        else: await acquire(cap)
    except (Exception,asyncio.CancelledError) as exc:
        cap.failure=str(exc) or type(exc).__name__
    finally:
        result=cap.finish()
        if server:
            await asyncio.sleep(.2)
            server.close()
            await server.wait_closed()
    return result

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--mode",choices=MODES,default="stream")
    p.add_argument("--seconds",type=int,default=0,help="0 runs until STOP, demo defaults to 60 s")
    p.add_argument("--pa",type=lambda x:int(x,0),default=25,help="MAX LED register, 1..25")
    p.add_argument("--debug",action="store_true",help="per-second IDs, register values, errors and signal ranges")
    p.add_argument("--manual",action="store_true",help="wait for BUTTON1 and device-selected mode")
    p.add_argument("--demo",action="store_true",help="synthetic integration data only")
    p.add_argument("--address")
    p.add_argument("--pair",action="store_true",help="request OS pairing explicitly on connection")
    p.add_argument("--output",type=Path,default=Path("captures"))
    p.add_argument("--ws",type=int,help="optional local WebSocket port, e.g. 8765")
    p.add_argument("--origin",action="append",default=[],help="exact allowed browser Origin, repeatable")
    p.add_argument("--ndjson",action="store_true",help="machine-readable stdout, logs go to stderr")
    a=p.parse_args()
    if not 1<=a.pa<=25 or a.seconds<0 or (a.ws is not None and not 1<=a.ws<=65535):
        p.error("invalid --pa / --seconds / --ws")
    if a.manual and (a.demo or a.pa!=25 or a.mode!="stream"):
        p.error("manual mode uses physical selection and fixed PA 25")
    os.umask(0o077)
    return asyncio.run(run(a))

if __name__=="__main__":
    sys.exit(main())
