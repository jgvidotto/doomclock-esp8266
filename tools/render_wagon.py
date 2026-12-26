"""Models and renders the vehicles of the desert scene (original design).
blender -b --factory-startup -P tools/render_wagon.py -- OUT_DIR [frames]
Writes wagon_0..3.png (one wheel period), and far_0.png, far_1.png (distant vehicles)."""
import bpy, bmesh, sys, math, random
from mathutils import Vector, Matrix
out = sys.argv[sys.argv.index('--') + 1]; nframes = int((sys.argv[sys.argv.index('--') + 2:] or [4])[0])
bpy.ops.wm.read_factory_settings(use_empty=True)
sc = bpy.context.scene; random.seed(4)

def mat(name, base, rust=None, amount=.5, rough=.6, metal=0., scale=5., dust=.35):
    m = bpy.data.materials.new(name); m.use_nodes = True; nt = m.node_tree; b = nt.nodes['Principled BSDF']
    b.inputs['Roughness'].default_value = rough; b.inputs['Metallic'].default_value = metal
    N, L = nt.nodes.new, nt.links.new
    geo = N('ShaderNodeNewGeometry')
    def noise(sc_, det): n = N('ShaderNodeTexNoise'); n.inputs['Scale'].default_value = sc_; n.inputs['Detail'].default_value = det; n.inputs['Roughness'].default_value = .72; L(geo.outputs['Position'], n.inputs['Vector']); return n.outputs['Fac']
    def ramp(f, a, b_): r = N('ShaderNodeMapRange'); r.inputs['From Min'].default_value = a; r.inputs['From Max'].default_value = b_; L(f, r.inputs['Value']); return r.outputs['Result']
    def mixc(f, a, c):
        x = N('ShaderNodeMix'); x.data_type = 'RGBA'; L(f, x.inputs['Factor'])
        for sock, v in ((x.inputs[6], a), (x.inputs[7], c)):
            if isinstance(v, tuple): sock.default_value = (*v, 1)
            else: L(v, sock)
        return x.outputs[2]
    col = base
    if rust: col = mixc(ramp(noise(scale, 8), .62 - amount * .3, .70 - amount * .3), base, mixc(noise(scale * 3, 4), rust, tuple(c * .35 for c in rust)))
    if dust:                                                               # sand settles low on the body
        z = N('ShaderNodeSeparateXYZ'); L(geo.outputs['Position'], z.inputs[0]); r = N('ShaderNodeMapRange'); r.inputs['From Min'].default_value = 1.5; r.inputs['From Max'].default_value = .3; r.inputs['To Max'].default_value = dust; L(z.outputs['Z'], r.inputs['Value'])
        col = mixc(r.outputs['Result'], col, (.42, .23, .10))
    if isinstance(col, tuple): b.inputs['Base Color'].default_value = (*col, 1)
    else: L(col, b.inputs['Base Color'])
    return m
RUST = (.30, .095, .03)
PAINT = mat('paint', (.10, .115, .11), RUST, .62, .5, .3)
PLATE = mat('plate', (.20, .17, .15), RUST, .75, .55, .6, 7)
RAW = mat('raw', RUST, (.12, .04, .02), .6, .8, .2, 6)
STEEL = mat('steel', (.42, .38, .34), RUST, .3, .35, .9, 9, .2)
DARK = mat('dark', (.018, .016, .015), None, 0, .6, 0, 5, .25)
TYRE = mat('tyre', (.02, .018, .017), None, 0, .9, 0, 5, .12)
CLOTH = mat('cloth', (.26, .19, .11), (.12, .08, .05), .6, 1, 0, 4, .1)
LAMP = bpy.data.materials.new('lamp'); LAMP.use_nodes = True; e = LAMP.node_tree.nodes['Principled BSDF']; e.inputs['Emission Color'].default_value = (1, .82, .5, 1); e.inputs['Emission Strength'].default_value = 4

def obj(name, me, m, bev=0., smooth=False):
    o = bpy.data.objects.new(name, me); sc.collection.objects.link(o); me.materials.append(m)
    if bev: b = o.modifiers.new('b', 'BEVEL'); b.width = bev; b.segments = 2
    if smooth: me.polygons.foreach_set('use_smooth', [True] * len(me.polygons))
    return o
def prism(pts, y0, y1, m, bev=.03, top=1.):                               # side profile (x, z), taper of the upper part
    zs = [p[1] for p in pts]; lo, hi = min(zs), max(zs); bm = bmesh.new()
    def ring(y): return [bm.verts.new((x, y * (1 - (1 - top) * (z - lo) / (hi - lo)), z)) for x, z in pts]
    a, b = ring(y0), ring(y1); n = len(pts); bm.faces.new(a); bm.faces.new(b[::-1])
    for i in range(n): bm.faces.new((a[i], b[i], b[(i + 1) % n], a[(i + 1) % n]))
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces); me = bpy.data.meshes.new('p'); bm.to_mesh(me); return obj('prism', me, m, bev)
def box(c, s, m, bev=.015, rot=(0, 0, 0)):
    bm = bmesh.new(); bmesh.ops.create_cube(bm, size=1); me = bpy.data.meshes.new('b'); bm.to_mesh(me); me.transform(Matrix.Diagonal((*s, 1))); o = obj('box', me, m, bev); o.location = c; o.rotation_euler = rot; return o
def cyl(a, b, r, m, r2=None, seg=24, bev=0.):
    a, b = Vector(a), Vector(b); bm = bmesh.new(); bmesh.ops.create_cone(bm, cap_ends=True, segments=seg, radius1=r, radius2=r if r2 is None else r2, depth=(b - a).length)
    me = bpy.data.meshes.new('c'); bm.to_mesh(me); o = obj('cyl', me, m, bev); o.location = (a + b) / 2; o.rotation_mode = 'QUATERNION'; o.rotation_quaternion = (b - a).to_track_quat('Z', 'Y')
    for p in me.polygons: p.use_smooth = len(p.vertices) == 4
    return o
def tube(pts, r, m):
    for a, b in zip(pts, pts[1:]): cyl(a, b, r, m, seg=10)
    for p in pts[1:-1]: ball(p, r, m)
def ball(c, r, m, s=(1, 1, 1)):
    bm = bmesh.new(); bmesh.ops.create_uvsphere(bm, u_segments=16, v_segments=10, radius=r); me = bpy.data.meshes.new('s'); bm.to_mesh(me); o = obj('ball', me, m, 0, True); o.location = c; o.scale = s; return o
def cut(o, c, r):
    k = cyl((c[0], -3, c[1]), (c[0], 3, c[1]), r, DARK, seg=32); k.hide_render = True; b = o.modifiers.new('cut', 'BOOLEAN'); b.operation = 'DIFFERENCE'; b.object = k; b.solver = 'EXACT'; o.modifiers.move(len(o.modifiers) - 1, 0)

wheels = []
def wheel(x, y, r, w, side):
    e = bpy.data.objects.new('w', None); sc.collection.objects.link(e); e.location = (x, y, r); wheels.append(e); before = set(sc.collection.objects)
    cyl((0, -w / 2, 0), (0, w / 2, 0), r * .93, TYRE, seg=48, bev=.05)
    for i in range(24):
        a = i * math.tau / 24
        for k in (-1, 1): t = a + (k > 0) * math.tau / 48; box((math.cos(t) * r * .95, k * w * .27, math.sin(t) * r * .95), (r * .12, w * .46, r * .13), TYRE, .01, (0, -t, .25 * k))
    f = side * w / 2
    cyl((0, f - side * .02, 0), (0, f + side * .015, 0), r * .60, STEEL, seg=32); cyl((0, f, 0), (0, f + side * .025, 0), r * .52, DARK, seg=32)
    for i in range(8):
        a = i * math.tau / 8; cyl((0, f + side * .03, 0), (math.cos(a) * r * .55, f + side * .03, math.sin(a) * r * .55), .045, RAW, seg=8)
    cyl((0, f, 0), (0, f + side * .10, 0), r * .17, STEEL, seg=16)
    for o in set(sc.collection.objects) - before: o.parent = e

def wagon():
    RX, FX, RR, FR = -1.62, 1.72, .74, .64
    for y in (-1.06, 1.06): s = -1 if y < 0 else 1; wheel(RX, y, RR, .52, s); wheel(FX, y, FR, .40, s)
    cyl((RX, -1, RR), (RX, 1, RR), .09, DARK); cyl((FX, -1, FR), (FX, 1, FR), .08, DARK); box((0, 0, .72), (4.4, .9, .16), DARK)
    # body: long estate car, wheel arches torn open
    body = prism([(-2.75, .84), (-2.82, 1.22), (-2.70, 1.44), (.92, 1.46), (2.36, 1.32), (2.56, 1.20), (2.56, .84), (1.0, .68), (-1.0, .68)], -.96, .96, PAINT, .05, .94)
    cut(body, (RX, RR + .06), .90); cut(body, (FX, FR + .06), .80)
    prism([(-2.62, 1.42), (-2.36, 1.98), (.22, 2.02), (.96, 1.44)], -.86, .86, PAINT, .05, .84)
    # windows: black openings behind welded slats
    for s in (-1, 1):
        for x0, x1 in ((-2.28, -1.42), (-1.32, -.46), (-.36, .40)):
            xm = (x0 + x1) / 2; box((xm, s * .80, 1.72), (x1 - x0, .06, .36), DARK, .01, (s * .27, 0, 0))
            if x0 > -1: box((xm - .02, s * .85, 1.63), (x1 - x0 + .1, .03, .16), PLATE, .01, (s * .27, 0, .02)); continue
            for k in range(5): xx = x0 + (k + .5) * (x1 - x0) / 5; cyl((xx, s * .89, 1.52), (xx + .03, s * .79, 1.92), .022, STEEL, seg=8)
    box((.66, 0, 1.74), (.06, 1.36, .50), DARK, .01, (0, -.90, 0))                                             # windscreen, armoured, with a slot
    for z, x in ((1.60, .82), (1.89, .43)): box((x, 0, z), (.05, 1.42, .17), PLATE, .01, (0, -.90, 0))
    # plates bolted on the flanks
    for s in (-1, 1):
        for x, z, w, h, r, m in ((-.62, 1.12, .98, .50, .03, PLATE), (.42, 1.08, .86, .56, -.04, RAW), (-.1, .84, 1.5, .22, .01, PLATE), (-2.62, 1.18, .30, .42, .06, RAW)):
            box((x, s * .985, z), (w, .035, h), m, .008, (0, r, 0))
            for i in (-1, 0, 1):
                for j in (-1, 1): ball((x + i * w * .44, s * 1.008, z + j * h * .40), .024, STEEL)
        for x, r in ((RX, .98), (FX, .86)):                                                                  # cut fenders of folded sheet
            zc = RR if x < 0 else FR
            for k in range(7): a = math.radians(28 + k * 20.6); box((x + math.cos(a) * r, s * 1.10, zc + .06 + math.sin(a) * r), (.035, .50, .37), PLATE if k % 3 else RAW, .006, (0, -a, 0))
        tube([(1.0, s * 1.12, 1.18), (.62, s * 1.16, .80), (-.55, s * 1.18, .74), (-.86, s * 1.24, 1.0)], .062, STEEL)                    # side exhaust
        tube([(-2.78, s * .92, 1.42), (-2.45, s * .92, 2.14), (.10, s * .92, 2.18), (1.04, s * .98, 1.50)], .042, RAW)                     # outer cage
        for x in (-1.36, -.42): tube([(x, s * .92, 2.15), (x, s * 1.02, 1.44)], .036, RAW)
    for x in (-2.45, -1.36, -.42, .10): tube([(x, -.92, 2.15), (x, .92, 2.15)], .036, RAW)
    # engine: no bonnet, the block sits in the open
    box((1.72, 0, 1.44), (1.02, .58, .34), DARK, .03); box((1.72, 0, 1.70), (.70, .34, .20), STEEL, .03)
    for s in (-1, 1):
        box((1.72, s * .30, 1.63), (.92, .20, .17), RAW, .04, (s * -.6, 0, 0))
        for k in range(4): x = 1.38 + k * .23; tube([(x, s * .38, 1.50), (x - .04, s * .66, 1.56), (x - .20, s * .86, 1.36), (1.02, s * 1.10, 1.20)], .042, STEEL)
    for k in range(4):
        for s in (-1, 1): cyl((1.46 + k * .175, s * .10, 1.78), (1.46 + k * .175, s * .13, 2.00), .055, STEEL, .085, 14)                    # eight intake horns
    cyl((2.24, 0, 1.46), (2.28, 0, 1.46), .27, DARK); box((2.44, 0, 1.24), (.08, 1.30, .52), DARK, .02)
    for k in range(9): box((2.50, -.56 + k * .14, 1.24), (.03, .035, .50), STEEL, .004)                                                # radiator bars
    # front: pipe bumper with a plough edge
    for z in (.70, .96): tube([(2.30, -1.12, z), (2.78, -.80, z), (2.86, 0, z), (2.78, .80, z), (2.30, 1.12, z)], .06, RAW)
    for y in (-.8, -.4, 0, .4, .8): tube([(2.80, y, .52), (2.82, y, 1.30)], .042, RAW)
    tube([(2.82, -.8, 1.30), (2.82, .8, 1.30)], .042, RAW); box((2.92, 0, .60), (.04, 1.9, .34), PLATE, .01, (0, .30, 0))
    for y in (-.62, .62): cyl((2.44, y, 1.42), (2.62, y, 1.42), .15, DARK, .17, 20); cyl((2.60, y, 1.42), (2.625, y, 1.42), .14, LAMP, seg=20)
    for y in (-.66, -.22, .22, .66): cyl((.14, y, 2.30), (.28, y, 2.30), .10, DARK, .12, 18); cyl((.27, y, 2.30), (.285, y, 2.30), .10, LAMP, seg=18)
    # load on the roof: drums, spare tyre, cans, rolled canvas, everything strapped
    for x, y in ((-2.05, -.45), (-2.05, .45)): cyl((x - .02, y, 2.20), (x + .02, y, 2.78), .27, RAW, seg=24, bev=.02); cyl((x, y, 2.40), (x, y, 2.43), .285, RAW); cyl((x, y, 2.58), (x, y, 2.61), .285, RAW)
    cyl((-1.34, -.30, 2.20), (-1.30, -.30, 2.44), .44, TYRE, seg=32, bev=.06); cyl((-1.34, -.30, 2.42), (-1.30, -.30, 2.46), .24, STEEL, seg=20); cyl((-1.30, -.24, 2.46), (-1.26, -.24, 2.66), .41, TYRE, seg=32, bev=.06)
    for k in range(3): box((-.74 + k * .24, -.62, 2.40), (.19, .36, .46), (PLATE, RAW, PAINT)[k], .03, (0, .03 * k, 0))
    cyl((-.72, .25, 2.36), (.0, .40, 2.36), .19, CLOTH, seg=14, bev=.05); cyl((-.80, -.15, 2.34), (.02, -.10, 2.34), .15, CLOTH, seg=14, bev=.05)
    # tank and tools at the back, whips
    cyl((-2.98, -.72, 1.14), (-2.98, .72, 1.14), .21, STEEL, seg=24, bev=.04); tube([(-2.7, -.8, .8), (-3.2, -.8, .82), (-3.2, .8, .82), (-2.7, .8, .8)], .045, RAW)
    tube([(-2.72, .78, 1.5), (-2.98, .80, 2.6), (-3.36, .84, 3.32)], .014, DARK); tube([(-2.72, -.78, 1.5), (-2.90, -.80, 2.5), (-3.18, -.82, 3.05)], .014, DARK)
    prism([(-3.20, 3.02), (-3.80, 3.10), (-3.62, 2.94), (-3.92, 2.84), (-3.12, 2.78)], -.83, -.81, CLOTH, 0)

def far(kind):
    if kind == 0:                                                          # stripped pickup with a gunless watch tower
        for x in (-1.5, 1.4): wheel(x, -.9, .6, .4, -1); wheel(x, .9, .6, .4, 1)
        prism([(-2.4, .8), (-2.4, 1.3), (.1, 1.3), (.2, 1.95), (1.1, 1.95), (1.6, 1.35), (2.5, 1.2), (2.5, .8)], -.85, .85, DARK, .03)
        for x in (-2.0, -.7):
            for y in (-.6, .6): tube([(x, y, 1.3), (-1.35 + (x + 1.35) * .6, y * .7, 2.9)], .05, DARK)
        box((-1.35, 0, 2.95), (1.1, 1.0, .1), DARK); box((-1.35, 0, 3.2), (1.1, 1.0, .06), DARK); ball((-1.3, 0, 3.72), .17, DARK); box((-1.32, 0, 3.35), (.34, .5, .55), DARK, .08)
    else:                                                                  # long, low buggy with a tall engine
        for x in (-1.7, 1.7): wheel(x, -.95, .62 if x < 0 else .46, .4, -1); wheel(x, .95, .62 if x < 0 else .46, .4, 1)
        prism([(-2.0, .6), (-1.9, 1.1), (.2, 1.0), (2.2, .75), (2.2, .55)], -.4, .4, DARK, .03); box((-1.6, 0, 1.35), (.9, .6, .5), DARK)
        for y in (-.5, .5): tube([(-1.2, y, 1.0), (-.8, y, 1.85), (.0, y, 1.85), (.7, y, .95)], .05, DARK); tube([(-1.9, y, 1.4), (-2.6, y * 1.2, 2.2)], .07, DARK)
        ball((-.45, 0, 1.6), .17, DARK); box((-.5, 0, 1.25), (.35, .5, .5), DARK, .08)

def light(kind, rot, power, col, angle=.02):
    l = bpy.data.lights.new('l', kind); l.energy = power; l.color = col; l.angle = angle; o = bpy.data.objects.new('l', l); o.rotation_euler = [math.radians(a) for a in rot]; sc.collection.objects.link(o)
def setup(w, h, scale, look, az, el, k):
    sc.render.engine = 'CYCLES'; sc.cycles.samples = 160; sc.cycles.use_denoising = True
    try:
        p = bpy.context.preferences.addons['cycles'].preferences; p.compute_device_type = 'OPTIX'; p.get_devices(); [setattr(d, 'use', True) for d in p.devices]; sc.cycles.device = 'GPU'
    except Exception as e: print('CPU', e)
    sc.render.film_transparent = True; sc.render.resolution_x = w * k; sc.render.resolution_y = h * k; sc.view_settings.view_transform = 'Standard'
    c = bpy.data.cameras.new('c'); c.type = 'PERSP'; c.lens = 85; o = bpy.data.objects.new('c', c); sc.collection.objects.link(o); sc.camera = o
    d = scale / (36 / 85); a, e = math.radians(az), math.radians(el); look = Vector(look); o.location = look + Vector((math.sin(a) * math.cos(e), -math.cos(a) * math.cos(e), math.sin(e))) * d
    o.rotation_euler = (look - o.location).to_track_quat('-Z', 'Y').to_euler()
def clear():
    for o in list(bpy.data.objects): bpy.data.objects.remove(o)
    wheels.clear()
def shoot(name): sc.render.filepath = f'{out}/{name}.png'; bpy.ops.render.render(write_still=True)

w = bpy.data.worlds.new('w'); sc.world = w; w.use_nodes = True; bg = w.node_tree.nodes['Background']; bg.inputs[0].default_value = (1, .55, .28, 1); bg.inputs[1].default_value = .30
wagon()
bpy.ops.mesh.primitive_plane_add(size=60); g = bpy.context.object; g.is_shadow_catcher = False; g.visible_camera = False; g.data.materials.append(mat('sand', (.40, .20, .08), None, 0, 1, 0, 5, 0))
light('SUN', (60, 0, 142), 13, (1, .72, .42))                               # low sun behind, to the right
light('SUN', (58, 0, 18), 1.7, (1, .66, .46), .4)                          # light bounced by the sandstorm
setup(176, 104, 7.35, (-.22, 0, 1.52), 29, 6, 6)
for f in range(nframes):
    for q in wheels: q.rotation_euler.y = f * math.tau / 8 / 4
    shoot(f'wagon_{f}')
for k in (0, 1): clear(); far(k); light('SUN', (62, 0, 152), 4, (1, .7, .4)); setup(56, 36, 5.6, (0, 0, 1.75), 25, 4, 6); shoot(f'far_{k}')
