"""Check independent legacy CSV records against v1 bytes. Not a paired dataset."""
from pathlib import Path
import csv
import sys
import struct
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/"pc"))
from protocol import HEAD, Stream, decode

def check(path):
    with open(path,encoding="utf8") as f:
        rows=list(csv.DictReader(f))
    optical="fifo_read_time_us" in rows[0]
    stream=Stream()
    chunk=4 if optical else 13
    for i in range(0,len(rows),chunk):
        group=rows[i:i+chunk]
        packet=bytearray(HEAD.pack(0x12 if optical else 0x11,len(group),1,i+1))
        expected=[]
        for r in group:
            if optical:
                row=[int(r["sample_index"])+1,int(r["fifo_read_time_us"]),int(r["red"]),int(r["ir"])]
            else:
                row=[int(r["seq"]),int(r["t_us"]),int(r["status_hex"],16),int(r["ch1_raw"]),int(r["ch2_raw"])]
            packet.extend(struct.pack("<Q",row[1]))
            for j,v in enumerate(row[2:]):
                packet.extend(v.to_bytes(3,"big",signed=not optical and j>0))
            expected.append(row)
        _,name,decoded=decode(packet)
        for want,got in zip(expected,decoded):
            if want!=got[:len(want)]: raise ValueError(f"Mismatch at {want[0]}")
        stream.add(name,packet,decoded)
    print(name,stream.summary())

if __name__=="__main__":
    for f in sys.argv[1:]: check(f)
