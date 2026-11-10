"""Rebuild the fitted local armor; Blender 5.x background script."""
import bpy, math, json
from pathlib import Path
from mathutils import Vector
from mathutils.bvhtree import BVHTree
from mathutils.kdtree import KDTree
ROOT=Path(r'C:/Users/samaj/RiderProjects/Ter')
OUT=ROOT/'ContentSource/VFX/ShieldArmor'
bpy.ops.wm.open_mainfile(filepath=str(OUT/'ShieldArmor_ShouldersForearms.blend'))
rig=bpy.data.objects['root']
bpy.ops.import_scene.fbx(filepath=str(ROOT/'Saved/ShieldArmor/SK_Top.fbx'))
bpy.context.view_layer.update()
refs=[o for o in bpy.context.scene.objects if o.type=='MESH' and not o.name.startswith('SK_ShieldArmor')]
for o in list(bpy.context.scene.objects):
 if o.type=='MESH' and o not in refs:bpy.data.objects.remove(o,do_unlink=True)
verts=[];faces=[];weights=[]
for o in refs:
 off=len(verts)
 for v in o.data.vertices:
  verts.append(o.matrix_world@v.co)
  weights.append({o.vertex_groups[g.group].name:g.weight for g in v.groups})
 faces.extend(tuple(off+i for i in p.vertices) for p in o.data.polygons)
 o.hide_render=True;o.hide_set(True)
bvh=BVHTree.FromPolygons(verts,faces)
kd=KDTree(len(verts))
for i,v in enumerate(verts):kd.insert(v,i)
kd.balance()
mats=[]
for name,col,metal,rough in [('RescueBlue',(.045,.075,.24,1),.8,.26),('Silver',(.48,.56,.65,1),.85,.22),('Recess',(.009,.015,.03,1),.4,.4)]:
 m=bpy.data.materials.new(name);m.diffuse_color=col;m.use_nodes=True
 bs=m.node_tree.nodes.get('Principled BSDF');bs.inputs['Base Color'].default_value=col;bs.inputs['Metallic'].default_value=metal;bs.inputs['Roughness'].default_value=rough
 mats.append(m)
parts=[]
def make(name,positions,polys,mat):
 mesh=bpy.data.meshes.new(name);mesh.from_pydata(positions,[],polys);mesh.update()
 o=bpy.data.objects.new(name,mesh);bpy.context.collection.objects.link(o)
 bpy.context.view_layer.objects.active=o;o.select_set(True)
 solid=o.modifiers.new('Plate thickness','SOLIDIFY');solid.thickness=.0032;solid.offset=-1
 bpy.ops.object.modifier_apply(modifier=solid.name)
 bevel=o.modifiers.new('Rounded machined edges','BEVEL');bevel.width=.001;bevel.segments=3
 bpy.ops.object.modifier_apply(modifier=bevel.name)
 o.data.materials.append(mats[mat])
 for p in o.data.polygons:p.use_smooth=True
 for v in o.data.vertices:
  near=kd.find_n(v.co,3);mixed={};total=0
  for _,idx,dist in near:
   f=1/max(dist,.001)**3;total+=f
   for bone,w in weights[idx].items():mixed[bone]=mixed.get(bone,0)+w*f
  best=sorted(mixed.items(),key=lambda x:-x[1])[:4];s=sum(w for _,w in best)
  for bone,w in best:
   group=o.vertex_groups.get(bone) or o.vertex_groups.new(name=bone)
   group.add([v.index],w/s,'REPLACE')
 for nameuv in ['UVMap','ArmorCell']:
  uv=o.data.uv_layers.new(name=nameuv)
  for l in uv.data:l.uv=(.5,.5) if nameuv=='ArmorCell' else (0,0)
 color=o.data.color_attributes.new(name='CellFinish',type='BYTE_COLOR',domain='CORNER')
 for c in color.data:c.color=mats[mat].diffuse_color
 mod=o.modifiers.new('Character skin weights','ARMATURE');mod.object=rig
 parts.append(o);o.select_set(False)
def panel(name,origin,axis,radial,start,length,angle):
 axis=axis.normalized();radial=(radial-axis*radial.dot(axis)).normalized();tangent=axis.cross(radial).normalized()
 radii=[]
 for i in range(17):
  row=[]
  for j in range(17):
   d=radial*math.cos((j/8-1)*angle)+tangent*math.sin((j/8-1)*angle)
   c=origin+axis*(start+length*i/16);cursor=c.copy();r=.035
   for step in range(16):
    hit=bvh.ray_cast(cursor,d,.18)[0]
    if hit is None or (hit-c).length>.13:break
    r=(hit-c).length;cursor=hit+d*.0002
   row.append(min(r,.105))
  radii.append(row)
 # Envelope the mechanical arm details instead of embossing their every bump.
 radii=[[max(radii[x][y] for x in range(max(0,i-1),min(17,i+2)) for y in range(max(0,j-1),min(17,j+2))) for j in range(17)] for i in range(17)]
 for iteration in range(5):
  radii=[[sum(radii[x][y] for x in range(max(0,i-1),min(17,i+2)) for y in range(max(0,j-1),min(17,j+2)))/((min(17,i+2)-max(0,i-1))*(min(17,j+2)-max(0,j-1))) for j in range(17)] for i in range(17)]
 def point(t,u,lift=0):
  # A swept lance outline, with rounded shoulders tapering toward both tips.
  width=(.18+.82*math.sin(math.pi*t)**.65)*(1-.22*t)
  a=u*angle*width+.10*math.sin(math.pi*t)
  d=radial*math.cos(a)+tangent*math.sin(a)
  c=origin+axis*(start+length*t)
  x=min(t*16,15.999);y=max(0,min((a/angle+1)*8,15.999));i,j=int(x),int(y);f,g=x-i,y-j
  r=(radii[i][j]*(1-g)+radii[i][j+1]*g)*(1-f)+(radii[i+1][j]*(1-g)+radii[i+1][j+1]*g)*f
  return c+d*(r+.0115+lift+.005*(1-u*u)*math.sin(math.pi*t))
 def patch(suffix,t0,t1,u0,u1,lift,mat,rows=24,cols=16):
  pos=[];pol=[]
  for i in range(rows+1):
   t=t0+(t1-t0)*i/rows
   for j in range(cols+1):pos.append(point(t,u0+(u1-u0)*j/cols,lift))
  for i in range(rows):
   for j in range(cols):
    k=i*(cols+1)+j;pol.append((k,k+cols+1,k+cols+2,k+1))
  make(name+suffix,pos,pol,mat)
 patch('_dark_underlay',0,1,-1,1,0,2)
 patch('_blue_crown',.025,.975,-.79,.79,.0016,0)
 for sign in [-1,1]:
  patch('_silver_swept_rail'+str(sign),.02,.96,min(sign*.84,sign*.98),max(sign*.84,sign*.98),.0026,1,24,3)
  # Recessed narrow lines separate the central crown from inset side facets.
  patch('_inset_facet'+str(sign),.20,.77,min(sign*.38,sign*.71),max(sign*.38,sign*.71),.003,0,16,5)
 patch('_central_keel',.12,.89,-.055,.055,.006,1,24,2)
 # Tiny end seams expose a dark backing rather than emissive decorative strips.
 for t in [.18,.80]:patch('_cross_seam'+str(t),t,t+.009,-.70,.70,.0037,2,1,12)
def head(n):return rig.matrix_world@rig.data.bones[n].head_local
for side,sgn in [('l',1),('r',-1)]:
 upper,elbow,hand=[head(n+'_'+side) for n in ['upperarm','lowerarm','hand']]
 panel('Shoulder_'+side,upper,elbow-upper,Vector((sgn,-.25,.4)),-.022,.116,1.16)
 panel('Forearm_'+side,elbow,hand-elbow,Vector((sgn,-.8,.15)),.035,.183,1.03)
 knee,ankle=head('calf_'+side),head('foot_'+side)
 panel('OuterKnee_'+side,knee,ankle-knee,Vector((sgn*.6,-1,0)),-.019,.080,.69)
 panel('Shin_'+side,knee,ankle-knee,Vector((sgn*.1,-1,0)),.102,.235,.72)
 panel('Scapula_'+side,Vector((sgn*.075,.035,1.36)),Vector((sgn*.10,0,-1)),Vector((0,1,0)),0,.135,.61)
bpy.ops.object.select_all(action='DESELECT')
for o in parts:o.select_set(True)
bpy.context.view_layer.objects.active=parts[0];bpy.ops.object.join()
armor=bpy.context.object;armor.name='SK_ShieldArmor_RescueLocal'
armor.parent=rig;armor.matrix_parent_inverse=rig.matrix_world.inverted()
# Keep one skin deformer after joining.
for mod in list(armor.modifiers)[1:]:armor.modifiers.remove(mod)
bpy.ops.wm.save_as_mainfile(filepath=str(OUT/'ShieldArmor_RescueLocal.blend'))
bpy.ops.object.select_all(action='DESELECT');armor.select_set(True);rig.hide_set(False);rig.select_set(True)
bpy.ops.export_scene.fbx(filepath=str(OUT/'SK_ShieldArmor_RescueLocal.fbx'),use_selection=True,add_leaf_bones=False,bake_anim=False,axis_forward='-Y',axis_up='Z',use_armature_deform_only=False,mesh_smooth_type='FACE')
print('ARMOR_RESULT',len(armor.data.vertices),len(armor.data.polygons),len(armor.vertex_groups))
for o in refs:o.hide_set(False);o.hide_render=False
bpy.ops.object.camera_add(location=(2,-4,2))
cam=bpy.context.object;target=Vector((0,0,.78));cam.rotation_euler=(target-cam.location).to_track_quat('-Z','Y').to_euler();cam.data.type='ORTHO';cam.data.ortho_scale=1.55
s=bpy.context.scene;s.camera=cam;s.render.engine='BLENDER_WORKBENCH';s.display.shading.light='STUDIO';s.display.shading.color_type='MATERIAL';s.display.shading.show_cavity=True
s.render.resolution_x=1100;s.render.resolution_y=1400;s.render.resolution_percentage=100
for label,loc in [('front',(2,-4,2)),('back',(-2,4,2))]:
 cam.location=loc;cam.rotation_euler=(target-cam.location).to_track_quat('-Z','Y').to_euler();s.render.filepath=str(OUT/('RescueLocal_'+label+'.png'));bpy.ops.render.render(write_still=True)
