import numpy as np, struct
from timpng import *
import render as RD, mk_sel as MS
import os
HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, '..', '..'))
DECOMP = os.path.normpath(os.path.join(ROOT, '..', 'dtbe_decomp'))
SRC=os.path.join(DECOMP,'assets','us','title','charasel.tim')
OUT=os.path.join(ROOT,'mods','skullgreymon','title','charasel.tim')
# vram_charasel.npy: the VRAM of charasel.tim (1024x512 u16), saved from the game's VRAM dump; see README
V=np.load(os.path.join(HERE,'vram_charasel.npy'))
# --- hover portrait 108x120 (feet at the bottom like the others)
img,a=RD.render(108,120,float(np.pi),0.96); img=np.clip(img*1.15,0,255); mask=a>0.35
# --- icon 26x26: head close-up from a big render
big,ba=RD.render(240,270,float(np.pi),0.96,SS=2); big=np.clip(big*1.15,0,255); bm=ba>0.35
side=74; y0=113; x0=120-side//2
crop=big[y0:y0+side,x0:x0+side]; cm=ba[y0:y0+side,x0:x0+side]
k=side/24; idxs=(np.arange(24)*k).astype(int)
icon=np.zeros((24,24,3)); im=np.zeros((24,24))
for i in range(24):
    for j in range(24):
        b=crop[idxs[i]:idxs[i]+int(k)+1, idxs[j]:idxs[j]+int(k)+1]; c=cm[idxs[i]:idxs[i]+int(k)+1, idxs[j]:idxs[j]+int(k)+1]
        w=c.sum(); im[i,j]=c.mean()
        icon[i,j]=(b*c[...,None]).sum((0,1))/w if w>0 else 0
bgc=np.array([0x30,0x18,0x48],float)
al=np.clip(im*1.4,0,1)[...,None]; icon=icon*al+bgc*(1-al)
# shared 255-colour palette
pix=np.concatenate([img[mask],icon.reshape(-1,3),icon.reshape(-1,3)])
rng=np.random.default_rng(1); sample=pix[rng.choice(len(pix),min(8000,len(pix)),replace=False)]
cen=MS.kmeans(sample,255); pal=np.zeros((256,3)); pal[1:]=cen
def q(im_,m_):
    f=im_.reshape(-1,3); d=((f[:,None,:]-pal[None,1:])**2).sum(2).argmin(1)+1
    return np.where(m_.ravel(),d,0).astype(np.uint8).reshape(im_.shape[:2])
pidx=q(img,mask); iidx=q(icon,np.ones((24,24),bool))
c15=MS.rgb15(pal.clip(0,255)); c15[1:]=np.maximum(c15[1:],0x0421); c15[0]=0; c15=c15.astype('<u2')
# --- name plate 128x24 4bpp in the BlackWarGreymon plate style
ref=np.zeros((24,128),int); a4=V[72:96,864:896].astype(int)
for kk in range(4): ref[:,kk::4]=(a4>>(4*kk))&15
grad=[int(np.median(ref[r][ref[r]>=9])) if (ref[r]>=9).any() else 12 for r in range(24)]
F5={'S':".####|#....|#....|.###.|....#|....#|####.",'K':"#...#|#..#.|#.#..|##...|#.#..|#..#.|#...#",
'U':"#...#|#...#|#...#|#...#|#...#|#...#|.###.",'L':"#....|#....|#....|#....|#....|#....|#####",
'G':".###.|#...#|#....|#.###|#...#|#...#|.###.",'R':"####.|#...#|#...#|####.|#.#..|#..#.|#...#",
'E':"#####|#....|#....|####.|#....|#....|#####",'Y':"#...#|#...#|.#.#.|..#..|..#..|..#..|..#..",
'M':"#...#|##.##|#.#.#|#.#.#|#...#|#...#|#...#",'O':".###.|#...#|#...#|#...#|#...#|#...#|.###.",
'N':"#...#|##..#|#.#.#|#..##|#...#|#...#|#...#"}
cw=[2,1,2,1,2]; rh=[3,2,3,2,3,2,3]
text="SKULLGREYMON"; gw=sum(cw); gap=1; tw=len(text)*gw+(len(text)-1)*gap
ink=np.zeros((24,128),bool); xs0=(128-tw)//2
for n,ch in enumerate(text):
    g=F5[ch].split('|'); yy=3
    for r,row in enumerate(g):
        xx=xs0+n*(gw+gap)
        for c,v in enumerate(row):
            if v=='#': ink[yy:yy+rh[r],xx:xx+cw[c]]=True
            xx+=cw[c]
        yy+=rh[r]
def dil(m):
    o=m.copy(); o[1:]|=m[:-1]; o[:-1]|=m[1:]; o[:,1:]|=m[:,:-1]; o[:,:-1]|=m[:,1:]; return o
d1=dil(ink); d2=dil(d1)
plate=np.zeros((24,128),int); plate[d2]=1; plate[d1]=4
for r in range(24): plate[r][ink[r]]=grad[r]
plate=plate.astype(np.uint8)
pclut=V[247,784:800].astype('<u2')
# --- TIMs
def tim8(clut,cx,cy,idx,x,y):
    h,w=idx.shape
    return (struct.pack('<II',0x10,9)+struct.pack('<IHHHH',12+512,cx,cy,256,1)+clut.tobytes()
            +struct.pack('<IHHHH',12+w*h,x,y,w//2,h)+idx.tobytes())
def tim4(clut,cx,cy,idx,x,y):
    h,w=idx.shape; b=(idx[:,0::2]|(idx[:,1::2]<<4)).astype(np.uint8)
    return (struct.pack('<II',0x10,8)+struct.pack('<IHHHH',12+32,cx,cy,16,1)+clut.tobytes()
            +struct.pack('<IHHHH',12+w*h//2,x,y,w//4,h)+b.tobytes())
out=open(SRC,'rb').read()
out+=tim8(c15,336,244,pidx,320,96)          # portrait: u 0, v 96
out+=tim8(c15,336,244,iidx,352,216)         # icon:     u 64, v 216 (24x24)
out+=tim4(pclut,336,246,plate,320,216)      # plate:    4bpp u 0, v 216
out+=b'\0'*4
open(OUT,'wb').write(out); print('wrote',len(out))
def rgb(c,i): c=c[i].astype(int); return np.stack([(c&31)<<3,((c>>5)&31)<<3,((c>>10)&31)<<3],-1).astype(np.uint8)
pr=rgb(c15,pidx); ic=np.repeat(np.repeat(rgb(c15,iidx),4,0),4,1); pl=np.repeat(np.repeat(rgb(pclut,plate),2,0),2,1)
can=np.zeros((240,256,3),np.uint8); can[:120,:108]=pr; can[:96,120:216]=ic; can[150:198,:]=pl
png_write(os.path.join(HERE,'sel_ui3.png'),np.ascontiguousarray(np.repeat(np.repeat(can,2,0),2,1)))
