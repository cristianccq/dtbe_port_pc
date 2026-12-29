# Character-select icon of SkullGreymon (cell 24): skull_icon_src.jpeg -> 32x32 8bpp at VRAM (352,216),
# own 256-colour clut at (336,245). Replaces the icon entry of mods/skullgreymon/title/charasel.tim in place.
import numpy as np, struct, subprocess, os
from timpng import png_write
import mk_sel as MS
HERE=os.path.dirname(os.path.abspath(__file__))
import os
HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, '..', '..'))
DECOMP = os.path.normpath(os.path.join(ROOT, '..', 'dtbe_decomp'))
TIM=os.path.join(ROOT,'mods','skullgreymon','title','charasel.tim')
N=32
raw=subprocess.run(['ffmpeg','-v','error','-i',os.path.join(HERE,'skull_icon_src.jpeg'),'-vf',
    f'scale={N}:{N}:flags=area','-f','rawvideo','-pix_fmt','rgb24','-'],capture_output=True,check=True).stdout
img=np.frombuffer(raw,np.uint8).reshape(N,N,3).astype(float)
img=np.clip((img-128)*1.12+128+6,0,255)       # a little more contrast so it reads at 32px
pix=img.reshape(-1,3)
uniq=np.unique((pix.astype(int)>>3),axis=0)
k=min(255,len(uniq))
cen=MS.kmeans(pix,k,it=20)
idx=(((pix[:,None,:]-cen[None])**2).sum(2).argmin(1)+1).astype(np.uint8).reshape(N,N)
pal=np.zeros((256,3)); pal[1:k+1]=cen
c15=MS.rgb15(pal.clip(0,255)); c15[1:]=np.maximum(c15[1:],0x0421); c15[0]=0; c15=c15.astype('<u2')
entry=(struct.pack('<II',0x10,9)+struct.pack('<IHHHH',12+512,336,245,256,1)+c15.tobytes()
       +struct.pack('<IHHHH',12+N*N,352,216,N//2,N)+idx.tobytes())
d=open(TIM,'rb').read(); o=0; out=b''
while o+8<=len(d):
    m,f=struct.unpack_from('<II',d,o)
    if m!=0x10: break
    s=o; o+=8
    if f&8: o+=struct.unpack_from('<I',d,o)[0]
    n,x,y,w,h=struct.unpack_from('<IHHHH',d,o); o+=n
    out+= entry if (x,y)==(352,216) else d[s:o]
out+=d[o:]
assert entry in out
open(TIM,'wb').write(out); print('icon written',len(out),'colours',k)
c=c15[idx].astype(int); prev=np.stack([(c&31)<<3,((c>>5)&31)<<3,((c>>10)&31)<<3],-1).astype(np.uint8)
png_write(os.path.join(HERE,'icon32.png'),np.ascontiguousarray(np.repeat(np.repeat(prev,8,0),8,1)))
