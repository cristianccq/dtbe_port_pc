import struct, numpy as np
from timpng import *
import render as RD
import mk_sel as MS
import os
HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, '..', '..'))
DECOMP = os.path.normpath(os.path.join(ROOT, '..', 'dtbe_decomp'))
SRC=os.path.join(DECOMP,'assets','us','system','load23.tim')
OUT=os.path.join(ROOT,'mods','skullgreymon','system','load24.tim')
rgb,px,c,info=tim_read(SRC)
H,W=240,160
o=rgb.astype(float)
# background: reuse original where it is clean (rows 0..? use right strip median per row to estimate cell colours)
base=np.median(o[60:200,138:150].reshape(-1,3),0)
print('base',base)
yy,xx=np.mgrid[0:H,0:W]
edge=np.minimum(np.minimum(xx,W-1-xx),np.minimum(yy,H-1-yy)).astype(float)
vig=np.clip(edge/14.0,0,1)**0.7
bg=np.zeros((H,W,3)); bg[:]=base*0.0+base
line=((xx%20)==0)|((yy%20)==0)
bg[line]=base*0.78
bg*= (0.25+0.75*vig)[...,None]
# character render
img,a=RD.render(150,150,float(np.pi),0.98)
img=np.clip(img*1.15,0,255)
ox,oy=5,86
m=a>0.4
reg=bg[oy:oy+150,ox:ox+150]
al=np.clip((a-0.2)/0.6,0,1)[...,None]
bg[oy:oy+150,ox:ox+150]=reg*(1-al)+img*al
# text
F=MS.F if hasattr(MS,'F') else None
def draw(s,x0,y0,sc,col,sh=(20,20,20)):
    cw=6*sc
    for k,ch in enumerate(s):
        g=F[ch].split('|')
        for gy,row in enumerate(g):
            for gx,cc in enumerate(row):
                if cc=='#':
                    for dy in range(sc):
                        for dx in range(sc):
                            y=y0+gy*sc+dy; x=x0+k*cw+gx*sc+dx
                            if 0<=y+1<H and 0<=x+1<W: bg[y+1,x+1]=sh
                            if 0<=y<H and 0<=x<W: bg[y,x]=col
draw("SKULL",14,14,4,(240,240,240)); draw("GREYMON",14,48,3,(240,240,240))
draw("DARK",14,70,2,(220,120,60)) if False else None
bg=np.clip(bg,0,255)
flat=bg.reshape(-1,3)
rng=np.random.default_rng(2); sample=flat[rng.choice(len(flat),9000,replace=False)]
cen=MS.kmeans(sample,255,10)
pal=np.zeros((256,3)); pal[1:]=cen; pal[0]=(0,0,0)
d=((flat[:,None,:]-pal[None,:,:])**2).sum(2).argmin(1)
idx=d.astype(np.uint8).reshape(H,W)
c15=MS.rgb15(pal.clip(0,255)); c15[1:]=np.maximum(c15[1:],0x0421); c15[0]=0x8000
c15=c15.astype('<u2')
t=struct.pack('<II',0x10,9)+struct.pack('<IHHHH',12+512,0,511,256,1)+c15.tobytes()
t+=struct.pack('<IHHHH',12+W*H,640,256,W//2,H)+idx.tobytes()
open(OUT,'wb').write(t); print(len(t),len(open(SRC,'rb').read()))
out=pal[idx].astype(np.uint8); png_write('sk_load.png',np.ascontiguousarray(np.repeat(np.repeat(out,2,0),2,1)))
