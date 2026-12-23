#!/usr/bin/env python3
"""Package axiom-run --frames output into a scrubbable AXIOM recording."""
from pathlib import Path
import argparse, json, struct, zlib

def pack(directory, out, cursor, name):
    files=sorted((directory/"frames").glob("*.axm"),key=lambda p:int(p.stem))
    if not files or len(files)>1200: raise ValueError("use 1..1200 checkpoints")
    focus=(directory/(cursor+".axm")).read_bytes() if cursor else files[0].read_bytes()
    chunks=[]
    frame=None
    for i,f in enumerate(files):
        b=f.read_bytes()
        if int(f.stem)!=i or b[:8]!=b"AXMB0001" or zlib.crc32(b[:-4])!=int.from_bytes(b[-4:],"little"):
            raise ValueError(f"Bad checkpoint {i}")
        if b==focus: frame=i
        chunks.append(struct.pack("<I",len(b))+b)
    if frame is None: raise ValueError("focus checkpoint missing")
    meta=json.dumps(dict(name=name,cursor=frame),ensure_ascii=False).encode()
    data=b"AXR1\r\n\x1a\n"+struct.pack("<I",len(meta))+meta+b"".join(chunks)
    if len(data)>64*1024*1024: raise ValueError("use fewer checkpoints")
    out.parent.mkdir(exist_ok=True,parents=True)
    out.write_bytes(data)
    print(out,len(files),"frames, starts at",frame)

if __name__=="__main__":
    p=argparse.ArgumentParser()
    p.add_argument("directory",type=Path)
    p.add_argument("output",type=Path)
    p.add_argument("--focus")
    p.add_argument("--name",default="")
    a=p.parse_args()
    pack(a.directory,a.output,a.focus,a.name)
