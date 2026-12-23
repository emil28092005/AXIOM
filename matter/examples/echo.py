"""Range a rigid disk using only three pressure traces from the engine.

Compare each trace against a reference with no reflector. The measured
volumes and bulk moduli come directly from the independent NPT replicates
combined in isotherm.csv. This is a linear isothermal compression model,
without the shear response of a real crystal.
"""
import argparse
import csv
import math
from pathlib import Path
import sys
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "python"))
from axiom import Wave

STATIONS = [(36, 40), (190, 49), (90, 129)]
RADIUS = 8
DT, DX = .025, .1
PULSE = 3.15
COUNT = 820
MASS = 2*1.00782503223


def arrival(signal):
    limit = max(signal)*.35
    for i in range(1, len(signal)-1):
        a,b,c = signal[i-1:i+2]
        if b>limit and b>a and b>=c:
            return i+1 + .5*(a-c)/(a-2*b+c)
    raise RuntimeError("No echo peak detected")


def locate(ranges):
    # Subtract the first squared distance equation from the other two.
    x0,y0 = STATIONS[0]
    def row(i):
        x,y = STATIONS[i]
        return x-x0, y-y0, .5*(x*x+y*y-x0*x0-y0*y0+ranges[0]**2-ranges[i]**2)
    a,b,u = row(1)
    c,d,v = row(2)
    det = a*d-b*c
    return (u*d-b*v)/det, (a*v-u*c)/det


def run(row, points, out, directory):
    density = MASS*1000/float(row['molar_cm3'])
    modulus = float(row['bulk_modulus_MPa'])
    pressure = float(row['pressure_target_MPa'])
    velocity = math.sqrt(modulus*1e6/density)
    dt = max(.34*1000*DX/velocity,min(DT,.61*1000*DX/velocity))
    with Wave(density, modulus, dx_mm=DX, dt_us=dt) as w:
        scale = w.stats.courant
        print(f"p={pressure:g} MPa    density={density:.2f} kg/m3    B={modulus:.2f} MPa    c={w.stats.speed_m_s:.2f} m/s")
        def receive(source):
            w.reset()
            w.pulse(*source, PULSE)
            return w.advance(COUNT,source)
        blank = [receive(s) for s in STATIONS]
        worst = 0.
        for j,point in enumerate(points):
            w.reset(True)
            w.disk(*point,RADIUS)
            distance, traces = [], []
            for i,station in enumerate(STATIONS):
                delta = [a-b for a,b in zip(receive(station),blank[i])]
                traces.append(delta)
                distance.append(.5*arrival(delta)*scale+RADIUS)
            result = locate(distance)
            error = math.dist(result,point)*DX
            worst = max(worst,error)
            print(f"  ({point[0]*DX:.2f}, {point[1]*DX:.2f}) mm -> "
                  f"({result[0]*DX:.3f}, {result[1]*DX:.3f}) mm    error {error:.4f} mm")
            out.writerow([pressure, *point, *distance, *result, error])
            if j == 0:
                with (directory/f'echo-{pressure:g}.csv').open('w',newline='') as f:
                    data = csv.writer(f,lineterminator='\n')
                    data.writerow(['time_us','A_Pa','B_Pa','C_Pa'])
                    for i,values in enumerate(zip(*traces)):
                        data.writerow([(i+1)*dt,*values])
        return worst


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('isotherm',type=Path)
    parser.add_argument('out',type=Path)
    parser.add_argument('--verify',action='store_true',help='Test nine positions at all available pressures')
    args = parser.parse_args()
    args.out.mkdir(exist_ok=True,parents=True)
    with args.isotherm.open() as f:
        conditions = [r for r in csv.DictReader(f) if int(r['beads'])==256 and float(r['pressure_target_MPa'])>0]
    if not conditions:
        parser.error('No rows at positive pressure and 256 slices')
    targets = [(125, 85)]
    if args.verify:
        targets += [(80,53),(83,96),(76,60),(110,82),(143,52),(145,106),(105,97),(133,68)]
    with (args.out/'locations.csv').open('w',newline='') as fp:
        log=csv.writer(fp,lineterminator='\n')
        log.writerow(['pressure_MPa','target_x','target_y','distance_A','distance_B','distance_C','estimated_x','estimated_y','error_mm'])
        err=max(run(row,targets,log,args.out) for row in conditions)
    print(f'Maximum error for {len(targets)*len(conditions)} measurements: {err:.4f} mm')
    if args.verify and err>.2:
        raise SystemExit(2)
