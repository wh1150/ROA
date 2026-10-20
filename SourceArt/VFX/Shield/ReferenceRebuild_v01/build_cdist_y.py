"""Reconstruct the attached CdistY normal thumbnail as periodic vector data, not painted color."""
from pathlib import Path
import json
import numpy as np
from PIL import Image, ImageDraw

ROOT = Path(__file__).parent
NAME = 'T_TerShield_CDistY01_N_Rebuild_v01'
N = 1024


def elongated(seed, frequency_x, frequency_y):
    noise = np.random.default_rng(seed).standard_normal((N, N))
    fx = np.fft.rfftfreq(N)[None, :] * N
    fy = np.fft.fftfreq(N)[:, None] * N
    spectrum = np.fft.rfft2(noise)
    spectrum *= np.exp(-.5*((fx/frequency_x)**2+(fy/frequency_y)**2))
    spectrum[0, 0] = 0
    value = np.fft.irfft2(spectrum, s=(N, N)).real
    return value / value.std()


def main():
    out = ROOT/(NAME+'.png')
    assert not out.exists(), 'Use a new version; do not overwrite a reviewed texture'
    y, x = np.mgrid[0:N, 0:N].astype(float)/N
    source = elongated(6719, 4.1, 1.25)
    warp = .035*np.sin(2*np.pi*y)+.013*np.sin(4*np.pi*y+.7)
    u = np.mod((x+warp)*N, N)
    ix = np.floor(u).astype(int)
    fraction = u-ix
    rows = np.arange(N)[:, None]
    streaks = source[rows,ix]*(1-fraction)+source[rows,(ix+1)%N]*fraction
    streaks = .8*streaks+.2*np.sin(2*np.pi*(5*x+1.2*warp))
    streaks /= streaks.std()
    secondary = elongated(6721, 3.2, 1.7)
    # Thumbnail green variation is stronger than red: predominantly Y distortion.
    nx = .02+.105*np.tanh(.72*secondary+.12*streaks)
    ny = .08+.34*np.tanh(.95*streaks)
    nz = np.sqrt(np.maximum(1-nx*nx-ny*ny, 0))
    normals = np.stack([nx,ny,nz], axis=-1)
    rgb = np.rint((normals*.5+.5)*255).astype(np.uint8)
    Image.fromarray(rgb).save(out)
    decoded = rgb.astype(float)/255*2-1
    length_error = float(np.max(np.abs(np.linalg.norm(decoded,axis=-1)-1)))
    seam = float((np.abs(decoded[0]-decoded[-1]).mean()+np.abs(decoded[:,0]-decoded[:,-1]).mean())*.5)
    adjacent = float((np.abs(np.diff(decoded,axis=0)).mean()+np.abs(np.diff(decoded,axis=1)).mean())*.5)
    assert length_error < .01
    assert seam < adjacent*2+.002
    assert np.std(rgb[:,:,1]) > np.std(rgb[:,:,0])*2
    assert int(rgb[:,:,2].min()) > 225
    preview = Image.new('RGB',(1104,640),'#181b23')
    draw = ImageDraw.Draw(preview)
    draw.text((24,18),'CDIST Y / RECONSTRUCTION FROM THUMBNAIL',fill='#ecf1ff')
    preview.paste(Image.fromarray(rgb).resize((512,512),Image.Resampling.LANCZOS),(24,52))
    for index,label in enumerate(['R / weak X flow','G / main Y flow','B / positive Z']):
        left=566+index*174
        draw.text((left,56),label,fill='#d3d8e5')
        channel=Image.fromarray(rgb[:,:,index]).convert('RGB').resize((160,160))
        preview.paste(channel,(left,80))
    draw.text((566,280),'1024 x 1024 | RGB tangent-space normal',fill='#d3d8e5')
    draw.text((566,310),'Normalmap compression | sRGB OFF | Wrap',fill='#d3d8e5')
    draw.text((566,340),'R/G are signed vectors after normal decoding.',fill='#d3d8e5')
    draw.text((566,370),'Pattern reconstruction; original packing unknown.',fill='#a5b2cb')
    draw.text((24,584),'Wide, smooth vertical streams; periodic on both axes.',fill='#a5b2cb')
    preview.save(ROOT/'CDistY01_Preview_v01.png')
    report={'file':out.name,'size':[N,N],'mode':'RGB','interpretation':'Inferred tangent-space Y-biased distortion normal. Not the original texture.',
            'rgb_mean':rgb.mean(axis=(0,1)).tolist(),'rgb_std':rgb.std(axis=(0,1)).tolist(),
            'max_quantized_normal_length_error':length_error,'seam_step':seam,'average_adjacent_step':adjacent,
            'compression':'Normalmap','sRGB':False,'address':'Wrap'}
    (ROOT/'CDistY01_validation.json').write_text(json.dumps(report,indent=2),encoding='utf-8')
    print(json.dumps(report,indent=2))


if __name__ == '__main__':
    main()
