import struct, numpy as np
from timpng import *
import render as RD
import os
HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, '..', '..'))
DECOMP = os.path.normpath(os.path.join(ROOT, '..', 'dtbe_decomp'))
SRC=os.path.join(DECOMP,'assets','us','title','map')+os.sep
OUT=os.path.join(ROOT,'mods','skullgreymon','title','map')+os.sep
def rgb15(rgb):
    r,g,b=[(rgb[...,i].astype(np.int32)>>3) for i in range(3)]
    return r|(g<<5)|(b<<10)
def kmeans(pix,k,it=12):
    rng=np.random.default_rng(0); c=pix[rng.choice(len(pix),k,replace=False)].astype(float)
    for _ in range(it):
        d=((pix[:,None,:]-c[None])**2).sum(2); a=d.argmin(1)
        for j in range(k):
            m=a==j
            if m.any(): c[j]=pix[m].mean(0)
    return c
def portrait(yaw):
    img,a=RD.render(128,144,yaw)
    img=np.clip(img*1.15,0,255)
    mask=a>0.35
    # soft edge: blend toward black not needed (transparent when index 0)
    pix=img[mask]
    sample=pix[np.random.default_rng(1).choice(len(pix),min(6000,len(pix)),replace=False)]
    cen=kmeans(sample,255)
    pal=np.zeros((256,3)); pal[1:]=cen
    idx=np.zeros(img.shape[:2],np.uint8)
    flat=img.reshape(-1,3); d=((flat[:,None,:]-pal[None,1:,:])**2).sum(2).argmin(1)+1
    idx=np.where(mask.ravel(),d,0).astype(np.uint8).reshape(img.shape[:2])
    c15=rgb15(pal.clip(0,255)); c15[1:]=np.maximum(c15[1:],0x0421); c15[0]=0
    return idx,c15.astype('<u2')
def tim8(clut,cx,cy,idx,x,y):
    h,w=idx.shape
    out=struct.pack('<II',0x10,9)
    out+=struct.pack('<IHHHH',12+512,cx,cy,256,1)+clut.tobytes()
    out+=struct.pack('<IHHHH',12+w*h,x,y,w//2,h)+idx.tobytes()
    return out
if __name__=="__main__":
  pass
idx,clut=portrait(float(np.pi))
png_write('sk_portrait_q.png',np.stack([ (clut[idx]&31)<<3,((clut[idx]>>5)&31)<<3,((clut[idx]>>10)&31)<<3],-1).astype(np.uint8))
t=tim8(clut,384,255,idx,492,120)
import os; os.makedirs(OUT,exist_ok=True)
# name panel (second TIM of l23)
d=open(SRC+'l23.tim','rb').read()
tail=bytearray(d[18976:])
sz=struct.unpack_from('<I',tail,8)[0]; p=8+sz
isz,x,y,w,h=struct.unpack_from('<IHHHH',tail,p)
px=np.frombuffer(bytes(tail[p+12:p+12+w*h*2]),np.uint8).reshape(h,w*2)
ix=np.zeros((h,w*4),np.uint8); ix[:,0::2]=px&15; ix[:,1::2]=px>>4
bg_row=ix[33].copy(); bg_line=ix[54].copy()
right=max(i for i in range(144) if ix[33,i] in (1,2) and ix[33,i+1:i+3].max()==14 or False) if False else None
row=ix[33]; right=max(i for i in range(10,144) if row[i] in (1,2) and i+1<144 and row[i+1] in (1,2,14)) 
# find 'ee' border at right
e=[i for i in range(60,144) if row[i]==14][0]; right=e-1
left=15
for r in range(15,53):
    src=bg_line if r in (22,30,38,46) else bg_row
    ix[r,left:right]=src[left:right]
F={'S':".####|#....|#....|.###.|....#|....#|####.",'K':"#...#|#..#.|#.#..|##...|#.#..|#..#.|#...#",
'U':"#...#|#...#|#...#|#...#|#...#|#...#|.###.",'L':"#....|#....|#....|#....|#....|#....|#####",
'G':".###.|#...#|#....|#.###|#...#|#...#|.###.",'R':"####.|#...#|#...#|####.|#.#..|#..#.|#...#",
'E':"#####|#....|#....|####.|#....|#....|#####",'Y':"#...#|#...#|.#.#.|..#..|..#..|..#..|..#..",
'M':"#...#|##.##|#.#.#|#.#.#|#...#|#...#|#...#",'O':".###.|#...#|#...#|#...#|#...#|#...#|.###.",
'N':"#...#|##..#|#.#.#|#..##|#...#|#...#|#...#"}
def text(s,top):
    cw=5*2+2; wtot=len(s)*cw-2; x0=left+((right-left)-wtot)//2
    for k,ch in enumerate(s):
        g=[r.split('|') for r in [F[ch]]][0]
        for gy,rowg in enumerate(g):
            for gx,c in enumerate(rowg):
                if c=='#':
                    for dy in range(2):
                        for dx in range(2):
                            yy=top+gy*2+dy; xx=x0+k*cw+gx*2+dx
                            ix[yy+1,xx+1]=min(ix[yy+1,xx+1],0) if False else 6
                            
    for k,ch in enumerate(s):
        g=F[ch].split('|')
        for gy,rowg in enumerate(g):
            for gx,c in enumerate(rowg):
                if c=='#':
                    for dy in range(2):
                        for dx in range(2):
                            ix[top+gy*2+dy,x0+k*cw+gx*2+dx]=15
text("SKULL",17); text("GREYMON",35)
# repack: 4 px per halfword => 2 bytes: px0|px1<<4, px2|px3<<4
out=np.zeros((h,w*2),np.uint8)
for b in range(w*2): out[:,b]=ix[:,2*b]|(ix[:,2*b+1]<<4)
tail[p+12:p+12+w*h*2]=out.tobytes()
open(OUT+'l24.tim','wb').write(t+bytes(tail))
open(OUT+'r24.tim','wb').write(t)
pal=np.frombuffer(bytes(tail[20:52]),'<u2')
pr=np.stack([(pal&31)<<3,((pal>>5)&31)<<3,((pal>>10)&31)<<3],1).astype(np.uint8)
png_write(os.path.join(HERE,'sk_name.png'),pr[ix]); print('ok',len(t),len(tail),left,right)
