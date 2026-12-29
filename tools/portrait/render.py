import sys, numpy as np
from timpng import png_read, png_write
import os
R=os.path.join(os.path.dirname(os.path.abspath(__file__)),'..','..','mods','skullgreymon','raw')+os.sep
tex,_=png_read(R+'texture.png'); TH,TW=tex.shape[:2]
V=[];VT=[];F=[]
for l in open(R+'026SKUL.obj'):
    p=l.split()
    if not p: continue
    if p[0]=='v': V.append([float(x) for x in p[1:4]])
    elif p[0]=='vt': VT.append([float(x) for x in p[1:3]])
    elif p[0]=='f':
        idx=[tuple(int(i) if i else 0 for i in t.split('/')[:2]) for t in p[1:]]
        for k in range(1,len(idx)-1): F.append((idx[0],idx[k],idx[k+1]))
V=np.array(V);VT=np.array(VT)
def render(W,H,yaw,scale_fit=0.92,SS=3):
    c,s=np.cos(yaw),np.sin(yaw)
    P=V@np.array([[c,0,-s],[0,1,0],[s,0,c]]).T
    lo=P.min(0);hi=P.max(0)
    sc=min(W*SS*scale_fit/(hi[0]-lo[0]),H*SS*scale_fit/(hi[1]-lo[1]))
    cx=(lo[0]+hi[0])/2; 
    X=(P[:,0]-cx)*sc+W*SS/2; Y=H*SS*(0.5+scale_fit/2)-(P[:,1]-lo[1])*sc  # feet near bottom
    Z=P[:,2]
    img=np.zeros((H*SS,W*SS,3));alpha=np.zeros((H*SS,W*SS),bool);zb=np.full((H*SS,W*SS),1e18)
    for (a,ta),(b,tb),(cc,tc) in F:
        ia,ib,ic=a-1,b-1,cc-1
        x0,y0,x1,y1,x2,y2=X[ia],Y[ia],X[ib],Y[ib],X[ic],Y[ic]
        d=(y1-y2)*(x0-x2)+(x2-x1)*(y0-y2)
        if abs(d)<1e-9: continue
        n=np.cross(P[ib]-P[ia],P[ic]-P[ia]); nn=np.linalg.norm(n)
        if nn==0: continue
        n=n/nn
        light=0.45+0.55*abs(n@np.array([0.3,0.5,-0.8])/1.0)
        minx=max(int(min(x0,x1,x2)),0);maxx=min(int(max(x0,x1,x2))+1,W*SS)
        miny=max(int(min(y0,y1,y2)),0);maxy=min(int(max(y0,y1,y2))+1,H*SS)
        if minx>=maxx or miny>=maxy: continue
        gx,gy=np.meshgrid(np.arange(minx,maxx)+.5,np.arange(miny,maxy)+.5)
        l0=((y1-y2)*(gx-x2)+(x2-x1)*(gy-y2))/d
        l1=((y2-y0)*(gx-x2)+(x0-x2)*(gy-y2))/d
        l2=1-l0-l1
        m=(l0>=-1e-6)&(l1>=-1e-6)&(l2>=-1e-6)
        if not m.any(): continue
        z=l0*Z[ia]+l1*Z[ib]+l2*Z[ic]
        zz=zb[miny:maxy,minx:maxx]
        m&=z<zz
        u=l0*VT[ta-1][0]+l1*VT[tb-1][0]+l2*VT[tc-1][0]
        v=l0*VT[ta-1][1]+l1*VT[tb-1][1]+l2*VT[tc-1][1]
        tx=np.clip((u*TW).astype(int),0,TW-1);ty=np.clip(((1-v)*TH).astype(int),0,TH-1)
        col=tex[ty,tx]*light
        zz[m]=z[m]
        img[miny:maxy,minx:maxx][m]=col[m]; alpha[miny:maxy,minx:maxx][m]=True
    img=img.reshape(H,SS,W,SS,3).mean((1,3)); a=alpha.reshape(H,SS,W,SS).mean((1,3))
    return img,a
if __name__=='__main__':
    yaw=float(sys.argv[1]); 
    img,a=render(128,144,yaw)
    out=(img*1).astype(np.uint8); png_write('sk_%s.png'%sys.argv[1],out)
    print(img.shape,a.mean())
