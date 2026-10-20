"""Transfer the authored face-compressed / border-expanded UV chart to dense cells."""
import json,math
from pathlib import Path
from collections import defaultdict
import numpy as np
root=Path(__file__).parent
s=json.loads((root/'mesh_analysis.json').read_text());origin=np.array(s['summary']['bounds_origin'])
groups=defaultdict(list);black=[];blackuv=[]
for t in s['triangles']:
 if min(c[1] for c in t['c'])>.9:groups[tuple(round(x,3) for x in t['n'][0])].append(t)
 for p,u,c in zip(t['p'],t['uv'],t['c']):
  if c[0]<.1:black.append(p);blackuv.append(u)
black=np.array(black);blackuv=np.array(blackuv)
matrices=[];charts=[];ratios=[]
for ts in groups.values():
 pairs={tuple(round(x,5) for x in p):u for t in ts for p,u in zip(t['p'],t['uv'])}
 points=np.array(list(pairs));wc=points.mean(0);normal=wc-origin;normal/=np.linalg.norm(normal)
 x=points[0]-wc;x/=np.linalg.norm(x);y=np.cross(normal,x)
 order=np.argsort([math.atan2(np.dot(p-wc,y),np.dot(p-wc,x)) for p in points]);points=points[order]
 faceuv=np.array([pairs[tuple(p)] for p in points]);uvcenter=faceuv.mean(0)
 corners=[];corneruv=[]
 for p in points:
  distances=np.sum((black-p)**2,axis=1);ids=np.flatnonzero(distances<distances.min()+.001)
  i=min(ids,key=lambda k:abs(blackuv[k,0]-uvcenter[0]))
  direction=black[i]-origin;direction/=np.linalg.norm(direction);corners.append(direction)
  u=blackuv[i].copy();u[0]+=round(uvcenter[0]-u[0]);corneruv.append(u)
 corners=np.array(corners);corneruv=np.array(corneruv)
 ratios.append(np.linalg.norm(faceuv-faceuv.mean(0))/max(1e-6,np.linalg.norm(corneruv-corneruv.mean(0))))
 for i in range(len(corners)):
  matrix=np.column_stack([normal,corners[i],corners[(i+1)%len(corners)]])
  if abs(np.linalg.det(matrix))<1e-8:continue
  matrices.append(np.linalg.inv(matrix));charts.append([uvcenter,corneruv[i],corneruv[(i+1)%len(corners)]])
matrices=np.array(matrices);charts=np.array(charts)
def sample(points):
 unique,restore=np.unique(np.round(points,7),axis=0,return_inverse=True);unique/=np.linalg.norm(unique,axis=1)[:,None]
 values=[];worst=1
 for start in range(0,len(unique),256):
  weights=np.einsum('tij,pj->tpi',matrices,unique[start:start+256]);total=weights.sum(2)
  weights/=np.maximum(total[:,:,None],1e-8)
  score=weights.min(2);score[total<=0]=-1e10
  choice=score.argmax(0);p=np.arange(len(choice));chosen=weights[choice,p]
  worst=min(worst,float(score[choice,p].min()))
  values.extend(np.einsum('pi,pij->pj',chosen,charts[choice]))
 return np.array(values)[restore],worst
p=root/'dense_tile_buffers.json';b=json.loads(p.read_text())
vertices=np.array(b['vertices']);centers=np.column_stack([np.array(b['uv1']),np.array(b['uv2'])[:,0]])
uv,worst=sample(vertices);centeruv,_=sample(centers)
# Source face UVs are deliberately tiny islands. Retain that scale relative
# to each cell's expanded border chart, instead of using border UVs on faces.
ratio=float(np.median(ratios));delta=uv-centeruv;delta[:,0]-=np.round(delta[:,0])
face=np.array(b['colors'])[:,1]>.9
uv[face]=centeruv[face]+delta[face]*ratio
for tri in b['triangles']:
 if np.ptp(uv[tri,0])>.5:
  base=uv[tri[0],0]
  for i in tri:uv[i,0]+=round(base-uv[i,0])
b['uv0']=uv.tolist();p.write_text(json.dumps(b))
report={'source':'SM_TerShield UV0','source_panels':len(groups),'runtime_panels':b['tile_count'],'face_to_border_uv_scale':ratio,'source_chart_triangles':len(charts),'minimum_sample_barycentric':worst,'method':'authored outer-border UV chart transferred by radial barycentrics; face islands compressed using measured source ratio','original_modified':False}
(root/'authored_uv_transfer.json').write_text(json.dumps(report,indent=2));print(report)
