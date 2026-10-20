"""Build a closed icosphere-dual shield: 630 hexagons and 12 pentagons.

UV0 reuses the authored per-panel UV shapes; UV1/2 retain fragment pivots.
Run offline with numpy. Does not change the user's source mesh.
"""
import json, math, itertools
from pathlib import Path
from collections import defaultdict, Counter
import numpy as np

root=Path(__file__).parent
def unit(v):return v/np.linalg.norm(v)
phi=(1+math.sqrt(5))/2
vertices=[]
for a,b in itertools.product((-1,1),repeat=2):
    vertices += [[0,a,b*phi],[a,b*phi,0],[b*phi,0,a]]
vertices=[unit(np.array(v,dtype=float)) for v in vertices]
faces=[]
for a,b,c in itertools.combinations(range(12),3):
    n=np.cross(vertices[b]-vertices[a],vertices[c]-vertices[a])
    side=np.array([np.dot(n,v-vertices[a]) for v in vertices])
    if side.max()<1e-8 or side.min()>-1e-8:
        if np.dot(n,vertices[a])<0:b,c=c,b
        faces.append((a,b,c))
assert len(faces)==20
for _ in range(3):
    cache={}
    def midpoint(a,b):
        key=tuple(sorted((a,b)))
        if key not in cache:
            cache[key]=len(vertices);vertices.append(unit(vertices[a]+vertices[b]))
        return cache[key]
    refined=[]
    for a,b,c in faces:
        ab,bc,ca=midpoint(a,b),midpoint(b,c),midpoint(c,a)
        refined += [(a,ab,ca),(b,bc,ab),(c,ca,bc),(ab,bc,ca)]
    faces=refined
dual=[unit(sum(vertices[i] for i in f)) for f in faces]
adj=defaultdict(list)
for i,f in enumerate(faces):
    for v in f:adj[v].append(i)

# Recover each original white face's ordered UV polygon.
source=json.loads((root/'mesh_analysis.json').read_text())
groups=defaultdict(list)
for t in source['triangles']:
    if min(c[1] for c in t['c'])>.9:groups[tuple(round(x,3) for x in t['n'][0])].append(t)
templates=defaultdict(list)
origin=np.array(source['summary']['bounds_origin'])
for ts in groups.values():
    pairs={tuple(round(x,5) for x in p):uv for t in ts for p,uv in zip(t['p'],t['uv'])}
    points=np.array(list(pairs)); center=points.mean(axis=0); normal=unit(center-origin)
    x=unit(points[0]-center);y=np.cross(normal,x)
    order=np.argsort([math.atan2(np.dot(p-center,y),np.dot(p-center,x)) for p in points])
    uv=np.array([pairs[tuple(p)] for p in points[order]])
    templates[len(points)].append((normal,uv))

buf={k:[] for k in ('vertices','normals','uv0','uv1','uv2','uv3','colors','triangles')}
white=[1,1,1,1];red=[1,0,0,1];black=[0,0,0,1]
counts=Counter()
for tile,center in enumerate(vertices):
    x=unit(np.cross(center,np.array([0,0,1]) if abs(center[2])<.9 else np.array([0,1,0])))
    y=np.cross(center,x)
    ids=sorted(adj[tile],key=lambda i:math.atan2(np.dot(dual[i]-center,y),np.dot(dual[i]-center,x)))
    polygon=[dual[i] for i in ids];n=len(polygon);counts[n]+=1
    _,uv=max(templates[n],key=lambda t:np.dot(t[0],center))
    uvcenter=uv.mean(axis=0)
    seed=(math.sin(tile*19.173+1.7)*43758.5453)%1
    def pos(i,s):return unit(center*(1-s)+polygon[i]*s)
    def tex(i,s):return uvcenter*(1-s)+uv[i]*s
    def triangle(ps,uvs,cs):
        base=len(buf['vertices'])
        if np.dot(np.cross(ps[1]-ps[0],ps[2]-ps[0]),center)<0:
            ps=[ps[0],ps[2],ps[1]];uvs=[uvs[0],uvs[2],uvs[1]];cs=[cs[0],cs[2],cs[1]]
        for p,u,c in zip(ps,uvs,cs):
            buf['vertices'].append(p.tolist());buf['normals'].append(unit(p).tolist())
            buf['uv0'].append(u.tolist());buf['uv1'].append(center[:2].tolist())
            buf['uv2'].append([float(center[2]),seed]);buf['colors'].append(c)
            buf['uv3'].append([max(0,c[0]-c[1]),c[0]])
        buf['triangles'].append([base,base+1,base+2])
    for i in range(n):
        j=(i+1)%n
        triangle([center,pos(i,.94),pos(j,.94)],[uvcenter,tex(i,.94),tex(j,.94)],[white]*3)
        for inner,outer,ci,co in ((.94,.975,white,red),(.975,1,red,black)):
            triangle([pos(i,inner),pos(i,outer),pos(j,outer)], [tex(i,inner),tex(i,outer),tex(j,outer)],[ci,co,co])
            triangle([pos(i,inner),pos(j,outer),pos(j,inner)], [tex(i,inner),tex(j,outer),tex(j,inner)],[ci,co,ci])
assert counts=={5:12,6:630},counts
assert all(np.isfinite(np.array(buf[k])).all() for k in buf)
buf['tile_count']=len(vertices)
(root/'dense_tile_buffers.json').write_text(json.dumps(buf))
report={'panels':len(vertices),'hexagons':counts[6],'pentagons':counts[5],'triangles':len(buf['triangles']),
        'relative_cell_width':math.sqrt(272/len(vertices)),'uv0':'authored per-panel UV shapes remapped','uv1_uv2':'individual fragment pivots'}
(root/'dense_geometry_report.json').write_text(json.dumps(report,indent=2))
print(report)

# Apply the measured authored face/border UV layout after creating geometry.
import runpy
runpy.run_path(str(root/"prepare_authored_dense_uv.py"),run_name="__main__")
