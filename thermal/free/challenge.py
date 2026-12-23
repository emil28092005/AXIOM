"""Reproduce the ejection challenge without rendering, at user-selected speeds."""
from argparse import ArgumentParser
from math import dist
from pathlib import Path
import csv
import sys
from vacuum96 import HERE,World


def play(s,speed):
    s.trim(10000)
    f=s.frame()
    k=f.outer
    s.kick(k,f.radial(k,speed))
    s.advance(6000)
    y=s.frame()
    gap=min(dist(p,y.position[k-1]) for j,p in enumerate(y.position,1) if j!=k)
    return k,y.largest,gap,y.work_K,int(y.largest==95 and gap>=10.)


def main():
    parser=ArgumentParser(description=__doc__)
    parser.add_argument('--data',type=Path,default=HERE/'data')
    parser.add_argument('--speed',nargs='+',type=int,default=[500,800,1200])
    args=parser.parse_args()
    out=csv.writer(sys.stdout,lineterminator='\n')
    out.writerow(['sample','speed_m_s','target','largest','nearest_A','work_K','ejected'])
    for name in ('demo','5009','5011'):
        with World(args.data/(name+'-cool.axu')) as s:
            for speed in args.speed:
                out.writerow([name,speed,*play(s,speed)])
                sys.stdout.flush()


if __name__=='__main__':
    main()
