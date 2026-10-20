"""Rebuild the simple 1D gradient analytically from the supplied thumbnail's row profile."""
from pathlib import Path
import json
import numpy as np
from PIL import Image

root = Path(__file__).parent
name = 'T_TerShield_GradientLine01_M_Rebuild_v01'
out = root/(name+'.png')
reference = Path('C:/Users/samaj/AppData/Local/Temp/codex-clipboard-e2bb4fcc-5c11-4da0-ac3c-37cec3625fe4.png')
source = np.array(Image.open(reference).convert('RGB'),dtype=float)
# Inner texture only: exclude the content-browser icon frame, selection line and label.
profile = np.median(source[7:46,22:56,:],axis=(1,2))
profile[:17] = 0
profile[-1] = 0
profile /= profile.max()
y = np.linspace(0,1,1024)
peak_v = int(np.argmax(profile))/(len(profile)-1)
# User revision: preserve the bright line and leading edge, shorten only its downward tail.
sample_y = np.where(y<=peak_v,y,peak_v+(y-peak_v)*3)
line = np.interp(sample_y,np.linspace(0,1,len(profile)),profile,right=0)
pixels = np.rint(line[:,None,None]*255).astype(np.uint8)
pixels = np.broadcast_to(pixels,(1024,1024,3)).copy()
Image.fromarray(pixels).save(out)
assert np.array_equal(pixels[:,:,0],pixels[:,:,1])
assert np.array_equal(pixels[:,:,0],pixels[:,:,2])
assert np.all(pixels==pixels[:,0:1,:])
assert not pixels[0].any() and not pixels[-1].any()
peak_row = int(np.argmax(pixels[:,0,0]))
assert .48 < peak_row/1023 < .60
assert pixels[:420].max()==0
assert np.all(np.diff(pixels[peak_row:,0,0].astype(int))<=0)
assert not pixels[720:].any()
report = {'file':out.name,'dimensions':[1024,1024],'mode':'RGB','channels_identical':True,
          'row_profile_from_reference':profile.tolist(),'peak_v':peak_row/1023,
          'horizontal_variation':0,'black_top_and_bottom':True,'descending_tail_monotonic':True,
          'downward_tail_scale':1/3,'last_nonzero_v':int(np.flatnonzero(pixels[:,0,0])[-1])/1023,
          'method':'Deterministic one-dimensional interpolation of the attached thumbnail, not AI image generation.',
          'reference_video':'https://www.youtube.com/watch?v=7jCbTRYZsQc&t=1320s',
          'intended_slot':'TX_D_02','sRGB':False,'compression':'Masks','address':'Wrap'}
(root/'GradientLine01_validation.json').write_text(json.dumps(report,indent=2),encoding='utf-8')
print(json.dumps(report,indent=2))
