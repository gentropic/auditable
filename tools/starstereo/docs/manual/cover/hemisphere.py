# The cover: the stereographic projection done with light, photographed. A glass bowl -- a lower hemisphere, radius 1
# (call it 9 cm), rim at z = 0 -- stands in a brass ring on a sheet of paper that touches its lowest point (z = -1). A
# small bulb hangs at z = +1, the top of the sphere the bowl belongs to. A ray from there through any point of the bowl
# meets the paper at that point's stereographic projection: so the shadows ON THE PAPER are a Wulff net. Etched on the
# glass, the net's great and small circles round the N-S axis, every 10 degrees -- their shadows are the graticule;
# the ring's shadow is the primitive. Inside the bowl, a dab of whiteboard marker at each pole of the road cut's 195
# joints, coloured by the set `sets auto` put it in; their coloured shadows are the poles as StarStereo plots them.
# Data: cover.json (data.mjs, from StarStereo itself).
#
# Everything placed comes from the data; everything that makes it a photograph rather than a diagram -- the paper's
# cockle and tooth, smudges and dust on the glass, the marker's uneven ink, the uncapped marker left on the sheet, the
# lens (depth of field, vignette, a little colour fringe, bloom off the bulb) and the film's grain -- is seeded noise,
# the same every run.
#
#   blender -b -P tools/starstereo/docs/manual/cover/hemisphere.py -- [--res 2000] [--samples 512] [--out path.png]
#
# x east, y north, z up. One unit is 9 cm (the scene's unit scale), so the lens and its depth of field are a real
# camera's.
import bpy, bmesh, json, math, os, sys, random
import numpy as np
from mathutils import Vector

HERE = os.path.dirname(os.path.abspath(__file__))
argv = sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else []
def arg(name, default):
    return type(default)(argv[argv.index(name) + 1]) if name in argv else default
RES = arg('--res', 900)
SAMPLES = arg('--samples', 96)
OUT = arg('--out', os.path.join(HERE, 'hemisphere.png'))
ASPECT = 9.25 / 7.5                                     # the book's page, portrait
HDRI = os.path.join(HERE, 'assets', 'studio_small_09_2k.hdr')   # Poly Haven, CC0

data = json.load(open(os.path.join(HERE, 'cover.json')))
rng = random.Random(1993)
nrng = np.random.default_rng(1993)
bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
scene.unit_settings.scale_length = 0.09

# ── materials ──
def mat(name):
    m = bpy.data.materials.new(name); m.use_nodes = True
    nt = m.node_tree; nt.nodes.clear()
    out = nt.nodes.new('ShaderNodeOutputMaterial')
    return m, nt, out

def node(nt, kind, **inputs):
    n = nt.nodes.new(kind)
    for k, v in inputs.items():
        if k.startswith('_'): setattr(n, k[1:], v)
        else: n.inputs[k.replace('__', ' ')].default_value = v
    return n

def link(nt, a, b): nt.links.new(a, b)

def noise(nt, scale, detail=4.0, rough=0.55, vec=None):
    n = node(nt, 'ShaderNodeTexNoise', Scale=scale, Detail=detail, Roughness=rough)
    if vec is not None: link(nt, vec, n.inputs['Vector'])
    return n.outputs['Fac']

def ramp(nt, src, a, b, lo=(0, 0, 0), hi=(1, 1, 1)):
    """src mapped [a, b] -> [lo, hi] (clamped): a colour ramp in two stops"""
    r = nt.nodes.new('ShaderNodeValToRGB')
    r.color_ramp.elements[0].position = a; r.color_ramp.elements[0].color = (*lo, 1)
    r.color_ramp.elements[1].position = b; r.color_ramp.elements[1].color = (*hi, 1)
    link(nt, src, r.inputs['Fac'])
    return r.outputs['Color']

def shadow_split(nt, out, camera_out, shadow_colour):
    """camera rays see camera_out; shadow rays pass, tinted shadow_colour -- so the lamp's light reaches the paper
    through the glass, and only what is meant to (the ink, the etching, the brass) casts a shadow"""
    lp = nt.nodes.new('ShaderNodeLightPath')
    tr = node(nt, 'ShaderNodeBsdfTransparent', Color=(*shadow_colour, 1))
    mx = nt.nodes.new('ShaderNodeMixShader')
    link(nt, lp.outputs['Is Shadow Ray'], mx.inputs['Fac'])
    link(nt, camera_out, mx.inputs[1]); link(nt, tr.outputs[0], mx.inputs[2])
    link(nt, mx.outputs[0], out.inputs['Surface'])

def glass_material():
    """soda-lime glass, a touch green in its thickness; smudged (roughness in patches) and dusty"""
    m, nt, out = mat('glass')
    tc = nt.nodes.new('ShaderNodeTexCoord')
    smudge = ramp(nt, noise(nt, 3.2, 6, 0.62, tc.outputs['Object']), 0.52, 0.78, (0, 0, 0), (0.09, 0.09, 0.09))
    finger = ramp(nt, noise(nt, 40, 3, 0.5, tc.outputs['Object']), 0.45, 0.7, (0, 0, 0), (0.03, 0.03, 0.03))
    rough = node(nt, 'ShaderNodeMath', _operation='ADD')
    link(nt, smudge, rough.inputs[0]); link(nt, finger, rough.inputs[1])
    g = node(nt, 'ShaderNodeBsdfPrincipled', Base__Color=(0.96, 0.985, 0.975, 1), IOR=1.52, Transmission__Weight=1.0)
    link(nt, rough.outputs[0], g.inputs['Roughness'])
    vor = node(nt, 'ShaderNodeTexVoronoi', Scale=170.0, Randomness=1.0)          # dust: sparse specks
    link(nt, tc.outputs['Object'], vor.inputs['Vector'])
    dust = ramp(nt, vor.outputs['Distance'], 0.025, 0.06, (1, 1, 1), (0, 0, 0))
    gate = ramp(nt, noise(nt, 9, 2, 0.5, tc.outputs['Object']), 0.5, 0.62)      # (in some places only)
    dm = node(nt, 'ShaderNodeMath', _operation='MULTIPLY'); link(nt, dust, dm.inputs[0]); link(nt, gate, dm.inputs[1])
    dd = node(nt, 'ShaderNodeBsdfDiffuse', Color=(0.55, 0.53, 0.5, 1))
    mx = nt.nodes.new('ShaderNodeMixShader'); link(nt, dm.outputs[0], mx.inputs['Fac'])
    link(nt, g.outputs[0], mx.inputs[1]); link(nt, dd.outputs[0], mx.inputs[2])
    shadow_split(nt, out, mx.outputs[0], (0.965, 0.975, 0.97))
    return m

def etch_material():
    """acid-etched lines: a frosted, uneven white"""
    m, nt, out = mat('etching')
    tc = nt.nodes.new('ShaderNodeTexCoord')
    f = node(nt, 'ShaderNodeBsdfPrincipled', Roughness=0.7, Transmission__Weight=0.25)
    link(nt, ramp(nt, noise(nt, 90, 5, 0.6, tc.outputs['Object']), 0.3, 0.7, (0.72, 0.73, 0.74), (0.95, 0.95, 0.96)), f.inputs['Base Color'])
    shadow_split(nt, out, f.outputs[0], (0.45, 0.45, 0.47))
    return m

def brass_material(name='brass', dark=0.0):
    m, nt, out = mat(name)
    tc = nt.nodes.new('ShaderNodeTexCoord')
    p = node(nt, 'ShaderNodeBsdfPrincipled', Metallic=1.0)
    link(nt, ramp(nt, noise(nt, 14, 6, 0.6, tc.outputs['Object']), 0.35, 0.75,
                  (0.42 - dark, 0.30 - dark, 0.15 - dark * 0.5), (0.80, 0.60, 0.30)), p.inputs['Base Color'])  # patina
    link(nt, ramp(nt, noise(nt, 60, 4, 0.6, tc.outputs['Object']), 0.3, 0.75, (0.18, 0, 0), (0.42, 0, 0)), p.inputs['Roughness'])
    shadow_split(nt, out, p.outputs[0], (0, 0, 0))
    return m

GLASS, ETCH, BRASS = glass_material(), etch_material(), brass_material()

# ── the bowl: a glass shell, the lower hemisphere ──
bpy.ops.mesh.primitive_uv_sphere_add(segments=256, ring_count=128, radius=1.0)
bowl = bpy.context.object; bowl.name = 'bowl'
bm = bmesh.new(); bm.from_mesh(bowl.data)
bmesh.ops.delete(bm, geom=[v for v in bm.verts if v.co.z > 1e-4], context='VERTS')
bm.to_mesh(bowl.data); bm.free()
for p in bowl.data.polygons: p.use_smooth = True
sol = bowl.modifiers.new('shell', 'SOLIDIFY'); sol.thickness = 0.014; sol.offset = 1.0; sol.use_rim = True
bowl.data.materials.append(GLASS)

# ── on the glass: the net's graticule, etched just proud of the outer face ──
def tube(points, r, material, name, res=2):
    cu = bpy.data.curves.new(name, 'CURVE'); cu.dimensions = '3D'; cu.bevel_depth = r; cu.bevel_resolution = res
    cu.use_fill_caps = True
    sp = cu.splines.new('POLY'); sp.points.add(len(points) - 1)
    for i, p in enumerate(points): sp.points[i].co = (*p, 1)
    ob = bpy.data.objects.new(name, cu); scene.collection.objects.link(ob)
    ob.data.materials.append(material)
    return ob

ON, N = 1.0145, 240
for k in range(1, 18):                                   # great circles through N-S: planes holding the y axis
    a = math.radians(k * 10)
    tube([(math.sin(t) * math.cos(a) * ON, math.cos(t) * ON, -math.sin(t) * math.sin(a) * ON)
          for t in (math.pi * i / N for i in range(N + 1))], 0.0026, ETCH, f'gc{k}')
for k in range(1, 18):                                   # small circles round the N-S axis: cones every 10 degrees
    c = math.cos(math.radians(k * 10)); rr = math.sqrt(1 - c * c)
    tube([(rr * math.cos(t) * ON, c * ON, -rr * math.sin(t) * ON) for t in (math.pi * i / N for i in range(N + 1))],
         0.0026, ETCH, f'sc{k}')

# ── the poles: a dab of whiteboard marker at each, inside the bowl, its colour its set's ──
# (a dab: a slightly uneven disc, the ink pooled darker at its edge and streaked where the felt dragged; translucent,
#  so the lamp throws its colour through onto the paper)
SETS = {1: (0.62, 0.015, 0.012), 2: (0.012, 0.07, 0.55), 3: (0.85, 0.32, 0.006), 0: (0.035, 0.035, 0.04)}
DAB = 0.030
def ink(name, col):
    m, nt, out = mat(name)
    tc = nt.nodes.new('ShaderNodeTexCoord')
    ln = node(nt, 'ShaderNodeVectorMath', _operation='LENGTH'); link(nt, tc.outputs['Object'], ln.inputs[0])
    edge = node(nt, 'ShaderNodeMapRange', From__Min=DAB * 0.6, From__Max=DAB * 1.0)
    link(nt, ln.outputs['Value'], edge.inputs['Value'])
    streak = node(nt, 'ShaderNodeTexWave', Scale=230.0, Distortion=5.0, Detail=3.0)
    link(nt, tc.outputs['Object'], streak.inputs['Vector'])
    add = node(nt, 'ShaderNodeMath', _operation='MULTIPLY_ADD'); add.inputs[1].default_value = 0.22
    link(nt, streak.outputs['Fac'], add.inputs[0]); link(nt, edge.outputs['Result'], add.inputs[2])
    dens = node(nt, 'ShaderNodeMapRange', To__Min=0.86, To__Max=1.0); link(nt, add.outputs['Value'], dens.inputs['Value'])
    p = node(nt, 'ShaderNodeBsdfPrincipled', Base__Color=(*col, 1), Roughness=0.38, Coat__Weight=0.25)
    tr = node(nt, 'ShaderNodeBsdfTransparent', Color=(*[0.2 + 0.8 * c for c in col], 1))
    cam = nt.nodes.new('ShaderNodeMixShader')                    # ink, the glass showing through where it is thin
    link(nt, dens.outputs['Result'], cam.inputs['Fac'])
    link(nt, tr.outputs[0], cam.inputs[1]); link(nt, p.outputs[0], cam.inputs[2])
    shadow_split(nt, out, cam.outputs[0], tuple(min(0.97, 0.015 + 1.2 * c) for c in col))
    return m
inks = {s: ink(f'set {s}', c) for s, c in SETS.items()}
for p in data['planes']:
    tr, pl = math.radians((p['dd'] + 180) % 360), math.radians(90 - p['dip'])   # the pole: trend, plunge (down)
    d = Vector((math.cos(pl) * math.sin(tr), math.cos(pl) * math.cos(tr), -math.sin(pl)))
    n, sq = 32, 1 + rng.uniform(-0.14, 0.14)
    r0 = DAB * rng.uniform(0.82, 1.12)
    ph = [rng.uniform(0, 6.283) for _ in range(4)]
    outline = []
    for i in range(n):
        a = 2 * math.pi * i / n
        rr = r0 * (1 + 0.05 * math.sin(2 * a + ph[0]) + 0.04 * math.sin(3 * a + ph[1]) + 0.025 * math.sin(5 * a + ph[2])
                   + 0.012 * math.sin(9 * a + ph[3]))
        outline.append((rr * math.cos(a) * sq, rr * math.sin(a) / sq, 0))
    me = bpy.data.meshes.new('dab'); me.from_pydata([(0, 0, 0)] + outline, [], [(0, 1 + i, 1 + (i + 1) % n) for i in range(n)])
    ob = bpy.data.objects.new('dab', me); scene.collection.objects.link(ob)
    ob.location = d * 0.9985                                    # (on the inside face: drawn from above)
    ob.rotation_euler = (-d).to_track_quat('Z', 'Y').to_euler()
    ob.rotation_euler.rotate_axis('Z', rng.uniform(0, 6.283))
    ob.data.materials.append(inks[p['set']])

# ── the brass: a ring round the rim, three legs to the paper, an arm holding the lamp over the bowl ──
bpy.ops.mesh.primitive_torus_add(major_radius=1.03, minor_radius=0.02, major_segments=192, minor_segments=24)
ring = bpy.context.object; ring.data.materials.append(BRASS)
for f in ring.data.polygons: f.use_smooth = True
for k in range(3):
    a = math.radians(90 + 120 * k)
    top = Vector((1.03 * math.cos(a), 1.03 * math.sin(a), 0)); foot = Vector((1.36 * math.cos(a), 1.36 * math.sin(a), -0.985))
    tube([tuple(top), tuple(top.lerp(foot, 0.5) + Vector((0, 0, 0.02))), tuple(foot)], 0.013, BRASS, f'leg{k}', 4)
    bpy.ops.mesh.primitive_cylinder_add(radius=0.04, depth=0.015, location=foot + Vector((0, 0, -0.007)))
    bpy.context.object.data.materials.append(BRASS)                # (a foot)
# the lamp's support: a laboratory retort stand -- a cast-iron base in black hammer paint, a steel rod, a boss head
# clamping a second rod that reaches over the bowl, a small clamp at its end holding the socket; the cable along it
def metal(name, base_col, rough, metallic=1.0, hammer=0.0):
    m, nt, out = mat(name)
    tc = nt.nodes.new('ShaderNodeTexCoord')
    p = node(nt, 'ShaderNodeBsdfPrincipled', Base__Color=(*base_col, 1), Metallic=metallic)
    link(nt, ramp(nt, noise(nt, 40, 5, 0.6, tc.outputs['Object']), 0.3, 0.75, (rough * 0.6, 0, 0), (rough * 1.4, 0, 0)), p.inputs['Roughness'])
    if hammer:
        bmp = node(nt, 'ShaderNodeBump', Strength=hammer)
        vor = node(nt, 'ShaderNodeTexVoronoi', Scale=55.0); link(nt, tc.outputs['Object'], vor.inputs['Vector'])
        link(nt, vor.outputs['Distance'], bmp.inputs['Height']); link(nt, bmp.outputs[0], p.inputs['Normal'])
    link(nt, p.outputs[0], out.inputs['Surface'])
    return m
STEEL, IRON = metal('steel', (0.62, 0.62, 0.62), 0.22), metal('hammer paint', (0.03, 0.032, 0.035), 0.45, 0.35, 0.35)
POST = Vector((2.4, 1.85, -1.0))
def box(size, at, rot_z, material, bevel=0.012):
    bpy.ops.mesh.primitive_cube_add(size=1, location=at)
    ob = bpy.context.object; ob.scale = size; ob.rotation_euler = (0, 0, rot_z); ob.data.materials.append(material)
    ob.modifiers.new('bevel', 'BEVEL').width = bevel; ob.modifiers[-1].segments = 3
    return ob
bang = math.radians(-24)
bdir = Vector((math.cos(bang), math.sin(bang), 0))
box((2.1, 1.25, 0.09), POST + bdir * 0.72 + Vector((0, 0, 0.045)), bang, IRON, 0.03)          # the base
tube([tuple(POST + Vector((0, 0, 0.09))), tuple(POST + Vector((0, 0, 2.95)))], 0.062, STEEL, 'rod', 6)
HZ = 1.42                                                                                 # (the arm's height)
toward = (Vector((0, 0, 0)) - Vector((POST.x, POST.y, 0))).normalized()
aang = math.atan2(toward.y, toward.x)
box((0.2, 0.2, 0.2), Vector((POST.x, POST.y, HZ)), aang, metal('boss', (0.55, 0.55, 0.56), 0.3), 0.015)   # the boss head
for k, (dz, side) in enumerate(((0.0, 1), (0.0, -1))):                                    # its two thumbscrews
    sdir = Vector((-toward.y, toward.x, 0)) * side
    c = Vector((POST.x, POST.y, HZ)) + sdir * 0.1 + (toward * 0.0 if k == 0 else -toward * 0.0)
    tube([tuple(c), tuple(c + sdir * 0.16)], 0.018, STEEL, f'screw{k}', 3)
    tube([tuple(c + sdir * 0.16 - toward * 0.08), tuple(c + sdir * 0.16 + toward * 0.08)], 0.016, STEEL, f'tee{k}', 3)
reach = Vector((0.0, 0.0, HZ)) - toward * 0.06
tube([tuple(Vector((POST.x, POST.y, HZ)) - toward * 0.25), tuple(reach)], 0.05, STEEL, 'arm', 6)
box((0.13, 0.11, 0.11), Vector((0, 0, HZ)), aang, metal('clamp', (0.5, 0.5, 0.51), 0.3), 0.01)    # the end clamp
tube([(0, 0, HZ - 0.05), (0, 0, 1.17)], 0.022, STEEL, 'drop', 4)
cable = [(0, 0.03, 1.18), (0.03, 0.06, 1.3), (0.12, 0.10, HZ + 0.065)]                     # the cable: up to the arm,
for t in (0.12, 0.3, 0.5, 0.7, 0.88):                                                     # along it (sagging between
    q = Vector((0, 0, 0)).lerp(Vector((POST.x, POST.y, 0)), t)                            #  ties), down the rod
    sag = 0.06 * math.sin(t * math.pi * 3) ** 2
    cable.append((q.x + 0.05 * toward.y, q.y - 0.05 * toward.x, HZ + 0.065 - sag))
cable += [(POST.x - 0.09, POST.y + 0.05, HZ - 0.2), (POST.x - 0.12, POST.y + 0.09, 0.2), (POST.x - 0.2, POST.y + 0.25, -0.98),
          (POST.x - 0.9, POST.y + 1.4, -0.985)]
cu = tube(cable, 0.014, metal('cable', (0.01, 0.01, 0.011), 0.5, 0.0), 'cable', 4)
cu.data.splines[0].type = 'NURBS'; cu.data.splines[0].order_u = 4; cu.data.splines[0].use_endpoint_u = True

# ── the lamp: a small clear bulb in a black socket; the light itself a point at its filament, z = +1 ──
m, nt, out = mat('bakelite')
bk = node(nt, 'ShaderNodeBsdfPrincipled', Base__Color=(0.012, 0.011, 0.01, 1), Roughness=0.3)
shadow_split(nt, out, bk.outputs[0], (0, 0, 0))
bpy.ops.mesh.primitive_cylinder_add(vertices=64, radius=0.05, depth=0.11, location=(0, 0, 1.12))
sock = bpy.context.object; sock.data.materials.append(m); sock.modifiers.new('bevel', 'BEVEL').width = 0.008
m, nt, out = mat('bulb glass')
bgl = node(nt, 'ShaderNodeBsdfGlass', IOR=1.5, Roughness=0.0)
trb = node(nt, 'ShaderNodeBsdfTransparent')
lp = nt.nodes.new('ShaderNodeLightPath'); mx = nt.nodes.new('ShaderNodeMixShader')
link(nt, lp.outputs['Is Camera Ray'], mx.inputs['Fac']); link(nt, trb.outputs[0], mx.inputs[1]); link(nt, bgl.outputs[0], mx.inputs[2])
link(nt, mx.outputs[0], out.inputs['Surface'])
bpy.ops.mesh.primitive_uv_sphere_add(segments=64, ring_count=32, radius=0.055, location=(0, 0, 1.02))
bulb = bpy.context.object; bulb.data.materials.append(m); bulb.scale = (1, 1, 1.15)
for f in bulb.data.polygons: f.use_smooth = True
bulb.visible_shadow = False
m, nt, out = mat('filament')
em = node(nt, 'ShaderNodeEmission', Color=(1.0, 0.72, 0.42, 1), Strength=90.0)
link(nt, em.outputs[0], out.inputs['Surface'])
fil = tube([(0.012 * math.cos(t * 9), 0.012 * math.sin(t * 9), 1.0 + 0.008 * (t / math.pi - 0.5)) for t in
            (math.pi * i / 90 for i in range(91))], 0.0018, m, 'filament', 1)
fil.visible_shadow = False
ld = bpy.data.lights.new('lamp', 'POINT'); ld.energy = 240; ld.shadow_soft_size = 0.011; ld.color = (1.0, 0.86, 0.68)
lamp = bpy.data.objects.new('lamp', ld); lamp.location = (0, 0, 1.0); scene.collection.objects.link(lamp)

# ── the paper: a big sheet, a little cockled away from the bowl, its tooth and fibres ──
PW, PH, PC = 6.0, 7.4, Vector((0.25, -0.35, -1.0))
G = 220
xs = np.linspace(-PW / 2, PW / 2, G); ys = np.linspace(-PH / 2, PH / 2, int(G * PH / PW))
X, Y = np.meshgrid(xs, ys)
rot = math.radians(-3.5)
WX = PC.x + X * math.cos(rot) - Y * math.sin(rot); WY = PC.y + X * math.sin(rot) + Y * math.cos(rot)
Z = np.zeros_like(X)
for _ in range(9):                                        # long soft waves
    kx, ky, ph = nrng.normal(0, 1.1), nrng.normal(0, 1.1), nrng.uniform(0, 6.283)
    Z += nrng.uniform(0.002, 0.006) * np.sin(kx * WX + ky * WY + ph)
far = np.clip((np.hypot(WX, WY) - 1.3) / 1.6, 0, 1); Z = (Z - Z.min()) * far ** 2   # (never below the desk)   # (flat where the bowl's feet press it)
edge = np.minimum.reduce([X + PW / 2, PW / 2 - X, Y + PH / 2, PH / 2 - Y])
Z += 0.022 * np.exp(-edge / 0.25) * (0.6 + 0.4 * np.sin(WX * 1.7 + WY))   # the edges lift a little
verts = [(WX[j, i], WY[j, i], -1.0 + Z[j, i] - 0.0005) for j in range(X.shape[0]) for i in range(X.shape[1])]
nx = X.shape[1]
faces = [(j * nx + i, j * nx + i + 1, (j + 1) * nx + i + 1, (j + 1) * nx + i) for j in range(X.shape[0] - 1) for i in range(nx - 1)]
me = bpy.data.meshes.new('paper'); me.from_pydata(verts, [], faces)
paper = bpy.data.objects.new('paper', me); scene.collection.objects.link(paper)
for f in me.polygons: f.use_smooth = True
paper.modifiers.new('thick', 'SOLIDIFY').thickness = 0.002
m, nt, out = mat('paper')
tc = nt.nodes.new('ShaderNodeTexCoord')
pb = node(nt, 'ShaderNodeBsdfPrincipled', Roughness=0.9, Subsurface__Weight=0.05)
fib = node(nt, 'ShaderNodeMapping'); fib.inputs['Scale'].default_value = (1.0, 6.0, 1.0)
link(nt, tc.outputs['Object'], fib.inputs['Vector'])
fibres = noise(nt, 160, 8, 0.7, fib.outputs['Vector'])
blotch = noise(nt, 2.5, 3, 0.5, tc.outputs['Object'])
mixc = node(nt, 'ShaderNodeMix', _data_type='RGBA')
mixc.inputs[0].default_value = 0.5
link(nt, ramp(nt, fibres, 0.35, 0.75, (0.80, 0.785, 0.745), (0.88, 0.87, 0.835)), mixc.inputs[6])
link(nt, ramp(nt, blotch, 0.3, 0.7, (0.83, 0.815, 0.77), (0.875, 0.865, 0.83)), mixc.inputs[7])
link(nt, mixc.outputs[2], pb.inputs['Base Color'])
tooth = node(nt, 'ShaderNodeBump', Strength=0.12, Distance=0.002)
mixb = node(nt, 'ShaderNodeMath', _operation='MULTIPLY_ADD'); mixb.inputs[1].default_value = 0.5
link(nt, noise(nt, 700, 6, 0.65, tc.outputs['Object']), mixb.inputs[0]); link(nt, fibres, mixb.inputs[2])
link(nt, mixb.outputs[0], tooth.inputs['Height']); link(nt, tooth.outputs[0], pb.inputs['Normal'])
link(nt, pb.outputs[0], out.inputs['Surface'])
paper.data.materials.append(m)

# ── the desk: dark oiled oak, worn ──
bpy.ops.mesh.primitive_plane_add(size=40, location=(0, 0, -1.0035))
desk = bpy.context.object; desk.rotation_euler = (0, 0, math.radians(8))
m, nt, out = mat('oak')
tc = nt.nodes.new('ShaderNodeTexCoord')
mp = node(nt, 'ShaderNodeMapping'); mp.inputs['Scale'].default_value = (0.35, 6.0, 1.0)
link(nt, tc.outputs['Object'], mp.inputs['Vector'])
grain = node(nt, 'ShaderNodeTexWave', Scale=1.4, Distortion=9.0, Detail=6.0, Detail__Scale=2.0, _wave_type='RINGS')
link(nt, mp.outputs['Vector'], grain.inputs['Vector'])
db = node(nt, 'ShaderNodeBsdfPrincipled', Coat__Weight=0.35, Coat__Roughness=0.25)
link(nt, ramp(nt, grain.outputs['Fac'], 0.2, 0.85, (0.022, 0.012, 0.006), (0.085, 0.05, 0.026)), db.inputs['Base Color'])
link(nt, ramp(nt, noise(nt, 18, 5, 0.6, tc.outputs['Object']), 0.35, 0.7, (0.32, 0, 0), (0.6, 0, 0)), db.inputs['Roughness'])
bump = node(nt, 'ShaderNodeBump', Strength=0.08); link(nt, grain.outputs['Fac'], bump.inputs['Height'])
link(nt, bump.outputs[0], db.inputs['Normal'])
link(nt, db.outputs[0], out.inputs['Surface'])
desk.data.materials.append(m)

# ── the marker that drew the dabs: a red whiteboard marker, its cap off, left on the sheet ──
def solid(name, base, rough):
    m, nt, out = mat(name)
    p = node(nt, 'ShaderNodeBsdfPrincipled', Base__Color=(*base, 1), Roughness=rough)
    link(nt, p.outputs[0], out.inputs['Surface'])
    return m
def barrel_material():
    """the barrel: white plastic, a printed label band (its colour stripe, illegible small print), a scuff or two,
    ink on the collar where the cap went back on wet"""
    m, nt, out = mat('barrel')
    tc = nt.nodes.new('ShaderNodeTexCoord')
    sep = nt.nodes.new('ShaderNodeSeparateXYZ'); link(nt, tc.outputs['Object'], sep.inputs[0])
    def band(z0, z1):
        a = node(nt, 'ShaderNodeMath', _operation='GREATER_THAN'); a.inputs[1].default_value = z0
        b = node(nt, 'ShaderNodeMath', _operation='LESS_THAN'); b.inputs[1].default_value = z1
        link(nt, sep.outputs['Z'], a.inputs[0]); link(nt, sep.outputs['Z'], b.inputs[0])
        mm = node(nt, 'ShaderNodeMath', _operation='MULTIPLY'); link(nt, a.outputs[0], mm.inputs[0]); link(nt, b.outputs[0], mm.inputs[1])
        return mm.outputs[0]
    col = node(nt, 'ShaderNodeMix', _data_type='RGBA'); col.inputs[6].default_value = (0.80, 0.80, 0.78, 1)
    col.inputs[7].default_value = (*SETS[1], 1); link(nt, band(0.42, 0.50), col.inputs[0])
    col2 = col                                                                                 # (the print: text, below)
    smear = node(nt, 'ShaderNodeMath', _operation='MULTIPLY')                                 # ink on the collar
    link(nt, band(1.14, 1.27), smear.inputs[0])
    link(nt, ramp(nt, noise(nt, 7, 2, 0.45, tc.outputs['Object']), 0.5, 0.66, (0, 0, 0), (0.85, 0.85, 0.85)), smear.inputs[1])
    col3 = node(nt, 'ShaderNodeMix', _data_type='RGBA'); col3.inputs[7].default_value = (*SETS[1], 1)
    link(nt, smear.outputs[0], col3.inputs[0]); link(nt, col2.outputs[2], col3.inputs[6])
    p = node(nt, 'ShaderNodeBsdfPrincipled')
    link(nt, col3.outputs[2], p.inputs['Base Color'])
    link(nt, ramp(nt, noise(nt, 25, 6, 0.65, tc.outputs['Object']), 0.4, 0.75, (0.3, 0, 0), (0.55, 0, 0)), p.inputs['Roughness'])
    sc = node(nt, 'ShaderNodeBump', Strength=0.15)
    link(nt, noise(nt, 120, 3, 0.5, tc.outputs['Object']), sc.inputs['Height']); link(nt, sc.outputs[0], p.inputs['Normal'])
    link(nt, p.outputs[0], out.inputs['Surface'])
    return m
WHITE, RED, FELT = barrel_material(), solid('cap', SETS[1], 0.35), solid('felt', (0.3, 0.02, 0.02), 0.95)
def lathe(profile, material, name, at, along):
    """a turned part: profile = [(z, r)] along its own axis, laid down at `at` pointing `along`"""
    bm = bmesh.new()
    rings = [[bm.verts.new((r * math.cos(a), r * math.sin(a), z)) for a in (2 * math.pi * i / 48 for i in range(48))]
             for z, r in profile]
    for a, b in zip(rings, rings[1:]):
        for i in range(48): bm.faces.new((a[i], a[(i + 1) % 48], b[(i + 1) % 48], b[i]))
    bm.faces.new(list(reversed(rings[0]))); bm.faces.new(rings[-1])
    me = bpy.data.meshes.new(name); bm.to_mesh(me); bm.free()
    for f in me.polygons: f.use_smooth = True
    ob = bpy.data.objects.new(name, me); scene.collection.objects.link(ob)
    ob.location = at; ob.rotation_euler = Vector(along).to_track_quat('Z', 'Y').to_euler()
    ob.data.materials.append(material)
    return ob
R = 0.098                                               # (a marker 18 mm across, 13 cm long, at this scale)
ang = math.radians(14); ax = Vector((math.cos(ang), math.sin(ang), 0.0))
p0 = Vector((-0.45, -2.75, -1.0 + R))
lathe([(0, R * 0.92), (0.03, R), (1.1, R), (1.13, R * 0.95), (1.16, R * 0.72)], WHITE, 'barrel', p0, ax)
lathe([(1.16, R * 0.72), (1.24, R * 0.6), (1.27, R * 0.42)], WHITE, 'collar', p0, ax)
lathe([(1.27, R * 0.36), (1.36, R * 0.3), (1.40, R * 0.12), (1.405, 0.0)], FELT, 'tip', p0, ax)
lathe([(-0.025, R * 1.02), (0.0, R * 1.02), (0.02, R * 0.92)], RED, 'end', p0, ax)
def label(text, size, along_at, across, bold=False):
    """small print on the barrel's upper side, lying just on its crown"""
    cu = bpy.data.curves.new('label', 'FONT'); cu.body = text; cu.size = size; cu.align_x = 'CENTER'; cu.align_y = 'CENTER'
    ob = bpy.data.objects.new('label', cu); scene.collection.objects.link(ob)
    tilt = math.asin(across / R)                                  # (tangent to the barrel where it lies)
    ob.location = p0 + ax * along_at + Vector((-ax.y, ax.x, 0)) * across + Vector((0, 0, R * math.cos(tilt) + 0.0006))
    ob.rotation_euler = (-tilt, 0, ang)
    ob.data.materials.append(INKPRINT if not bold else RED)
    return ob
INKPRINT = solid('print', (0.035, 0.035, 0.04), 0.5)
label('DRY ERASE', 0.05, 0.69, 0.0, True)
label('low odour  ·  bullet tip  ·  red', 0.022, 0.70, -0.042)
cang = math.radians(-52); cax = Vector((math.cos(cang), math.sin(cang), 0.0))
cpos = Vector((1.35, -2.3, -1.0 + R * 1.06))
lathe([(0, R * 1.06), (0.5, R * 1.06), (0.53, R * 0.9), (0.535, 0.0)], RED, 'cap', cpos, cax)
bpy.ops.mesh.primitive_cube_add(size=1)                  # (the cap's clip)
clip = bpy.context.object; clip.scale = (0.36, 0.035, 0.03); clip.data.materials.append(RED)
clip.rotation_euler = (0, 0, cang); clip.location = cpos + cax * 0.2 + Vector((0, 0, R * 1.06))
clip.modifiers.new('bevel', 'BEVEL').width = 0.01

# ── the room: a dim studio, seen only in the glass and the brass ──
world = bpy.data.worlds.new('room'); scene.world = world; world.use_nodes = True
wt = world.node_tree
bgn = wt.nodes['Background']; bgn.inputs['Strength'].default_value = 0.22
if os.path.exists(HDRI):
    env = wt.nodes.new('ShaderNodeTexEnvironment'); env.image = bpy.data.images.load(HDRI)
    mpw = wt.nodes.new('ShaderNodeMapping'); mpw.inputs['Rotation'].default_value = (0, 0, math.radians(130))
    tcw = wt.nodes.new('ShaderNodeTexCoord')
    wt.links.new(tcw.outputs['Generated'], mpw.inputs['Vector']); wt.links.new(mpw.outputs['Vector'], env.inputs['Vector'])
    wt.links.new(env.outputs['Color'], bgn.inputs['Color'])
else:
    bgn.inputs['Color'].default_value = (0.05, 0.05, 0.055, 1)

# ── the camera: a 50 mm lens at f/2.8, from the south and above, a hand's tilt ──
cam = bpy.data.cameras.new('cam'); cam.lens = 50; cam.sensor_width = 36
co = bpy.data.objects.new('cam', cam); scene.collection.objects.link(co); scene.camera = co
co.location = (0.75, -7.0, 6.1)
target = Vector((0.12, 0.35, -0.75))                   # (the bowl low in the frame: room above for the title)
co.rotation_euler = (target - co.location).to_track_quat('-Z', 'Y').to_euler()
co.rotation_euler.rotate_axis('Z', math.radians(0.8))
cam.dof.use_dof = True; cam.dof.aperture_fstop = 2.8; cam.dof.aperture_blades = 7; cam.dof.aperture_rotation = 0.3
cam.dof.focus_distance = (Vector((0.0, -0.95, -0.35)) - co.location).length   # (on the bowl's near wall)

# ── render ──
r = scene.render
r.engine = 'CYCLES'; r.resolution_x = RES; r.resolution_y = int(RES * ASPECT)
cy = scene.cycles; cy.samples = SAMPLES; cy.use_denoising = True
cy.max_bounces = 16; cy.transmission_bounces = 16; cy.transparent_max_bounces = 48; cy.glossy_bounces = 8
cy.caustics_reflective = False; cy.caustics_refractive = False
try:
    prefs = bpy.context.preferences.addons['cycles'].preferences
    prefs.compute_device_type = 'HIP'; prefs.get_devices()
    for dv in prefs.devices: dv.use = True
    cy.device = 'GPU'
except Exception:
    pass
scene.view_settings.view_transform = 'AgX'; scene.view_settings.look = 'AgX - Medium High Contrast'
scene.view_settings.exposure = 0.0
raw = os.path.splitext(OUT)[0] + '-raw.exr'
r.filepath = raw; r.image_settings.file_format = 'OPEN_EXR'; r.image_settings.color_depth = '32'
bpy.ops.render.render(write_still=True)

# ── the lens and the film: in linear light, then through the view transform, then grain ──
img = bpy.data.images.load(raw)
w, h = img.size
px = np.array(img.pixels[:], dtype=np.float32).reshape(h, w, 4)
rgb = px[..., :3]
def blur(a, rad):
    """a separable box blur, three times: near enough a gaussian"""
    rad = max(1, int(rad))
    for _ in range(3):
        for axis in (0, 1):
            pad = [(rad + 1, rad) if i == axis else (0, 0) for i in range(a.ndim)]
            c = np.cumsum(np.pad(a, pad, mode='edge'), axis=axis)
            n = c.shape[axis]
            a = (np.take(c, range(2 * rad + 1, n), axis=axis) - np.take(c, range(0, n - 2 * rad - 1), axis=axis)) / (2 * rad + 1)
    return a
lum = rgb @ np.array([0.2126, 0.7152, 0.0722], dtype=np.float32)
hot = np.clip(lum - 1.2, 0, None)[..., None] * (rgb / np.maximum(lum[..., None], 1e-6))
rgb = rgb + 0.035 * blur(hot, w / 400) + 0.008 * blur(hot, w / 80)            # bloom off the bulb
yy, xx = np.mgrid[0:h, 0:w].astype(np.float32)
cx, cyy = (w - 1) / 2, (h - 1) / 2
def radial(chan, s):                                                         # lateral colour: R a hair out, B in
    sx = np.clip(np.round(cx + (xx - cx) * s), 0, w - 1).astype(int); sy = np.clip(np.round(cyy + (yy - cyy) * s), 0, h - 1).astype(int)
    return chan[sy, sx]
rgb = np.stack([radial(rgb[..., 0], 1 - 0.0009), rgb[..., 1], radial(rgb[..., 2], 1 + 0.0009)], axis=-1)
rr2 = ((xx - cx) / cx) ** 2 + ((yy - cyy) / cyy) ** 2 * 0.8
rgb *= (1 - 0.32 * np.clip(rr2, 0, 1.6) ** 1.3)[..., None]                    # vignette
px[..., :3] = rgb
img.pixels[:] = px.ravel()
scene.render.image_settings.file_format = 'PNG'; scene.render.image_settings.color_depth = '16'
img.save_render(OUT, scene=scene)
img2 = bpy.data.images.load(OUT); img2.colorspace_settings.name = 'Non-Color'
q = np.array(img2.pixels[:], dtype=np.float32).reshape(h, w, 4)
g = nrng.normal(0, 1, (h, w)).astype(np.float32)
g = 0.75 * g + 0.75 * blur(g, 1)                                            # (grain has a little size)
l = q[..., :3].mean(axis=2)
q[..., :3] += (0.018 * (0.35 + np.sqrt(np.clip(l * (1 - l), 0, None)) * 1.3) * g)[..., None]   # most in the midtones
q[..., :3] = np.clip(q[..., :3], 0, 1)
img2.pixels[:] = q.ravel()
img2.filepath_raw = OUT; img2.file_format = 'PNG'; img2.save()
jpg = os.path.join(os.path.dirname(OUT), 'hemisphere-cover.jpg')                 # (what the book's cover page takes)
img2.file_format = 'JPEG'; img2.save(filepath=jpg, quality=93)
img2.filepath_raw = OUT; img2.file_format = 'PNG'
os.remove(raw)
print('rendered', OUT)
