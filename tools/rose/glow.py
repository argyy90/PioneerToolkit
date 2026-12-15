from PIL import Image
import numpy as np
from scipy import ndimage as ndi
im=np.array(Image.open('src.png').convert('RGB')).astype(float)
m=np.load('mask.npy')
r,g,b=im[...,0],im[...,1],im[...,2]; H,W=r.shape
yy,xx=np.mgrid[0:H,0:W]
lum=(r+g+b)/3
bg=np.percentile(lum[:, :250],50)
blueness=np.clip(b-np.maximum(r,g)-12,0,None)
A0=np.clip(np.clip(blueness/55,0,1)*0.75+np.clip((lum-bg-14)/110,0,1)*0.6,0,1)
hole=ndi.binary_dilation(m,iterations=5)
k=(~hole).astype(float)
fa=ndi.gaussian_filter(A0*k,35)/np.maximum(ndi.gaussian_filter(k,35),1e-3)
fb=ndi.gaussian_filter(A0*k,90)/np.maximum(ndi.gaussian_filter(k,90),1e-3)
fa=np.where(ndi.gaussian_filter(k,35)<0.15,fb,fa); fa=ndi.gaussian_filter(fa,15)
w=ndi.gaussian_filter(hole.astype(float),6)
A=A0*(1-w)+fa*w
wh=(np.clip((lum-120)/100,0,1)*(1-w))[...,None]
col=np.array([70,140,235.])*(1-wh)+np.array([225,240,255.])*wh
SHIFT=120   # particle effect sits below the bloom: move it up
A=np.roll(A,-SHIFT,axis=0); A[-SHIFT:]=0
col=np.roll(col,-SHIFT,axis=0)
d=np.sqrt(((xx-698)/380)**2+((yy-300)/330)**2); A*=np.clip(1.3-d,0,1)
Image.fromarray(np.dstack([col,np.clip(A,0,1)*255]).astype(np.uint8),'RGBA').save('glow_full.png')
b2=Image.open('bloom_full.png'); gl=Image.open('glow_full.png')
c=Image.new('RGBA',b2.size,(20,20,24,255)); c.alpha_composite(gl); c.alpha_composite(b2); c.crop((300,0,1100,620)).save('check.png')
