"""Direct reader for free-space RPMD trajectories. No native code required."""
from math import dist, fsum, hypot, isfinite
from pathlib import Path
from struct import Struct
from zlib import crc32

from read import CRC, Recording, Sample, check, graph, vectors

HEADER = Struct('<8s4IdQIIQI3d')
PLANE = Struct('<288d')
PERIOD = 10
HERE = Path(__file__).resolve().parent


def centres(rows):
    return [tuple(fsum(v)/len(rows) for v in zip(*group)) for group in zip(*rows)]


class Trajectory:
    def __init__(self, path):
        path = Path(path)
        self.path = path/'motion.axy' if path.is_dir() else path
        check(88 <= self.path.stat().st_size <= 12_000_000, 'Invalid AXY length')
        self.data = self.path.read_bytes()
        (tag, self.crc, self.source_fs, self.p, self.sweeps, self.temperature,
         self.seed, self.fs, self.substeps, self.vseed, self.target, *dv) = HEADER.unpack_from(self.data)
        self.kick = tuple(dv)
        check(tag == b'AXVY0001' and crc32(memoryview(self.data)[:-4]) == CRC.unpack(self.data[-4:])[0],
              'Bad AXY checksum or version')
        check(self.source_fs <= 200_000 and self.source_fs % 20 == 0 and
              self.p in (16,32,64,128,256) and 3 <= self.temperature <= 12 and
              10 <= self.sweeps <= 50_000 and self.sweeps % 10 == 0 and self.seed > 0 and
              10 <= self.fs <= 20_000 and self.fs % PERIOD == 0 and self.substeps in (1,2,4,8) and
              self.vseed > 0 and 1 <= self.target <= 96 and hypot(*dv) <= 3000.0000001,
              'Bad AXY parameters')
        self.count = 1+self.fs//PERIOD
        self.end = HEADER.size+2*PLANE.size*self.count
        check(len(self.data) == self.end+2*PLANE.size*self.p+4, 'Truncated AXY')
        self.positions = [self.plane(self.end, i) for i in range(self.p)]
        self.velocities = [self.plane(self.end, self.p+i) for i in range(self.p)]
        last = self.frame(self.fs)
        for actual, expected in ((self.positions, last.r), (self.velocities, last.v)):
            check(max(map(dist,centres(actual),expected)) < 1.e-7, 'Last frame does not match the final paths')

    def plane(self, offset, i):
        x = PLANE.unpack_from(self.data, offset+i*PLANE.size)
        check(all(isfinite(v) and abs(v) < 600000 for v in x), 'Invalid numeric data in trajectory')
        return vectors(x)

    def frame(self, t):
        check(0 <= t <= self.fs and t % PERIOD == 0, 'Invalid time')
        j = 2*(t//PERIOD)
        return Sample(self.plane(HEADER.size,j), self.plane(HEADER.size,j+1), t, 0., 0.)

    def frames(self):
        for t in range(0,self.fs+1,PERIOD):
            yield self.frame(t)

    def match(self, path=None):
        if path is not None:
            orig = Recording(path)
            check(CRC.unpack(orig.blob[-4:])[0] == self.crc and orig.fs >= self.source_fs,
                  'Исходная запись AXU не соответствует этой траектории')
            return orig
        # The AXY identifies its source by the AXU checksum, not a local ID.
        for folder in (*self.path.parents[:3], HERE/'data'):
            if not folder.is_dir():
                continue
            for name in ('source.axu', 'vacuum.axu', 'demo-cool.axu', '5009-cool.axu', '5011-cool.axu'):
                candidate = folder/name
                if candidate.is_file() and 4 <= candidate.stat().st_size <= 48000000:
                    with candidate.open('rb') as stream:
                        stream.seek(-4, 2)
                        if CRC.unpack(stream.read())[0] == self.crc:
                            return self.match(candidate)
        raise ValueError('Укажите исходную запись через --packet ФАЙЛ.axu для проверки номеров зарядов')


def movie(source, packet=None):
    """Export centroid translations without fitting, rescaling or folding."""
    track = Trajectory(source)
    raw = track.match(packet)
    tags = [dict(molecule=i+1,source=1+i//32,cell=1+i//4,seed=str(raw.seeds[i//4]),
                 protons=list(raw.p[2*i:2*i+2]),electrons=list(raw.e[2*i:2*i+2]),
                 targeted=bool(i+1==track.target and hypot(*track.kick)>0)) for i in range(96)]
    times, positions, groups, gaps = [], [], [], []
    for frame in track.frames():
        times.append(frame.t)
        positions.append(frame.r)
        groups.append(graph(frame.r)[0])
        gaps.append(frame.nearest(track.target))
    info = dict(model='Silvera-Goldman / free RPMD',representation='free_path_centroids',
                colors='targeted',slices=track.p,temperature_K=track.temperature,
                sweeps=track.sweeps,substeps=track.substeps,record_every_fs=PERIOD,
                source_crc32=f'{track.crc:08x}',source_frame_fs=track.source_fs,
                thermal_seed=str(track.seed),velocity_seed=str(track.vseed),
                marker=track.target,delta_m_s=track.kick,nearest_A=gaps,
                largest_group=groups,neighbor_A=5.5)
    return times, positions, tags, info
