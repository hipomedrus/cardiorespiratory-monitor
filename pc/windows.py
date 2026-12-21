"""Example consumer for Kaan. Window metadata for pipeline integration, no inference."""
import asyncio
import json
import argparse
from collections import deque

class Windows:
    def __init__(self,seconds=5):
        self.size=seconds*1000000
        self.buffers={k:deque() for k in ("ecg","ppg")}
        self.expected={k:None for k in self.buffers}
        self.start=None
        self.run=None
        self.status={}
        self.gaps=set()

    def feed(self,d):
        if d["schema"]!="ens491.dual.v1": raise ValueError("Unsupported schema")
        if self.run is None: self.run=d["run"]
        if self.run!=d["run"]: raise ValueError("Start a new assembler for each run")
        k=d["type"]
        if k=="status":
            self.status=d
            return []
        if k not in self.buffers: return []
        buf=self.buffers[k]
        for row in d["rows"]:
            if self.expected[k] is not None and self.expected[k]!=row[0]:
                self.gaps.add(k)
            self.expected[k]=row[0]+1
            buf.append(row)
        if len(buf)>((self.size//1000000)+5)*(500 if k=="ecg" else 100):
            raise ValueError("Peer stream missing or too far behind")
        if not all(self.buffers.values()): return []
        if self.start is None:
            self.start=max(b[0][1] for b in self.buffers.values())
        out=[]
        while all(b and b[-1][1]>=self.start+self.size for b in self.buffers.values()):
            stop=self.start+self.size
            data={}
            flags=list(self.gaps)
            self.gaps.clear()
            for key,b in self.buffers.items():
                rows=[]
                while b and b[0][1]<stop:
                    r=b.popleft()
                    if r[1]>=self.start: rows.append(r)
                data[key]=rows
                nominal=self.size*(500 if key=="ecg" else 100)/1000000
                limit=3500 if key=="ecg" else 25000
                if (abs(len(rows)-nominal)>.05*nominal or not rows or
                    rows[0][1]-self.start>limit or stop-rows[-1][1]>limit or
                    any(y[0]!=x[0]+1 or not 0<y[1]-x[1]<=limit for x,y in zip(rows,rows[1:]))):
                    flags.append(key+"_timing")
            if d["source"]!="bench": flags.append("synthetic")
            if d.get("mode")!="stream": flags.append("test_mode")
            if not self.status: flags.append("no_telemetry")
            for name in ("bad_status","stale","queue_drop","tx_drop","overflow","alc","red_clip","ir_clip","ecg_clip"):
                if self.status.get("device",{}).get(name,0): flags.append(name)
            out.append(dict(run=self.run,session=d["session"],source=d["source"],mode=d["mode"],
                            start_us=self.start,end_us=stop,flags=sorted(set(flags)),**data))
            self.start=stop
        return out

async def consume(port,seconds):
    from websockets.asyncio.client import connect
    windows=Windows(seconds)
    async with connect(f"ws://127.0.0.1:{port}",proxy=None) as socket:
        async for line in socket:
            d=json.loads(line)
            for window in windows.feed(d):
                # window["ecg"] and window["ppg"] retain all rows at native rates.
                meta={k:v for k,v in window.items() if k not in ("ecg","ppg")}
                print(json.dumps(dict(**meta,n_ecg=len(window["ecg"]),n_ppg=len(window["ppg"]))),flush=True)
            if d["type"]=="end": break

if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--port",type=int,default=8765)
    p.add_argument("--seconds",type=int,default=5,choices=range(1,61))
    a=p.parse_args()
    asyncio.run(consume(a.port,a.seconds))
