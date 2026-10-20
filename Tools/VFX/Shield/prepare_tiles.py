"""Prepare a normalized copy of the authored shield, preserving UV0 and colors."""
import json, math
from pathlib import Path
from collections import defaultdict
import numpy as np

root=Path(__file__).parent
data=json.loads((root/'mesh_analysis.json').read_text())
triangles=data['triangles']
origin=np.array(data['summary']['bounds_origin'])
radius=data['summary']['radius']
groups=defaultdict(list)
for i,t in enumerate(triangles):
    if min(c[1] for c in t['c'])>.9:
        groups[tuple(round(x,3) for x in t['n'][0])].append(i)
centers=[]
for ids in groups.values():
    points=np.unique(np.round([p for i in ids for p in triangles[i]['p']],5),axis=0)
    centers.append(points.mean(axis=0))
centers=np.array(centers)
directions=centers-origin
directions/=np.linalg.norm(directions,axis=1)[:,None]
buffers={'vertices':[],'normals':[],'uv0':[],'uv1':[],'uv2':[],'colors':[],'triangles':[]}
for t in triangles:
    d=np.mean(t['p'],axis=0)-origin
    index=int(np.argmax(directions@d))
    center=(centers[index]-origin)/radius
    seed=(math.sin(index*19.173+1.7)*43758.5453)%1
    base=len(buffers['vertices'])
    for p,n,uv,c in zip(t['p'],t['n'],t['uv'],t['c']):
        buffers['vertices'].append(((np.array(p)-origin)/radius).tolist())
        buffers['normals'].append(n);buffers['uv0'].append(uv)
        buffers['uv1'].append(center[:2].tolist())
        buffers['uv2'].append([float(center[2]),seed]);buffers['colors'].append(c)
    buffers['triangles'].append([base,base+1,base+2])
buffers['tile_count']=len(centers)
(root/'tile_buffers.json').write_text(json.dumps(buffers))
normals=np.array([n for t in triangles for n in t['n']])
points=np.array([p for t in triangles for p in t['p']])-origin
radial_dot=np.sum(normals*points,axis=1)/np.maximum(np.linalg.norm(points,axis=1),1e-8)
report={'source_origin':origin.tolist(),'source_radius':radius,'tile_count':len(centers),'source_uv0_preserved':True,'normalized_radius':1,'normal_radial_dot_min':float(radial_dot.min()),'normal_radial_dot_mean':float(radial_dot.mean()),'added_uv1':'tile center XY','added_uv2':'tile center Z, stable random seed'}
(root/'geometry_report.json').write_text(json.dumps(report,indent=2))
print(report)
