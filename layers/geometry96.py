"""Indexed spheres and sampled translation tracks for AXIOM's glTF 2.0 export."""
import json
import math
import struct

from inspect96 import check

# Rotation around the X axis, not a reflection. Scene coordinates are metres.
def to_scene(point, scale):
    x, y, z = point
    return (x*scale, z*scale, -y*scale)


def surface(depth=3):
    """Octasphere without a polar seam. Each face has outward CCW winding."""
    normals = [(1., 0., 0.), (-1., 0., 0.), (0., 1., 0.), (0., -1., 0.),
               (0., 0., 1.), (0., 0., -1.)]
    edges = {}
    def split(a, b):
        key = tuple(sorted((a, b)))
        if key not in edges:
            v = tuple(x+y for x, y in zip(normals[a], normals[b]))
            length = math.hypot(*v)
            edges[key] = len(normals)
            normals.append(tuple(x/length for x in v))
        return edges[key]

    ring = (0, 2, 1, 3, 0)
    faces = [(4, i, j) for i, j in zip(ring, ring[1:])]
    faces += [(5, j, i) for i, j in zip(ring, ring[1:])]
    for _ in range(depth):
        refined = []
        for a, b, c in faces:
            d, e, f = split(a, b), split(b, c), split(c, a)
            refined += [(a, d, f), (d, b, e), (f, e, c), (d, e, f)]
        faces = refined
    return normals, [i for face in faces for i in face]


class BinaryScene:
    def __init__(self, label, metadata, radius):
        self.binary = bytearray()
        self.mesh_keys = {}
        self.root = dict(name='AXIOM', extras={'axiom': metadata}, children=[])
        self.doc = dict(asset=dict(version="2.0", generator="AXIOM / glb96"),
                        scenes=[dict(nodes=[0], name=label)], scene=0,
                        nodes=[self.root], meshes=[], materials=[], accessors=[], bufferViews=[])
        normals, indices = surface()
        self.position = self.accessor([(x*radius, y*radius, z*radius) for x, y, z in normals],
                                      'VEC3', target=34962, bounds=True)
        self.normal = self.accessor(normals, 'VEC3', target=34962)
        self.index = self.accessor(indices, 'SCALAR', target=34963, indices=True)

    def accessor(self, data, kind, target=0, indices=False, bounds=False):
        count = len(data)
        fmt = ('H' if indices else 'f') if kind == 'SCALAR' else '3f'
        packer = struct.Struct('<'+fmt)
        self.binary.extend(bytes(-len(self.binary) % 4))
        start = len(self.binary)
        raw = bytearray(count*packer.size)
        for i, item in enumerate(data):
            if kind == 'SCALAR':
                packer.pack_into(raw, i*packer.size, item)
            else:
                packer.pack_into(raw, i*packer.size, *item)
        self.binary.extend(raw)
        view = dict(buffer=0, byteLength=len(raw), byteOffset=start)
        if target:
            view['target'] = target
        if target == 34962:
            view['byteStride'] = packer.size
        entry = dict(bufferView=len(self.doc['bufferViews']), componentType=5123 if indices else 5126,
                     count=count, type=kind)
        if bounds:
            columns = list(zip(*packer.iter_unpack(raw)))
            entry.update(min=list(map(min, columns)), max=list(map(max, columns)))
        self.doc['bufferViews'].append(view)
        self.doc['accessors'].append(entry)
        return len(self.doc['accessors'])-1

    def mesh(self, name, color):
        if name not in self.mesh_keys:
            k = len(self.mesh_keys)
            self.mesh_keys[name] = k
            pbr = dict(baseColorFactor=[*color, 1.], metallicFactor=.13, roughnessFactor=.29)
            material = dict(name=name, pbrMetallicRoughness=pbr)
            self.doc['materials'].append(material)
            primitive = dict(attributes=dict(POSITION=self.position, NORMAL=self.normal),
                             indices=self.index, material=k)
            self.doc['meshes'].append(dict(name=name, primitives=[primitive]))
        return self.mesh_keys[name]

    def animation(self, label, seconds):
        self.times = self.accessor(seconds, 'SCALAR', bounds=True)
        self.motion = dict(name=label, samplers=[], channels=[])
        self.doc['animations'] = [self.motion]

    def add(self, name, mesh, coords, extras):
        ident = len(self.doc['nodes'])
        self.root['children'].append(ident)
        self.doc['nodes'].append(dict(name=name, mesh=mesh, translation=coords[0],
                                      extras={'axiom': extras}))
        if len(coords) > 1:
            block = self.accessor(coords, 'VEC3')
            target = dict(node=ident, path='translation')
            channels = self.motion['channels']
            channels.append(dict(sampler=len(channels), target=target))
            self.motion['samplers'].append(dict(input=self.times, output=block, interpolation='LINEAR'))

    def encode(self):
        self.doc['buffers'] = [dict(byteLength=len(self.binary))]
        data = json.dumps(self.doc, allow_nan=False, separators=(',', ':')).encode('utf-8')
        data += b' '*(-len(data) % 4)
        buf = bytes(self.binary)+bytes(-len(self.binary) % 4)
        size = 28+len(buf)+len(data)
        check(size < 64000000, 'Слишком большая сцена')
        return (struct.pack('<4sII', b'glTF', 2, size) +
                struct.pack('<I4s', len(data), b'JSON')+data+
                struct.pack('<I4s', len(buf), b'BIN\0')+buf)
