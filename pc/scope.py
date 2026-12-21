"""Local monitor for the read-only WebSocket. Run in a second terminal."""
import argparse
import asyncio
from collections import deque
import json
import math
import time

class Display:
    def __init__(self, seconds, filtered):
        import matplotlib.pyplot as plt
        self.plt=plt
        self.seconds=seconds
        self.filtered=filtered
        self.raw=deque(maxlen=500*(seconds+4))
        self.ppg=deque(maxlen=100*(seconds+4))
        self.last={"ecg":0,"ppg":0}
        self.run=None
        self.source="waiting"
        self.mode=""
        self.info=""
        self.reset_filter()
        plt.ion()
        self.fig,self.axes=plt.subplots(3,1,sharex=True,figsize=(12,7))
        self.fig.canvas.manager.set_window_title("ENS491 | Bench scope")
        self.fig.set_facecolor("#101921")
        self.fig.subplots_adjust(top=.85,bottom=.12,left=.115,right=.965,hspace=.26)
        self.title=self.fig.text(.115,.93,"Waiting for stream",color="white",fontsize=15,weight="bold")
        self.status=self.fig.text(.115,.885,"",color="#abc1cc",fontsize=10)
        self.lines=[]
        for ax,name,color in zip(self.axes,
                ("CH2 · AC (mV)" if filtered else "CH2 (mV)","RED (counts)","IR (counts)"),
                ("#4ce0bc","#ff827b","#8dbbff")):
            ax.set_facecolor("#13232f")
            ax.tick_params(colors="#b5c7d1")
            for spine in ax.spines.values(): spine.set_color("#344450")
            ax.grid(color="#2c4050",alpha=.6)
            ax.set_ylabel(name,color=color,fontsize=10)
            ax.ticklabel_format(axis="y",style="plain",useOffset=False)
            line,=ax.plot([],[],color=color,lw=1.1)
            self.lines.append(line)
        self.axes[-1].set_xlabel("Device time (s)",color="#b5c7d1")
        plt.show(block=False)

    def reset_filter(self):
        self.dc=None
        self.low=0.

    def accept(self,d):
        if d["run"]!=self.run:
            self.run=d["run"]
            self.raw.clear()
            self.ppg.clear()
            self.reset_filter()
            self.last={"ecg":0,"ppg":0}
        self.source=d["source"]
        k=d["type"]
        if k=="status":
            s=d["status"]
            self.info=f"{s['state']}   •   ECG {s['ecg_n']}   PPG {s['ppg_n']}   •   MTU {s['mtu']}   •   {s['error']}"
        if k=="end":
            self.info="Recording ended   •   "+("checks passed" if d["summary"]["engineering_pass"] else "review summary.json")
        if k not in self.last: return
        self.mode=d["mode"]
        for row in d["rows"]:
            seq,t=row[:2]
            t/=1e6
            if seq!=self.last[k]+1:
                if k=="ecg":
                    self.raw.append((t,math.nan))
                    self.reset_filter()
                else: self.ppg.append((t,math.nan,math.nan))
            self.last[k]=seq
            if k=="ppg":
                self.ppg.append((t,row[2],row[3]))
            else:
                x=row[-1]
                if self.filtered:
                    # First order, nominal 500 SPS. Display only, reset after a gap.
                    if self.dc is None: self.dc=x
                    self.dc+=(1-math.exp(-2*math.pi*.5/500))*(x-self.dc)
                    self.low+=(1-math.exp(-2*math.pi*40/500))*(x-self.dc-self.low)
                    x=self.low
                self.raw.append((t,x))

    def draw(self):
        end=max(self.raw[-1][0] if self.raw else 0,self.ppg[-1][0] if self.ppg else 0)
        start=max(0,end-self.seconds)
        self.title.set_text(f"ENS491    /    {self.source.upper()}    /    {self.mode}    /    "+
                            ("0.5–40 Hz preview" if self.filtered else "raw"))
        self.status.set_text(self.info)
        for ax,line,buf,i in zip(self.axes,self.lines,[self.raw,self.ppg,self.ppg],[1,1,2]):
            a=[r for r in buf if r[0]>=start]
            if a:
                line.set_data([r[0] for r in a],[r[i] for r in a])
                ax.relim()
                ax.autoscale_view(scalex=False,scaley=True)
        self.axes[-1].set_xlim(start,start+self.seconds)
        self.fig.canvas.draw_idle()
        self.fig.canvas.flush_events()

async def watch(a):
    from websockets.asyncio.client import connect
    plot=Display(a.window,a.filtered)
    while plot.plt.fignum_exists(plot.fig.number):
        try:
            async with connect(f"ws://127.0.0.1:{a.port}",proxy=None) as ws:
                last=0
                while plot.plt.fignum_exists(plot.fig.number):
                    try:
                        event=json.loads(await asyncio.wait_for(ws.recv(),.15))
                        plot.accept(event)
                        if event["type"]=="end":
                            plot.draw()
                            plot.plt.ioff()
                            plot.plt.show(block=True)
                            return
                    except asyncio.TimeoutError: pass
                    if time.monotonic()-last>.12:
                        plot.draw()
                        last=time.monotonic()
        except (OSError,TimeoutError) as exc:
            plot.info=f"Waiting for local bridge on port {a.port}"
            plot.draw()
            await asyncio.sleep(.4)
        except Exception as exc:
            from websockets.exceptions import ConnectionClosed
            if not isinstance(exc,ConnectionClosed): raise
            plot.info="Connection lost"
            plot.draw()
            await asyncio.sleep(.4)

if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--port",type=int,default=8765)
    p.add_argument("--window",type=int,choices=range(2,31),default=8)
    p.add_argument("--filtered",action="store_true",help="display only, 0.5–40 Hz ECG preview")
    asyncio.run(watch(p.parse_args()))
