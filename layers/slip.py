"""Python interface to libaxiom96. Each frame stores 10 fs of progress.

Use a separate world per thread. Frame copies own all numeric data.
Set AXIOM_96_LIBRARY to override the bundled shared library.
"""
import ctypes as C
import os
from pathlib import Path

U, D, I = C.c_uint32, C.c_double, C.c_int32


class Vector(C.Structure):
    _fields_ = [(k, D) for k in ('x', 'y', 'z')]

    def __iter__(self):
        return iter((self.x, self.y, self.z))


class Origin(C.Structure):
    _fields_ = [('box', Vector), ('proton', U*192), ('electron', U*192), ('layer', U*96),
                ('seed', C.c_uint64)]


class Frame(C.Structure):
    _fields_ = ([('time_fs', U), ('elapsed_fs', U), ('layer', U), ('angle_deg', I),
                 ('strength', U), ('hcp', U), ('fcc', U), ('refinement', U),
                 ('sequence', C.c_char*8)] +
                [(k, D) for k in ('temperature_K kinetic_eV potential_eV trap_eV work_eV '
                                  'heat_eV drift_eV dx_A dy_A goal_x_A goal_y_A').split()] +
                [('position', Vector*96), ('velocity', Vector*96)])

    @property
    def pattern(self):
        return self.sequence.decode('ascii')


def load():
    filename = os.getenv('AXIOM_96_LIBRARY')
    if filename:
        return C.CDLL(filename)
    base = Path(__file__).resolve().parents[1]
    for folder in ('bin', 'lib'):
        path = base/folder/'libaxiom96.so'
        if path.is_file():
            return C.CDLL(str(path))
    return C.CDLL('libaxiom96.so')


lib = load()
P, S = C.c_void_p, C.c_char_p
lib.ax96_open.argtypes = [S, C.c_uint64]
lib.ax96_open.restype = P
lib.ax96_close.argtypes = [P]
lib.ax96_close.restype = None
lib.ax96_error.argtypes = []
lib.ax96_error.restype = S
for function, types in (
    ('settings', [C.POINTER(C.c_int)]*3),
    ('info', [C.POINTER(Origin)]), ('push', [I, I, I]), ('remaining', []), ('length', []),
    ('read', [I, C.POINTER(Frame)]), ('steps', [I]), ('refined_steps', [I, I]), ('undo', []),
    ('save', [S]), ('load', [S]), ('branch', [S])):
    func = getattr(lib, 'ax96_'+function)
    func.argtypes = [P, *types]
    func.restype = I


def checked(code):
    if code < 0:
        raise ValueError(lib.ax96_error().decode('utf-8', 'replace'))
    return code


def path_arg(path):
    value = os.fsencode(path)
    if not value or b'\x00' in value:
        raise ValueError('Invalid file path')
    return value


class Drive:
    def __init__(self, path, seed=0):
        self._world = None
        if not isinstance(seed, int) or not 0 <= seed < 2**64:
            raise ValueError('Use an unsigned 64-bit seed')
        self._world = lib.ax96_open(path_arg(path), seed)
        if not self._world:
            checked(-1)

    @property
    def ptr(self):
        if not self._world:
            raise ValueError('Closed simulation')
        return self._world

    def close(self):
        if self._world:
            lib.ax96_close(self._world)
            self._world = None

    def __enter__(self):
        return self

    def __exit__(self, *_):
        self.close()

    def __del__(self):
        self.close()

    @property
    def origin(self):
        src = Origin()
        checked(lib.ax96_info(self.ptr, C.byref(src)))
        return src

    def __len__(self):
        return checked(lib.ax96_length(self.ptr))

    def __getitem__(self, frame):
        if frame < 0:
            frame += len(self)
        if not 0 <= frame < len(self):
            raise IndexError(frame)
        out = Frame()
        checked(lib.ax96_read(self.ptr, frame, C.byref(out)))
        return out

    @property
    def settings(self):
        params = [C.c_int() for _ in range(3)]
        checked(lib.ax96_settings(self.ptr, *map(C.byref, params)))
        return tuple(v.value for v in params)

    @property
    def remaining(self):
        return checked(lib.ax96_remaining(self.ptr))

    def push(self, layer, angle, strength=3):
        if layer not in range(1, 7) or angle not in range(-90, 211, 60) or strength not in range(1, 4):
            raise ValueError('Choose layer 1–6, angle −90, −30, 30, 90, 150 or 210, strength 1–3')
        checked(lib.ax96_push(self.ptr, layer, angle, strength))

    def step(self, ticks=1, refinement=0):
        if refinement not in (0, 1, 2) or not 0 <= ticks < 2**31:
            raise ValueError('Invalid tick count or integration refinement')
        checked(lib.ax96_refined_steps(self.ptr, ticks, refinement))
        return self[-1]

    def undo(self):
        checked(lib.ax96_undo(self.ptr))

    def save(self, file):
        checked(lib.ax96_save(self.ptr, path_arg(file)))

    def restore(self, file):
        checked(lib.ax96_load(self.ptr, path_arg(file)))

    def branch(self, folder):
        checked(lib.ax96_branch(self.ptr, path_arg(folder)))
