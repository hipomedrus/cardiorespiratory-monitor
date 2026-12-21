"""ENS491 Dual v1 BLE framing. Standard library only. No DSP on exported data."""
from dataclasses import dataclass, field
import math
import struct
import zlib

NAME = "ENS491_DUAL_1"
SERVICE, CONTROL, STATUS, DATA, STATS = [
    f"491d000{i}-4912-4d31-8000-000000000001" for i in range(1, 6)
]
HEAD = struct.Struct("<BBII")
STATUS_WIRE = struct.Struct("<BBBBIHBBII")
STATES = ("idle", "starting", "running", "stopping", "done", "error")
MODES = ("stream", "selftest", "short")
FAULTS = ("ok ads_init max_init drdy_timeout spi_io stale_frame bad_status "
          "max_io max_power_reset fifo_overflow ppg_timeout queue_full ble_tx "
          "link_lost shutdown unsubscribed mtu_too_small encryption_required seq_limit").split()
KEYS = ("session ecg_n ppg_n ecg_tx ppg_tx ecg_crc ppg_crc drdy stale bad_status "
        "queue_drop tx_drop queue_peak irq irq_timeout overflow alc red_clip ir_clip "
        "ecg_clip max_pending max_gap_ms pre_power ads_id max_id resp1 resp2 rld "
        "shutdown_ok marks mark_lo mark_hi adc_max_us").split()
STATS_WIRE = struct.Struct("<" + "I"*len(KEYS))
SCALE = 2420.0 / (6 * (2**23 - 1))
FIELDS = {
    "ecg": ["seq", "t_us", "status", "ch1_raw", "ch2_raw", "ch1_mv", "ch2_mv"],
    "ppg": ["seq", "t_us", "red", "ir"],
}

def parse_status(data):
    v, state, mode, error, sid, mtu, pa, readiness, e, p = STATUS_WIRE.unpack(data)
    if v != 1 or state >= len(STATES) or mode >= len(MODES) or max(error,readiness) >= len(FAULTS):
        raise ValueError("Unknown firmware status")
    return dict(version=v, state=STATES[state], mode=MODES[mode], error=FAULTS[error],
                session=sid, mtu=mtu, pa=pa, readiness=FAULTS[readiness], ecg_n=e, ppg_n=p)

def parse_stats(data):
    d = dict(zip(KEYS, STATS_WIRE.unpack(data)))
    d["mark_us"] = d["mark_lo"] | d["mark_hi"] << 32
    return d

def decode(packet):
    kind, count, sid, first = HEAD.unpack_from(packet)
    if kind not in (0x11,0x12) or not count or not first or not sid:
        raise ValueError("Invalid header")
    width = 17 if kind == 0x11 else 14
    if len(packet) != HEAD.size + width * count or first + count > 2**32:
        raise ValueError("Bad batch size")
    rows = []
    for i in range(count):
        j = HEAD.size + width*i
        t, = struct.unpack_from("<Q",packet,j)
        raw = packet[j+8:j+width]
        if kind == 0x11:
            status = int.from_bytes(raw[:3],"big")
            if status >> 20 != 0xc:
                raise ValueError("Bad ADS header")
            ch1 = int.from_bytes(raw[3:6],"big",signed=True)
            ch2 = int.from_bytes(raw[6:9],"big",signed=True)
            rows.append([first+i,t,status,ch1,ch2,ch1*SCALE,ch2*SCALE])
        else:
            rows.append([first+i,t,int.from_bytes(raw[:3],"big") & 0x3ffff,
                          int.from_bytes(raw[3:],"big") & 0x3ffff])
    return sid, ("ecg" if kind == 0x11 else "ppg"), rows

@dataclass
class Stream:
    n: int = 0
    last: int = 0
    start: int = 0
    end: int = 0
    missing: int = 0
    out_of_order: int = 0
    time_errors: int = 0
    gaps: int = 0
    crc: int = 0
    minimum: list = field(default_factory=list)
    maximum: list = field(default_factory=list)
    mean: float = 0
    m2: float = 0
    highs: int = 0
    lows: int = 0
    rising: int = 0
    polarity: int = 0

    def add(self, name, packet, rows):
        self.crc = zlib.crc32(packet[HEAD.size:], self.crc)
        for row in rows:
            seq,t = row[:2]
            if seq <= self.last:
                self.out_of_order += 1
            self.missing += max(0,seq-self.last-1)
            if not self.n:
                self.start = t
                self.minimum = row[-2:].copy()
                self.maximum = row[-2:].copy()
            else:
                self.time_errors += int(t <= self.end)
                self.gaps += int(t-self.end > (3500 if name=="ecg" else 25000))
            self.n += 1
            self.end, self.last = t, max(seq,self.last)
            for i,v in enumerate(row[-2:]):
                self.minimum[i] = min(self.minimum[i],v)
                self.maximum[i] = max(self.maximum[i],v)
            if name == "ecg":
                v = row[-1]
                diff = v - self.mean
                self.mean += diff/self.n
                self.m2 += diff*(v-self.mean)
                if v > 0.5:
                    self.rising += int(self.polarity == -1)
                    self.polarity = 1
                elif v < -0.5:
                    self.polarity = -1
                self.highs += int(0.85 <= v <= 1.17)
                self.lows += int(-1.17 <= v <= -0.85)

    def summary(self):
        span = (self.end - self.start)/1e6
        return dict(n=self.n, first_us=self.start, last_us=self.end,
                    hz=round((self.n-1)/span,4) if span>0 else None,
                    missing=self.missing, out_of_order=self.out_of_order,
                    time_errors=self.time_errors, long_intervals=self.gaps,
                    crc=self.crc, minimum=self.minimum, maximum=self.maximum)

def evaluate(streams, status, stats, malformed=0, error=None):
    e,p = streams["ecg"],streams["ppg"]
    report = {k:s.summary() for k,s in streams.items()}
    checks = dict(done=status.get("state")=="done" and status.get("error")=="ok" and not error,
                  shutdown=stats.get("shutdown_ok")==1,
                  session=bool(status.get("session")) and status.get("session")==stats.get("session"),
                  packets=malformed==0,
                  hw_counts=all(stats.get(k)==0 for k in
                      ("stale","bad_status","queue_drop","tx_drop","overflow")),
                  optical_irq=stats.get("irq",0)>0 and stats.get("irq_timeout")==0)
    for name,target in (("ecg",500),("ppg",100)):
        d=report[name]
        checks[name+"_sequence"] = (d["n"]>1 and not d["missing"] and not d["time_errors"]
            and not d["out_of_order"] and d["n"]==stats.get(name+"_n")==stats.get(name+"_tx"))
        checks[name+"_crc"] = d["crc"]==stats.get(name+"_crc")
        checks[name+"_rate"] = abs((d["hz"] or 0)/target-1)<=0.05
    if e.n:
        report["ecg"].update(ch2_mean_mv=e.mean,ch2_ac_rms_uv=1000*math.sqrt(max(0,e.m2/e.n)),
                              rising=e.rising)
    mode=status.get("mode")
    checks["config"] = (stats.get("ads_id")==0x73 and stats.get("max_id")==0x15
        and stats.get("resp1")==2 and stats.get("resp2")==3
        and stats.get("rld")== (0 if mode=="selftest" else 44))
    if mode=="short":
        checks["short_noise"] = bool(e.n and abs(e.mean)<=0.5 and 0<report["ecg"]["ch2_ac_rms_uv"]<=10
            and e.maximum[-1]-e.minimum[-1]<=0.08)
    if mode=="selftest":
        span=(e.end-e.start)/1e6
        checks["square_wave"] = (span>=5 and e.highs>0.35*e.n and e.lows>0.35*e.n
            and abs(e.rising-span)<=1+0.1*span)
    warnings=[k for k in ("alc","red_clip","ir_clip","ecg_clip") if stats.get(k)]
    for name in report:
        if report[name]["long_intervals"]: warnings.append(name+"_long_intervals")
    if e.n and p.n:
        lag_start=(p.start-e.start)/1e6
        lag_end=(e.end-p.end)/1e6
        checks["overlap"] = (-0.05 <= lag_start <= 0.5 and abs(lag_end) <= 0.25)
    else:
        checks["overlap"] = False
    if p.n and any(x==y for x,y in zip(p.minimum,p.maximum)): warnings.append("ppg_flat")
    if e.n and e.minimum[-1]==e.maximum[-1]: warnings.append("ecg_flat")
    return dict(streams=report,status=status,device=stats,malformed=malformed,checks=checks,
                error=error,warnings=warnings,engineering_pass=all(checks.values()) and not warnings)
