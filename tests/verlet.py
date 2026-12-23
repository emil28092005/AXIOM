"""Independent reference for a harmonic oscillator and a fixed centre."""
import math
import struct
import subprocess
import sys

codec = struct.Struct("<360d")
with subprocess.Popen([sys.argv[1]], stdin=subprocess.PIPE, stdout=subprocess.PIPE) as proc:
    data = [0.] * 360
    mass = 103.64269652680505
    data[1:3] = [.1, 1.]
    data[8:11] = [1., 0., .8]
    data[19:25] = [2., 1., 1., 2., 3., 4.]
    def half(phase):
        data[0] = phase
        data[16] = -3. * data[10]
        proc.stdin.write(codec.pack(*data))
        proc.stdin.flush()
        data[:] = codec.unpack(proc.stdout.read(codec.size))
        assert data[21:27] == [1., 2., 3., 0., 0., 0.]
        assert abs(data[3] - .5*mass*data[13]**2) < 1.e-13
        assert abs(data[4] - mass*data[13]) < 1.e-13
    for i in range(1500):
        half(1)
        half(2)
        assert abs(data[3] + 1.5 * data[10]**2 - .96) < 7.1e-5
    assert abs(data[10] - .8 * math.cos(150 * math.sqrt(3 / mass))) < .0003
    data[1] *= -1
    for i in range(1500):
        half(1)
        half(2)
    assert abs(data[10] - .8) < 1.e-11 and abs(data[13]) < 1.e-11
    data[2], data[13], data[10] = .8, .2, 0.
    half(1)
    assert abs(data[10]+.016) < 1e-14
    proc.stdin.close()
    assert proc.wait(timeout=2) == 0
print('Verlet • oscillator, constraint, time reversal, dissipation OK')
