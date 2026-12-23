"""Build the common C2 tensor quintic interpolation for Rattle and Rust.

At each node, store r**q times the q-th derivative in each coordinate for
q in (0,1,2). Seven actual radii are used in each local differentiation.
"""
from argparse import ArgumentParser
import csv
from math import exp, fsum, isfinite
from pathlib import Path
import struct

N=97
RECORDS=4*N+9*N*N
HERE=Path(__file__).resolve().parent
EV=27.211386245988
RADII=tuple(.25*exp(j*.035) for j in range(N))
BASES=('cc-pvdz','cc-pvtz')


def check(ok,what):
    if not ok:
        raise ValueError(what)


def stencil(i):
    # Lagrange polynomials in a dimensionless relative displacement.
    left=min(max(i-3,0),N-7)
    ids=range(left,left+7)
    t=[(RADII[j]-RADII[i])/RADII[i] for j in ids]
    weights=[]
    for j,x in enumerate(t):
        a,b,c=1.,0.,0.
        for k,y in enumerate(t):
            if k!=j:
                a,b,c=-y*a/(x-y),(a-y*b)/(x-y),(b-y*c)/(x-y)
        weights.append((a,b,2*c))
    return ids,weights


FILTERS=list(map(stencil,range(N)))


def smooth(values):
    out=[]
    for i,(ids,s) in enumerate(FILTERS):
        # Remove the constant part before evaluating differences.
        d=[fsum(w[q]*(values[j]-values[i]) for j,w in zip(ids,s,strict=True)) for q in (1,2)]
        out.append((values[i],*d))
    return out


def load(path):
    check(path.stat().st_size<4_000_000,'Invalid CSV length')
    entries=set()
    two=[None]*N
    three=[[None]*N for _ in range(N)]
    with path.open() as stream:
        read=csv.DictReader(stream)
        first=next(read)
        atom=float(first['total_Ha'])
        check(int(first['i'])==int(first['j'])==-1 and -.501<atom<-.498,'Atom energy')
        for d in read:
            i,j=int(d['i']),int(d['j'])
            check(0<=i<N and (j==-1 or i<=j<N) and (i,j) not in entries,'Invalid or repeated geometry')
            check(abs(float(d['left_A'])-RADII[i])<1.e-13 and
                  (j<0 or abs(float(d['right_A'])-RADII[j])<1.e-13),'Grid radii')
            entries.add((i,j))
            check(abs(float(d['S2'])-(.75 if j>=0 else 0))<1.e-6 and
                  0<=float(d['max_overlap_error'])<1.e-6,'Spin or basis mismatch')
            e=float(d['V_eV'])
            check(-6<e<60 and abs(e-EV*(float(d['total_Ha'])-atom*(2+int(j>=0))))<1.e-10,
                  'Wrong dissociation limit')
            if j<0:two[i]=e
            else:three[i][j]=three[j][i]=e
    check(len(entries)==N+N*(N+1)//2,'Missing configurations')
    return atom,two,three


def coefficients(two,three):
    # D(ax,ay) is symmetrized with D(ay,ax) to remove directional
    # round-off in mixed derivative evaluation.
    out=list(RADII)
    out.extend(i for row in smooth(two) for i in row)
    y=[smooth(row) for row in three]
    planes=[[smooth([row[j][a] for row in y]) for j in range(N)] for a in range(3)]
    for i in range(N):
        for j in range(N):
            for a in range(3):
                for b in range(3):
                    out.append(.5*(planes[b][j][i][a]+planes[a][i][j][b]))
    check(len(out)==RECORDS and all(isfinite(x) and abs(x)<1.e5 for x in out),'Invalid interpolation')
    return struct.pack(f'<{RECORDS}d',*out)


def create(source):
    atom,two,three=load(source)
    return coefficients(two,three)


if __name__=='__main__':
    parser=ArgumentParser(description=__doc__)
    parser.add_argument('source',type=Path)
    parser.add_argument('output',type=Path)
    parser.add_argument('--check',action='store_true')
    args=parser.parse_args()
    buf=create(args.source)
    if args.check:
        check(buf==args.output.read_bytes(),'Unexpected spline coefficients')
    else:
        args.output.write_bytes(buf)
    print(N,'knots per dimension.',len(buf),'bytes')
