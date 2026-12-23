"""AXIOM 1.0 – Python 3 binding to the same shared object used by the game.

Set AXIOM_LIBRARY to an absolute path when using a custom build. A single
World belongs to one thread. Use separate worlds for independent experiments.
"""
import ctypes as C
from enum import IntEnum
import json
import os
from pathlib import Path
import struct
import tempfile


class Material(IntEnum):
    ARGON, WATER, SILICON, HYDROGEN = range(4)


class Layout(IntEnum):
    CLOUD, CRYSTAL, DROPS, BULK, EMPTY = range(5)


class Tool(IntEnum):
    HEAT, COOL, PUSH, ATTRACT, REPEL, ERASE, ADD = range(7)


WALLS, PERIODIC = range(2)
u32, u64, real = C.c_uint32, C.c_uint64, C.c_double
ptr, size = C.c_void_p, C.c_size_t
P = C.POINTER


def fields(t, names):
    return [(word, t) for word in names.split()]


class Vec(C.Structure):
    _fields_ = fields(real, 'x y z')

    def __iter__(self):
        return iter((self.x, self.y, self.z))


class Config(C.Structure):
    _fields_ = (fields(u32, 'material boundary layout count') + fields(u64, 'seed')
                + fields(real, 'box temperature tau step mass'))


class Body(C.Structure):
    _fields_ = (fields(Vec, 'position velocity force') + fields(u32, 'id neighbors ordered dense')
                + fields(real, 'order'))


class Pair(C.Structure):
    _fields_ = fields(u32, 'first second bound') + fields(real, 'distance singlet')


class Stats(C.Structure):
    _fields_ = (fields(u64, 'steps') + fields(u32, 'count dense ordered largest second domains')
                + fields(real, 'time temperature kinetic potential pressure_mpa density_g_cm3 '
                             'order coordination heat work') + fields(Vec, 'momentum'))

    @property
    def balance(self):
        return self.kinetic + self.potential - self.heat - self.work


class Brush(C.Structure):
    _fields_ = fields(u32, 'tool') + fields(Vec, 'center direction') + fields(real, 'radius amount')


class Radiation(C.Structure):
    _fields_ = fields(real, 'temperature density_cm3 energy_eV flux_cm2_s')


class Rates(C.Structure):
    _fields_ = fields(real, 'alpha_cm3_s sigma_cm2 captures_s ionizations_s')


class Transition(C.Structure):
    _fields_ = (fields(u32, 'emission proton electron') +
                fields(real, 'wait_s kinetic_eV photon_eV wavelength_nm'))


class _Inventory(C.Structure):
    _fields_ = (fields(u64, 'random emitted absorbed') + fields(u32, 'total atoms')
                + [('occupant', u32 * 8)] + fields(real, 'time_s radiated_eV kinetic_draw_eV'))


class _Projector(C.Structure):
    _fields_ = fields(u32, 'molecules population') + fields(u64, 'seed') + fields(real, 'tau')


class Pose(C.Structure):
    _fields_ = [('centre', Vec * 4)]


class Estimate(C.Structure):
    _fields_ = (fields(u32, 'blocks warmup measured snapshots') + [('proton', u32 * 8)]
                + fields(real, 'block_K mean_K sem_K accepted mean_distance') + [('example', Pose)])


class WaveConfig(C.Structure):
    _fields_ = fields(u32, 'width height sponge') + fields(real, 'dx_mm dt_us density_kg_m3 bulk_MPa')


class WaveStats(C.Structure):
    _fields_ = fields(u64, 'steps') + fields(real, 'time_us speed_m_s courant energy_J_m')


class CryoConfig(C.Structure):
    _fields_ = fields(u32, 'beads fcc') + fields(u64, 'seed') + fields(real, 'density temperature')


class VolumeStats(C.Structure):
    _fields_ = fields(u32, 'accepted limited') + fields(real, 'mean_volume_A3 variance_volume_A6')


class Sample(C.Structure):
    _fields_ = (fields(u64, 'sweeps') + fields(u32, 'beads traced')
                + fields(real, 'box temperature kinetic_K potential_K pressure_MPa thermo_K '
                                'radius_A bragg moves bridges')
                + [('proton', u32 * 64), ('electron', u32 * 64),
                   ('centroid', Vec * 32), ('bead', Vec * 32), ('rdf', real * 72), ('q6', real)])

    @property
    def energy_K(self):
        return self.kinetic_K + self.potential_K


def _library():
    if os.getenv('AXIOM_LIBRARY'):
        return C.CDLL(os.environ['AXIOM_LIBRARY'])
    here = Path(__file__).resolve().parent
    for folder in (here, here.parent / 'lib', here.parent / 'bin', here.parents[1] / 'bin'):
        so = folder / 'libaxiom_matter.so'
        if so.is_file():
            return C.CDLL(str(so))
    return C.CDLL('libaxiom_matter.so')


_lib = _library()


def _bind(name, *args, result=C.c_int):
    fn = getattr(_lib, 'ax_' + name)
    fn.argtypes = args
    fn.restype = result
    return fn


if _bind('version', result=u32)() != 1:
    raise RuntimeError('Incompatible AXIOM ABI')
_error = _bind('error', result=C.c_char_p)
_defaults = _bind('defaults', u32, u32, u32, P(Config))
_create = _bind('create', P(Config), result=ptr)
_destroy = _bind('destroy', ptr, result=None)
_config = _bind('configuration', ptr, P(Config))
_bath = _bind('bath', ptr, real, real)
_box = _bind('box', ptr, real, u32, C.c_int)
_apply = _bind('apply', ptr, P(Brush), P(u32))
_step = _bind('step', ptr, u32)
_stats = _bind('observe', ptr, P(Stats))
_read = _bind('read', ptr, P(Body), u32)
_patch = _bind('update', ptr, P(Body), u32)
_replace = _bind('replace', ptr, P(Body), u32)
_pairs = _bind('pairs', ptr, P(Pair), u32, P(u32))
_rdf = _bind('rdf', ptr, real, P(real), u32)
_save_size = _bind('save_size', ptr, result=size)
_save = _bind('save', ptr, ptr, size)
_restore = _bind('restore', ptr, ptr, size)
_new_gas = _bind('plasma_begin', P(_Inventory), u32, u64)
_rates = _bind('plasma_rates', P(_Inventory), P(Radiation), P(Rates))
_event = _bind('plasma_event', P(_Inventory), P(Radiation), P(Transition))
_confine = _bind('confine', P(_Inventory), P(Config), result=ptr)
_cluster = _bind('cluster_create', P(_Projector), ptr, result=ptr)
_release = _bind('cluster_destroy', ptr, result=None)
_run = _bind('cluster_run', ptr, u32)
_estimate = _bind('cluster_observe', ptr, P(Estimate))
_distribution = _bind('cluster_distances', ptr, P(real), u32)


_bulk = _bind('cryo_create', P(CryoConfig), P(ptr), P(_Inventory), result=ptr)
_bulk_free = _bind('cryo_destroy', ptr, result=None)
_bulk_cfg = _bind('cryo_configuration', ptr, P(CryoConfig))
_bulk_size = _bind('cryo_save_size', ptr, result=size)
_bulk_save = _bind('cryo_save', ptr, ptr, size)
_bulk_load = _bind('cryo_load', ptr, size, result=ptr)
_bulk_bath = _bind('cryo_bath', ptr, real)
_bulk_steps = _bind('cryo_run', ptr, u32)
_bulk_isobaric = _bind('cryo_isobaric', ptr, u32, real, real, P(VolumeStats))
_bulk_reseed = _bind('cryo_reseed', ptr, u64)
_bulk_refine = _bind('cryo_refine', ptr)
_bulk_state = _bind('cryo_observe', ptr, P(Sample))
_bulk_scatter = _bind('cryo_scatter', ptr, P(Vec), P(real), u32)
_bulk_read = _bind('cryo_read', ptr, P(Vec), u32)
_wave_create = _bind('wave_create', P(WaveConfig), result=ptr)
_wave_free = _bind('wave_destroy', ptr, result=None)
_wave_reset = _bind('wave_reset', ptr, C.c_int)
_wave_disk = _bind('wave_disk', ptr, real, real, real, C.c_int)
_wave_pulse = _bind('wave_pulse', ptr, real, real, real, real)
_wave_observe = _bind('wave_observe', ptr, P(WaveStats))
_wave_advance = _bind('wave_advance', ptr, u32, u32, u32, P(real), u32)
_wave_read = _bind('wave_read', ptr, P(real), P(C.c_uint8), u32)


class AxiomError(RuntimeError):
    def __init__(self, status):
        self.status = status
        super().__init__(_error().decode('utf-8'))


def _check(status):
    if status:
        raise AxiomError(status)


def _unsigned(value, maximum=2**32-1):
    if not isinstance(value, int) or value < 0 or value > maximum:
        raise ValueError(f'Expected an integer in [0,{maximum}]')
    return value


def defaults(material=Material.ARGON, layout=Layout.CLOUD, count=216, **parameters):
    """Make a starting configuration with optional named overrides."""
    config = Config()
    _check(_defaults(_unsigned(material), _unsigned(layout), _unsigned(count), config))
    for k, v in parameters.items():
        if k not in ('seed', 'boundary', 'box', 'temperature', 'tau', 'step', 'mass'):
            raise TypeError(f'Unknown parameter {k}')
        if k == 'seed':
            _unsigned(v, 2**64-1)
        if k == 'boundary':
            _unsigned(v, 1)
        setattr(config, k, v)
    return config


class _Handle:
    _value = None

    def close(self):
        if self._value is not None:
            self._free(self._value)
            self._value = None

    def __del__(self):
        self.close()

    def __enter__(self):
        if not self._value:
            raise RuntimeError('The object is closed')
        return self

    def __exit__(self, *exc):
        self.close()

    def _own(self, value):
        if value is None:
            raise AxiomError(None)
        self._value = value
        return self

    @property
    def _ptr(self):
        if not self._value:
            raise RuntimeError('The object is closed')
        return self._value

class Wave(_Handle):
    """Staggered 2D acoustic grid. Coordinates and radii are in cells."""

    _free = staticmethod(_wave_free)

    def __init__(self, density_kg_m3, bulk_MPa, width=224, height=160, sponge=16,
                 dx_mm=.1, dt_us=.025):
        cfg = WaveConfig(_unsigned(width), _unsigned(height), _unsigned(sponge),
                         dx_mm, dt_us, density_kg_m3, bulk_MPa)
        self._own(_wave_create(cfg))
        self._count = width*height

    @property
    def stats(self):
        value = WaveStats()
        _check(_wave_observe(self._ptr, value))
        return value

    def reset(self, clear_walls=False):
        _check(_wave_reset(self._ptr, _unsigned(clear_walls, 1)))

    def disk(self, x, y, radius, solid=True):
        _check(_wave_disk(self._ptr, x, y, radius, _unsigned(solid, 1)))

    def pulse(self, x, y, sigma=2.5, pressure_Pa=5000.):
        _check(_wave_pulse(self._ptr, x, y, sigma, pressure_Pa))

    def advance(self, steps, receiver=None):
        n = _unsigned(steps, 100000)
        if receiver is None:
            _check(_wave_advance(self._ptr, n, 0, 0, None, 0))
            return
        x, y = receiver
        samples = (real * n)()
        _check(_wave_advance(self._ptr, n, _unsigned(x), _unsigned(y), samples, n))
        return samples

    def field(self):
        p = (real * self._count)()
        mask = (C.c_uint8 * self._count)()
        _check(_wave_read(self._ptr, p, mask, self._count))
        return p, mask


class World(_Handle):
    """One material, full native precision, no graphics or external Python packages."""

    _free = staticmethod(_destroy)

    def __init__(self, config=None):
        self._own(_create(config if config is not None else defaults()))

    @property
    def config(self):
        result = Config()
        _check(_config(self._ptr, result))
        return result

    @property
    def stats(self):
        result = Stats()
        _check(_stats(self._ptr, result))
        return result

    def step(self, n=1):
        _check(_step(self._ptr, _unsigned(n, 1000000)))

    def bath(self, target, tau=0):
        """Set K and fs. tau=0 switches off the thermostat."""
        _check(_bath(self._ptr, target, tau))

    def resize(self, length, boundary=WALLS, scale=True):
        _check(_box(self._ptr, length, _unsigned(boundary, 1), int(bool(scale))))

    def brush(self, tool, center, radius, amount, direction=(0, 0, 0)):
        cmd = Brush(_unsigned(tool), Vec(*center), Vec(*direction), radius, amount)
        count = u32()
        _check(_apply(self._ptr, cmd, count))
        return count.value

    def bodies(self):
        """Return a detached, writable array. Use update() to apply edits."""
        n = self.config.count
        bodies = (Body * n)()
        _check(_read(self._ptr, bodies, n))
        return bodies

    def update(self, bodies):
        values = list(bodies)
        _check(_patch(self._ptr, (Body * len(values))(*values), len(values)))

    def replace(self, bodies):
        """Start over at t=0 from these positions and velocities."""
        values = list(bodies)
        _check(_replace(self._ptr, (Body * len(values))(*values), len(values)))

    def pairs(self, bound_only=True):
        result = (Pair * 28)()
        count = u32()
        _check(_pairs(self._ptr, result, len(result), count))
        return [v for v in result[:count.value] if v.bound or not bound_only]

    def rdf(self, bins=128, radius=None):
        """Yield (r, g) pairs. Normalization uses the whole box volume."""
        bins = _unsigned(bins, 16384)
        if radius is None:
            radius = self.config.box / 2
        g = (real * bins)()
        _check(_rdf(self._ptr, radius, g, bins))
        return [((i+.5)*radius/bins, v) for i, v in enumerate(g)]

    def checkpoint(self):
        capacity = _save_size(self._ptr)
        buf = C.create_string_buffer(capacity)
        _check(_save(self._ptr, buf, capacity))
        return buf.raw

    def restore(self, data):
        data = bytes(data)
        _check(_restore(self._ptr, data, len(data)))

    @classmethod
    def load(cls, path):
        with open(path, 'rb') as f:
            data = f.read(120 + 52*16384 + 1)
        w = cls(defaults(Material.ARGON, Layout.EMPTY, 0))
        w.restore(data)
        return w

    def save(self, path):
        _atomic(path, [self.checkpoint()])

    def ground(self, population=384, seed=971, tau=.0004):
        return Ground(self.config.count // 2, self, population, seed, tau)


class Plasma:
    """Well-mixed ion inventory. Time in seconds, density in cm^-3."""

    def __init__(self, count=8, seed=31):
        self.state = _Inventory()
        _check(_new_gas(self.state, _unsigned(count, 8), _unsigned(seed, 2**64-1)))
        self.light = Radiation(10000, 1e11, 18, 0)

    @property
    def rates(self):
        r = Rates()
        _check(_rates(self.state, self.light, r))
        return r

    def event(self):
        """Return one radiative transition or None if no event is possible."""
        t = Transition()
        status = _event(self.state, self.light, t)
        if status == 6:
            return None
        _check(status)
        return t

    def confine(self, seed=1753, temperature=410):
        c = defaults(Material.HYDROGEN, Layout.CLOUD, self.state.total,
                     seed=seed, temperature=temperature)
        c.box *= .88
        return World.__new__(World)._own(_confine(self.state, c))


class Ground(_Handle):
    """Equilibrium projector. Each block contains 512 imaginary-time steps."""

    _free = staticmethod(_release)

    def __init__(self, molecules=4, world=None, population=384, seed=971, tau=.0004):
        config = _Projector(_unsigned(molecules, 4), _unsigned(population, 4096),
                            _unsigned(seed, 2**64-1), tau)
        self._own(_cluster(config, world._ptr if world is not None else None))

    def run(self, blocks=1):
        if blocks:
            _check(_run(self._ptr, _unsigned(blocks, 1024)))
        result = Estimate()
        _check(_estimate(self._ptr, result))
        return result

    def distances(self):
        out = (real * 180)()
        _check(_distribution(self._ptr, out, len(out)))
        return list(out)


class Cryo(_Handle):
    """32 para-H2 molecules in a periodic cube. Sweeps do not denote real time."""

    _free = staticmethod(_bulk_free)

    def __init__(self, temperature=4.2, beads=64, density=.0261, seed=31, fcc=False,
                 worlds=None, plasma=None):
        config = CryoConfig(_unsigned(beads, 256), _unsigned(fcc, 1),
                            _unsigned(seed, 2**64-1), density, temperature)
        cells = inventory = None
        if worlds is not None:
            if len(worlds) != 8:
                raise ValueError('Provide exactly eight worlds')
            cells = (ptr * 8)(*(w._ptr for w in worlds))
        if plasma is not None:
            if len(plasma) != 8:
                raise ValueError('Supply eight inventories')
            inventory = (_Inventory * 8)(*(g.state for g in plasma))
        self._own(_bulk(config, cells, inventory))
        self._beads = beads

    @property
    def config(self):
        cfg = CryoConfig()
        _check(_bulk_cfg(self._ptr, cfg))
        return cfg

    def checkpoint(self):
        capacity = _bulk_size(self._ptr)
        buf = C.create_string_buffer(capacity)
        _check(_bulk_save(self._ptr, buf, capacity))
        return buf.raw

    def save(self, path):
        _atomic(path, [self.checkpoint()])

    @classmethod
    def from_checkpoint(cls, data):
        data = bytes(data)
        obj = cls.__new__(cls)._own(_bulk_load(data, len(data)))
        obj._beads = obj.config.beads
        return obj

    @classmethod
    def load(cls, path):
        with open(path, 'rb') as f:
            return cls.from_checkpoint(f.read(604+768*256+1))

    def bath(self, kelvin):
        _check(_bulk_bath(self._ptr, kelvin))

    def step(self, sweeps=1):
        _check(_bulk_steps(self._ptr, _unsigned(sweeps, 100000)))

    @property
    def sample(self):
        out = Sample()
        _check(_bulk_state(self._ptr, out))
        return out

    def isobaric(self, sweeps, pressure=.101325, width=.04):
        """Fixed external pressure (MPa), with a move in log(V) after each sweep."""
        stats = VolumeStats()
        _check(_bulk_isobaric(self._ptr, _unsigned(sweeps, 100000), pressure, width, stats))
        return stats

    def reseed(self, seed):
        """Start a fresh random stream from the current configuration."""
        _check(_bulk_reseed(self._ptr, _unsigned(seed, 2**64-1)))

    def scatter(self, wave):
        """Normalized, slice-averaged intensities at wave vectors in 2*pi/L units."""
        vectors = [Vec(*v) for v in wave]
        n = _unsigned(len(vectors), 65536)
        out = (real * n)()
        _check(_bulk_scatter(self._ptr, (Vec * n)(*vectors), out, n))
        return list(out)

    def refine(self):
        """Double the bead count and reset the sweep counter. Re-equilibrate before measuring."""
        _check(_bulk_refine(self._ptr))
        self._beads *= 2

    def paths(self):
        """One unwrapped path per molecule. All lengths are in Angstrom."""
        points = (Vec * (32*self._beads))()
        _check(_bulk_read(self._ptr, points, len(points)))
        return [points[i:i+self._beads] for i in range(0, len(points), self._beads)]


def _atomic(path, chunks):
    path = Path(path)
    name = None
    try:
        with tempfile.NamedTemporaryFile(dir=path.parent, delete=False) as f:
            name = f.name
            for chunk in chunks:
                f.write(chunk)
        os.replace(name, path)
        name = None
    finally:
        if name is not None:
            os.unlink(name)


class MotionFrame(C.Structure):
    """One classical frame. Total energies and work in eV."""
    _fields_ = (fields(u64, 'steps')
                + fields(real, 'time box temperature kinetic potential heat work closest q6')
                + [('momentum', Vec), ('proton', u32 * 64), ('electron', u32 * 64)]
                + fields(Vec * 32, 'position velocity force'))

    @property
    def balance(self):
        return self.kinetic + self.potential - self.heat - self.work


_join = _bind('motion_join', P(ptr), P(_Inventory), real, result=ptr)
_launch = _bind('motion_launch', ptr, real, u64, result=ptr)
_motion_free = _bind('motion_destroy', ptr, result=None)
_motion_read = _bind('motion_read', ptr, P(MotionFrame))
_motion_run = _bind('motion_run', ptr, u32, real, real, real)
_motion_box = _bind('motion_box', ptr, real)
_motion_kick = _bind('motion_kick', ptr, u32, Vec)
_project = _bind('motion_project', ptr, u32, real, u64, result=ptr)


class Motion(_Handle):
    """Classical trajectories of 32 H2 molecular centres with periodic boundaries."""
    _free = staticmethod(_motion_free)

    def __init__(self, worlds, plasma=None, gap=2.4):
        if len(worlds)!=8 or (plasma is not None and len(plasma)!=8):
            raise ValueError('Provide exactly eight cells')
        cells=(ptr*8)(*(w._ptr for w in worlds))
        inventories=None if plasma is None else (_Inventory*8)(*(g.state for g in plasma))
        self._own(_join(cells,inventories,gap))

    @classmethod
    def launch(cls, sample, temperature=60, seed=975):
        """Use the quantum centroids with new classical thermal velocities."""
        return cls.__new__(cls)._own(_launch(sample._ptr, temperature, _unsigned(seed,2**64-1)))

    @property
    def frame(self):
        s=MotionFrame()
        _check(_motion_read(self._ptr,s))
        return s

    def step(self, steps=1, dt=.25, temperature=0, tau=0):
        """Velocity Verlet at dt fs. Positive tau enables a relaxation bath."""
        _check(_motion_run(self._ptr, _unsigned(steps,100000), dt, temperature, tau))

    def resize(self, box):
        _check(_motion_box(self._ptr,box))

    def kick(self, molecule, velocity):
        x,y,z=velocity
        _check(_motion_kick(self._ptr, _unsigned(molecule,32), Vec(x,y,z)))

    def checkpoint(self):
        size_of=_bind('motion_save_size',ptr,result=size)
        save_motion=_bind('motion_save',ptr,ptr,size)
        n=size_of(self._ptr)
        buf=C.create_string_buffer(n)
        _check(save_motion(self._ptr,buf,n))
        return buf.raw

    @classmethod
    def from_checkpoint(cls, data):
        data=bytes(data)
        load_motion=_bind('motion_load',ptr,size,result=ptr)
        return cls.__new__(cls)._own(load_motion(data,len(data)))

    @classmethod
    def load(cls, path):
        with open(path,'rb') as fp:
            return cls.from_checkpoint(fp.read(2101))

    def save(self, path):
        _atomic(path,[self.checkpoint()])

    def project(self, beads=16, temperature=60, seed=31):
        """Each initial imaginary-time slice starts at these 32 positions."""
        point=_project(self._ptr, _unsigned(beads,256), temperature, _unsigned(seed,2**64-1))
        q=Cryo.__new__(Cryo)._own(point)
        q._beads=beads
        return q


class Recording:
    """Capture a native AXR1 timeline that can be continued from the UI."""

    def __init__(self, name):
        self.name = str(name)[:64]
        self._frames = []
        self._material = None
        self._size = 0
        self._time = 0

    def __len__(self):
        return len(self._frames)

    def append(self, world):
        material, time = world.config.material, world.stats.time
        if self._material not in (None, material) or self._time > time:
            raise ValueError('A movie requires one material and nondecreasing times')
        data = world.checkpoint()
        if self._size + len(data) + 4 > 63*1024**2 or len(self) >= 1200:
            raise ValueError('Recording limit reached. Save and start a new one.')
        self._frames.append(data)
        self._material, self._time = material, time
        self._size += len(data) + 4

    def decimate(self):
        """Keep frame indices 0, 2, 4, ... before continuing a long recording."""
        self._frames=self._frames[::2]
        self._size=sum(len(frame)+4 for frame in self._frames)

    def save(self, path, cursor=-1, view=None):
        if not -len(self) <= cursor < len(self):
            raise IndexError('Invalid playback cursor or empty recording')
        info = json.dumps(dict(name=self.name, cursor=cursor % len(self), view=view or {}),
                          ensure_ascii=False, allow_nan=False).encode('utf-8')
        if len(info) > 16384:
            raise ValueError('Oversized camera settings')
        def chunks():
            yield b'AXR1\r\n\x1a\n'
            for data in [info] + self._frames:
                yield struct.pack('<I', len(data))
                yield data
        _atomic(path, chunks())
