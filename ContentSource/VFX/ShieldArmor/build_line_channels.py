"""Generate fitted hard-surface shield plates in the SchoolGirl reference pose."""
from pathlib import Path
import json
import math
import bpy
from mathutils import Vector
from mathutils.bvhtree import BVHTree
from mathutils.kdtree import KDTree

root = Path(r'C:/Users/samaj/RiderProjects/Ter')
source = root / 'ContentSource/VFX/ShieldArmor'
out = root / 'Saved/ShieldArmor/LineChannels'
out.mkdir(exist_ok=True)
bpy.ops.wm.open_mainfile(filepath=str(source / 'ShieldArmor_ShouldersForearms.blend'))
rig = bpy.data.objects['root']
for obj in list(bpy.context.scene.objects):
    if obj.type == 'MESH' and obj.name.startswith('SK_ShieldArmor'):
        bpy.data.objects.remove(obj, do_unlink=True)
bpy.context.view_layer.update()
shirt = [o for o in bpy.context.scene.objects if o.type == 'MESH' and o.name.startswith('SK_Top_2')]
arms = [o for o in bpy.context.scene.objects if o.type == 'MESH' and o.name.startswith('Sk_Arms_Cyber')]
legs = [o for o in bpy.context.scene.objects if o.type == 'MESH' and o.name.startswith('SK_Socks_Long')]
assert shirt and arms and legs

class FitSurface:
    def __init__(self, objects):
        self.points, self.weights, polygons = [], [], []
        for obj in objects:
            offset = len(self.points)
            self.points.extend(obj.matrix_world @ v.co for v in obj.data.vertices)
            self.weights.extend({obj.vertex_groups[g.group].name: g.weight for g in v.groups} for v in obj.data.vertices)
            polygons.extend(tuple(offset + i for i in p.vertices) for p in obj.data.polygons)
        self.bvh = BVHTree.FromPolygons(self.points, polygons)
        self.kd = KDTree(len(self.points))
        for index, point in enumerate(self.points):
            self.kd.insert(point, index)
        self.kd.balance()

    def skin(self, point):
        result = {}
        for _, index, distance in self.kd.find_n(point, 4):
            factor = 1 / max(.0018, distance) ** 3
            for bone, weight in self.weights[index].items():
                result[bone] = result.get(bone, 0) + weight * factor
        best = sorted(result.items(), key=lambda pair: pair[1], reverse=True)[:4]
        total = sum(weight for _, weight in best)
        return [(bone, weight / total) for bone, weight in best]

    def radial(self, center, direction, maximum):
        cursor = center
        radius = 0
        for _ in range(12):
            point = self.bvh.ray_cast(cursor, direction, maximum - radius)[0]
            if point is None:
                break
            radius = (point - center).dot(direction) + .00015
            if radius >= maximum:
                break
            cursor = center + direction * radius
        return radius

shoulder_surface = FitSurface(shirt + arms)
arm_surface = FitSurface(arms)
leg_surface = FitSurface(legs)
back_surface = FitSurface(shirt)

# Use the existing FBX slot names so Unreal retains the hidden base materials on reimport.
finishes = [
    ('Recess_001', (.047, .058, .084, 1), .15, .52),
    ('RescueBlue', (.32, .395, .52, 1), .32, .33),
    ('Silver', (.055, .22, .46, 1), .24, .30),
]
mats = []
for name, color, metallic, roughness in finishes:
    mat = bpy.data.materials.get(name) or bpy.data.materials.new(name)
    mat.diffuse_color = color
    mat.use_nodes = True
    bsdf = mat.node_tree.nodes.get('Principled BSDF')
    bsdf.inputs['Base Color'].default_value = color
    bsdf.inputs['Metallic'].default_value = metallic
    bsdf.inputs['Roughness'].default_value = roughness
    mats.append(mat)

parts = []
fit_stats = {}
def plate(name, sample, shape, surface, material, lift, depth=.0015, bevel=.00065, ridge=0, u_range=(-1, 1)):
    points, directions, anchors, uv_coords, faces = [], [], [], [], []
    cross = (0, .18, .36, .5, .64, .82, 1)
    for t, low, high in shape:
        for s in cross:
            u = low + (high - low) * s
            u = u_range[0] + (u_range[1] - u_range[0]) * (u + 1) * .5
            point, normal = sample(t, u)
            faceting = max(0, 1 - abs(s - .50) * 2) * min(1, t * 13, (1-t)*13)
            points.append(point + normal * (lift + ridge * faceting))
            directions.append(normal)
            anchors.append(point)
            uv_coords.append((s, t))
    stride = len(cross)
    for i in range(len(shape)-1):
        for j in range(stride-1):
            a = i*stride+j
            face = (a, a+stride, a+stride+1, a+1)
            if (points[face[1]]-points[a]).cross(points[face[3]]-points[a]).dot(directions[a]) < 0:
                face = tuple(reversed(face))
            faces.append(face)
    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata(points, [], faces)
    mesh.update()
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.collection.objects.link(obj)
    mesh.materials.append(mats[material])
    for i, anchor in enumerate(anchors):
        for bone, weight in surface.skin(anchor):
            group = obj.vertex_groups.get(bone) or obj.vertex_groups.new(name=bone)
            group.add([i], weight, 'REPLACE')
    uv = mesh.uv_layers.new(name='UVMap')
    marker = mesh.uv_layers.new(name='ShieldArmorMarker')
    color = mesh.color_attributes.new(name='CellFinish', type='BYTE_COLOR', domain='CORNER')
    for loop in mesh.loops:
        uv.data[loop.index].uv = uv_coords[loop.vertex_index]
        marker.data[loop.index].uv = (3.25, 2.75)
        color.data[loop.index].color = finishes[material][1]
    bpy.ops.object.select_all(action='DESELECT')
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    solid = obj.modifiers.new('Plate thickness', 'SOLIDIFY')
    solid.thickness = depth
    solid.offset = -1
    bpy.ops.object.modifier_apply(modifier=solid.name)
    rounded = obj.modifiers.new('Machined bevels', 'BEVEL')
    rounded.width = bevel
    rounded.segments = 2
    rounded.limit_method = 'ANGLE'
    rounded.angle_limit = .34
    bpy.ops.object.modifier_apply(modifier=rounded.name)
    mod = obj.modifiers.new('Character skeleton', 'ARMATURE')
    mod.object = rig
    parts.append(obj)
    fit_stats[name] = {'vertices': len(obj.data.vertices), 'weight_groups': len(obj.vertex_groups), 'area': sum(p.area for p in obj.data.polygons)}

def bone(name):
    return rig.matrix_world @ rig.data.bones[name].head_local

def limb(surface, origin, end, radial, start, length, spread, fallback, angle_bias=0):
    axis = (end - origin).normalized()
    radial = (radial - axis * radial.dot(axis)).normalized()
    tangent = axis.cross(radial).normalized()
    rows, cols = 19, 23
    radii = []
    def direction(angle):
        return radial * math.cos(angle) + tangent * math.sin(angle)
    for i in range(rows):
        center = origin + axis*(start+length*i/(rows-1))
        radii.append([surface.radial(center, direction(spread*(2*j/(cols-1)-1)+angle_bias), .122) for j in range(cols)])
    # Smooth a local outer envelope so original fittings do not emboss their details through the plate.
    for k in range(3):
        next_rows = []
        for i in range(rows):
            row = []
            for j in range(cols):
                near = [radii[x][y] for x in range(max(0,i-1),min(rows,i+2))
                        for y in range(max(0,j-1),min(cols,j+2)) if radii[x][y] > .003]
                row.append((max(near)*.55 + sum(near)/len(near)*.45 if k == 0 else sum(near)/len(near)) if near else fallback)
            next_rows.append(row)
        radii = next_rows
    def sample(t, u):
        center = origin + axis*(start+length*t)
        x, y = min(t*(rows-1), rows-1.001), min(max((u+1)*(cols-1)*.5,0), cols-1.001)
        i, j = int(x), int(y)
        f, g = x-i, y-j
        radius = (radii[i][j]*(1-g)+radii[i][j+1]*g)*(1-f)+(radii[i+1][j]*(1-g)+radii[i+1][j+1]*g)*f
        normal = direction(spread*u+angle_bias)
        raw = surface.radial(center, normal, .122)
        return center + normal * max(radius, raw), normal
    return sample


def channel(label, sample, surface, coordinates, lift, width=.0010, active=True):
    # Cubic Bezier ribbons following the fitted plate. Alpha marks only the energy inlay.
    points=[]
    for segment in coordinates:
        for i in range(25):
            f=i/24
            t,u=sum((Vector(c)*w for c,w in zip(segment,[(1-f)**3,3*(1-f)**2*f,3*(1-f)*f*f,f**3])),Vector((0,0)))
            p,n=sample(t,u)
            points.append((p+n*lift,n))
    for _ in range(3):
        points=[points[0]]+[((points[i-1][0]+points[i][0]*4+points[i+1][0])/6,points[i][1]) for i in range(1,len(points)-1)]+[points[-1]]
    verts=[]
    for i,(p,n) in enumerate(points):
        tangent=points[min(i+1,len(points)-1)][0]-points[max(0,i-1)][0]
        side=tangent.cross(n).normalized()*width
        verts.extend([p-side,p+side])
    mesh=bpy.data.meshes.new(label)
    mesh.from_pydata(verts,[],[(2*i,2*i+1,2*i+3,2*i+2) for i in range(len(points)-1)])
    mesh.update()
    obj=bpy.data.objects.new(label,mesh);bpy.context.collection.objects.link(obj)
    mesh.materials.append(mats[0])
    for i,p in enumerate(verts):
        for b,w in surface.skin(p):
            g=obj.vertex_groups.get(b) or obj.vertex_groups.new(name=b);g.add([i],w,'REPLACE')
    uv=mesh.uv_layers.new(name='UVMap');mark=mesh.uv_layers.new(name='ShieldArmorMarker')
    col=mesh.color_attributes.new(name='CellFinish',type='BYTE_COLOR',domain='CORNER')
    for loop in mesh.loops:
        uv.data[loop.index].uv=(loop.vertex_index%2,loop.vertex_index/(len(verts)-1))
        mark.data[loop.index].uv=(3.25,2.75)
        col.data[loop.index].color=(.035,.045,.075,0 if active else 1)
    mod=obj.modifiers.new('Character skeleton','ARMATURE');mod.object=rig
    parts.append(obj)

def ornament(label,sample,surface,lift):
    paths=[
       [[(.13,-.37),(.38,-.40),(.75,-.38),(.80,-.10)],[(.80,-.10),(.81,.10),(.69,.16),(.56,.15)]],
       [[(.18,.27),(.34,.25),(.55,.24),(.64,.44)],[(.64,.44),(.67,.58),(.55,.60),(.43,.58)]],
       [[(.30,-.35),(.33,-.08),(.30,.02),(.21,.04)]],
       [[(.52,-.35),(.56,-.10),(.52,.03),(.42,.04)]],
    ]
    for i,path in enumerate(paths):
        channel(label+'_Groove'+str(i),sample,surface,path,lift+.002,.0025,False)
        channel(label+'_Energy'+str(i),sample,surface,path,lift+.00235,.0015,True)

def aperture(label,sample,surface):
    center,normal=sample(.73,.05)
    center+=normal*.008
    bpy.ops.mesh.primitive_cylinder_add(vertices=64,radius=.0115,depth=.065,location=center)
    cutter=bpy.context.object;cutter.rotation_euler=normal.to_track_quat('Z','Y').to_euler()
    for obj in list(parts):
        if not obj.name.startswith(label):continue
        bpy.context.view_layer.objects.active=obj
        mod=obj.modifiers.new('Open circular aperture','BOOLEAN');mod.operation='DIFFERENCE';mod.solver='EXACT';mod.object=cutter
        bpy.ops.object.modifier_apply(modifier=mod.name)
    bpy.data.objects.remove(cutter,do_unlink=True)
    # Thin segmented-looking rim is actual geometry, with the same line activation.
    tangent=normal.cross(Vector((0,0,1))).normalized();bitangent=normal.cross(tangent)
    def ring(t,u):
        a=t*math.tau
        return center+(tangent*math.cos(a)+bitangent*math.sin(a))*.0128,normal
    path=[[(0,0),(.333333,0),(.666667,0),(1,0)]]
    channel(label+'_ApertureBezel',ring,surface,path,.001,.0021,False)
    channel(label+'_ApertureEnergy',ring,surface,path,.0013,.00065,True)

# The profiles leave exposed joints and use broad, clipped planes.
shoulder_outline = [(0,-.44,.50),(.10,-.83,.85),(.31,-1,1),(.64,-1,1),(.82,-.83,.91),(1,-.56,.66)]
arm_outline = [(0,-.30,.48),(.12,-.76,.81),(.30,-1,1),(.55,-.86,.92),(.81,-.68,.70),(1,-.48,.55)]
shin_outline = [(0,-.43,.55),(.13,-.83,.80),(.31,-1,1),(.56,-.84,.89),(.83,-.63,.66),(1,-.43,.51)]
def trim(profile, begin, end, scale):
    return [(begin + (end-begin)*t, lo*scale, hi*scale) for t,lo,hi in profile]
strip = [(0,-.45,.45),(.10,-.95,.95),(.90,-.95,.95),(1,-.45,.45)]
for side, sign in [('l',1),('r',-1)]:
    upper, elbow, hand = [bone(j+'_'+side) for j in ('upperarm','lowerarm','hand')]
    shoulder = limb(shoulder_surface,upper,elbow,Vector((sign,.12,.82)),-.040,.195,1.91,.055)
    forearm = limb(arm_surface,elbow,hand,Vector((sign,.12,.23)),.030,.196,1.53,.036)
    knee, ankle = [bone(j+'_'+side) for j in ('calf','foot')]
    shin = limb(leg_surface,knee,ankle,Vector((sign*.72,-1,.04)),.060,.322,1.48,.043)
    for name,sample,outline,surface,clearance,ridge in [
        ('Shoulder',shoulder,shoulder_outline,shoulder_surface,.0050,.0062),
        ('Forearm',forearm,arm_outline,arm_surface,.0043,.0045),
        ('Shin',shin,shin_outline,leg_surface,.0043,.0045),
    ]:
        label = name + '_' + side
        plate(label+'_GraphiteFrame',sample,outline,surface,0,clearance,ridge=ridge*.58)
        plate(label+'_CeramicFace',sample,trim(outline,.045,.89,.87),surface,1,clearance+.0025,ridge=ridge)
        plate(label+'_EdgeInlay',sample,trim(strip,.21,.66,1),surface,2,clearance+.0030,depth=.0007,bevel=.00025,u_range=(.756,.80))
        if name == 'Forearm':
            plate(label+'_Cuff',sample,trim(strip,.88,.99,.60),surface,1,clearance+.0024,ridge=.001)
        if name in ('Shoulder','Forearm'):
            ornament(label,sample,surface,clearance+.0025+ridge+.0006)
        if name == 'Forearm':
            aperture(label,sample,surface)

def back(x, z):
    direction = Vector((0,-1,0))
    point = back_surface.bvh.ray_cast(Vector((x,.27,z)),direction,.30)[0]
    if point is None:
        point = back_surface.bvh.find_nearest(Vector((x,.11,z)))[0]
        point = Vector((x, point.y, z))
    return point, Vector((0,1,0))

for side, sign in [('l',1),('r',-1)]:
    def back_panel(t,u):
        x = sign*(.019 + .150*t)
        middle = 1.303 + .060*t
        return back(x,middle + .077*u)
    rear_shape = [(0,-.48,.44),(.10,-.68,.62),(.30,-.98,.78),(.49,-.94,.86),(.76,-.63,1),(.91,-.44,.83),(1,-.26,.54)]
    plate('Scapula_'+side+'_GraphiteFrame',back_panel,rear_shape,back_surface,0,.0055,ridge=.0022)
    plate('Scapula_'+side+'_CeramicFace',back_panel,trim(rear_shape,.04,.965,.84),back_surface,1,.0085,ridge=.0038)
    plate('Scapula_'+side+'_Inlay',back_panel,trim(strip,.26,.83,1),back_surface,2,.0091,depth=.00075,bevel=.0002,u_range=(.69,.74))

def bridge(t,u):
    return back((t-.5)*.083,1.291+.024*u+.012*abs(t-.5)*2)
joint_shape = [(0,-.36,.46),(.13,-.78,.83),(.38,-.9,.90),(.63,-.90,.90),(.88,-.78,.83),(1,-.36,.46)]
plate('BackBridge_GraphiteRail',bridge,joint_shape,back_surface,0,.0060,ridge=.0010)
plate('BackBridge_CeramicLatch',bridge,trim(joint_shape,.07,.93,.69),back_surface,1,.0080,ridge=.0015)
plate('BackBridge_RecessedInlay',bridge,trim(strip,.12,.88,1),back_surface,2,.0087,depth=.0007,bevel=.0002,u_range=(-.16,-.075))

bpy.ops.object.select_all(action='DESELECT')
for obj in parts: obj.select_set(True)
bpy.context.view_layer.objects.active = parts[0]
bpy.ops.object.join()
armor = bpy.context.object
armor.name = 'SK_ShieldArmor_RescueLocal'
armor.parent = rig
armor.matrix_parent_inverse = rig.matrix_world.inverted()
assert len(armor.data.uv_layers) == 2 and len(armor.data.color_attributes) == 1
oldm=list(armor.data.materials)
indices=[mats.index(oldm[p.material_index]) if oldm[p.material_index] in mats else 0 for p in armor.data.polygons]
armor.data.materials.clear()
for mat in mats: armor.data.materials.append(mat)
for poly,index in zip(armor.data.polygons,indices): poly.material_index=index
assert len(armor.data.materials)==3
for vertex in armor.data.vertices:
    best = sorted(((group.group, group.weight) for group in vertex.groups if group.weight > .001),
                  key=lambda pair: pair[1], reverse=True)[:4]
    if not best:
        best = [(armor.vertex_groups[name].index, weight) for name, weight in shoulder_surface.skin(vertex.co)]
    total = sum(weight for _, weight in best)
    for group in list(vertex.groups):
        armor.vertex_groups[group.group].remove([vertex.index])
    for group, weight in best:
        assert armor.vertex_groups[group].name in rig.data.bones
        armor.vertex_groups[group].add([vertex.index], weight / total, 'REPLACE')
print('ARMOR_MESH',len(armor.data.vertices),len(armor.data.polygons),len(armor.vertex_groups), flush=True)
(out/'fit.json').write_text(json.dumps(fit_stats,indent=2))
for obj in shirt+arms+legs:
    obj.hide_render=True
    obj.hide_set(True)
bpy.context.preferences.filepaths.save_version = 0
bpy.ops.wm.save_as_mainfile(filepath=str(out/'ShieldArmor_RescueLocal.blend'))
rig.hide_set(False)
rig.select_set(True)
bpy.ops.export_scene.fbx(filepath=str(out/'SK_ShieldArmor_RescueLocal.fbx'),use_selection=True,
    add_leaf_bones=False,bake_anim=False,axis_forward='-Y',axis_up='Z',use_armature_deform_only=False,mesh_smooth_type='FACE')
