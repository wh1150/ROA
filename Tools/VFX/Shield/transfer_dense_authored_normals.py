"""Transport source face/bevel/gap normals; do not replace them with radial normals."""
import json
from pathlib import Path
import numpy as np
folder=Path(__file__).parent
s=json.loads((folder/'mesh_analysis.json').read_text())
b=json.loads((folder/'dense_tile_buffers.json').read_text())
origin=np.array(s['summary']['bounds_origin'])
p=np.array([p for t in s['triangles'] for p in t['p']])-origin
p/=np.linalg.norm(p,axis=1)[:,None]
n=np.array([n for t in s['triangles'] for n in t['n']])
c=np.array([c for t in s['triangles'] for c in t['c']])
target=np.array(b['vertices']);target/=np.linalg.norm(target,axis=1)[:,None]
colors=np.array(b['colors']);result=np.zeros_like(target)
source_class=(c[:,0]>.5).astype(int)+(c[:,1]>.5).astype(int)
target_class=(colors[:,0]>.5).astype(int)+(colors[:,1]>.5).astype(int)
for kind in (0,1,2):
 ids=np.flatnonzero(target_class==kind)
 src=np.flatnonzero(source_class==kind)
 for start in range(0,len(ids),256):
  batch=ids[start:start+256];dest=target[batch]
  chosen=src[(dest@p[src].T).argmax(axis=1)]
  a=p[chosen];normal=n[chosen];v=np.cross(a,dest);cos=np.sum(a*dest,axis=1)
  rotated=normal+np.cross(v,normal)+np.cross(v,np.cross(v,normal))/np.maximum(1e-8,1+cos[:,None])
  result[batch]=rotated/np.linalg.norm(rotated,axis=1)[:,None]
assert np.isfinite(result).all()
b['normals']=result.tolist()
(folder/'dense_tile_buffers.json').write_text(json.dumps(b))
print({'normal_source':'original mesh by face/bevel/gap class','vertices':len(result)})
