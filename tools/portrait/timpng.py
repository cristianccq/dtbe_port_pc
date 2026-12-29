import struct,zlib,numpy as np
def png_write(path,rgb):
    h,w,_=rgb.shape
    raw=b''.join(b'\0'+rgb[y].tobytes() for y in range(h))
    def ch(t,d): c=struct.pack('>I',len(d))+t+d; return c+struct.pack('>I',zlib.crc32(t+d))
    open(path,'wb').write(b'\x89PNG\r\n\x1a\n'+ch(b'IHDR',struct.pack('>IIBBBBB',w,h,8,2,0,0,0))+ch(b'IDAT',zlib.compress(raw))+ch(b'IEND',b''))
def png_read(path):
    d=open(path,'rb').read(); p=8; idat=b''; pal=None
    while p<len(d):
        n,=struct.unpack_from('>I',d,p); t=d[p+4:p+8]; b=d[p+8:p+8+n]; p+=12+n
        if t==b'IHDR': w,h,bd,ct=struct.unpack('>IIBB',b[:10])
        elif t==b'PLTE': pal=np.frombuffer(b,np.uint8).reshape(-1,3)
        elif t==b'IDAT': idat+=b
    raw=zlib.decompress(idat); ch={0:1,2:3,3:1,4:2,6:4}[ct]; bpp=ch*bd//8 if bd>=8 else 1
    stride=(w*ch*bd+7)//8; img=np.zeros((h,stride),np.int32); q=0; prev=np.zeros(stride,np.int32)
    for y in range(h):
        f=raw[q]; line=np.frombuffer(raw[q+1:q+1+stride],np.uint8).astype(np.int32); q+=1+stride
        out=np.zeros(stride,np.int32)
        for i in range(stride):
            a=out[i-bpp] if i>=bpp else 0; b_=prev[i]; c=prev[i-bpp] if i>=bpp else 0
            x=line[i]
            if f==1:x+=a
            elif f==2:x+=b_
            elif f==3:x+=(a+b_)//2
            elif f==4:
                pa=abs(b_-c);pb=abs(a-c);pc=abs(a+b_-2*c);x+=a if pa<=pb and pa<=pc else (b_ if pb<=pc else c)
            out[i]=x&255
        img[y]=out; prev=out
    if ct==3:
        if bd==8: idx=img
        else:
            idx=np.zeros((h,w),np.int32)
            for x in range(w):
                bit=x*bd; idx[:,x]=(img[:,bit//8]>>(8-bd-bit%8))&((1<<bd)-1)
        rgb=pal[idx[:,:w]]; a=np.full((h,w),255)
        return rgb.astype(np.uint8),a
    arr=img.reshape(h,w,ch).astype(np.uint8)
    if ct==6: return arr[:,:,:3],arr[:,:,3]
    return arr[:,:,:3],np.full((h,w),255)
def tim_read(f):
    d=open(f,'rb').read(); mg,fl=struct.unpack_from('<II',d,0); p=8
    sz,cx,cy,cw,ch=struct.unpack_from('<IHHHH',d,p)
    c=np.frombuffer(d[p+12:p+12+cw*ch*2],'<u2'); p+=sz
    sz,x,y,w,h=struct.unpack_from('<IHHHH',d,p)
    px=np.frombuffer(d[p+12:p+12+w*h*2],np.uint8).reshape(h,w*2)
    r=((c&31)<<3);g=(((c>>5)&31)<<3);b=(((c>>10)&31)<<3)
    pal=np.stack([r,g,b],1).astype(np.uint8)
    return pal[px],px,c,(cx,cy,x,y,w*2,h)
