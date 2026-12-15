from PIL import Image, ImageFilter
import numpy as np
bloom=Image.open('bloom_full.png').convert('RGBA'); glow=Image.open('glow_full.png').convert('RGBA')
CX,CY,SIDE=698,275,780
box=(CX-SIDE//2,CY-SIDE//2,CX+SIDE//2,CY+SIDE//2)
def crop(im):
    c=Image.new('RGBA',(SIDE,SIDE),(0,0,0,0)); c.paste(im.crop((max(box[0],0),max(box[1],0),min(box[2],im.width),min(box[3],im.height))),(max(-box[0],0),max(-box[1],0))); return c
B=np.array(crop(bloom)).astype(float); G=np.array(crop(glow)).astype(float)
yy,xx=np.mgrid[0:SIDE,0:SIDE]
r=np.sqrt((xx-SIDE/2)**2+(yy-SIDE/2)**2)/SIDE
from scipy import ndimage as ndi
hole=B[...,3]>20
k=(~ndi.binary_dilation(hole,iterations=4)).astype(float)
fa=ndi.gaussian_filter(G[...,3]*k,35)/np.maximum(ndi.gaussian_filter(k,35),1e-3)
fb=ndi.gaussian_filter(G[...,3]*k,90)/np.maximum(ndi.gaussian_filter(k,90),1e-3)
fa=np.where(ndi.gaussian_filter(k,35)<0.15,fb,fa); fa=ndi.gaussian_filter(fa,15)
w=ndi.gaussian_filter((~k.astype(bool)).astype(float),6)
G[...,3]=G[...,3]*(1-w)+fa*w
for c in range(3): G[...,c]=G[...,c]*(1-w)+np.array([70,140,235])[c]*w
G[...,3]*=np.clip((0.5-r)/0.14,0,1)*np.clip((yy-(-box[1]))/110,0,1)
SX,SY=690-box[0],215-box[1]
d=np.sqrt(((xx-SX)/1.25)**2+((yy-SY)/1.0)**2)
def ring(R,f=8): return np.clip((R-d)/f+0.5,0,1)
L=[G,B.copy(),B.copy(),B.copy()]
L[2][...,3]*=ring(118); L[3][...,3]*=ring(62)
out=[]
for i,a in enumerate(L):
    im=Image.fromarray(a.clip(0,255).astype(np.uint8),'RGBA').resize((512,512),Image.LANCZOS)
    im.save(f'rose_l{i}.png'); out.append(im)
# logo: bloom bbox square
ys,xs=np.where(np.array(bloom)[...,3]>10); s=max(xs.max()-xs.min(),ys.max()-ys.min())+16
cx,cy=(xs.max()+xs.min())//2,(ys.max()+ys.min())//2
logo=bloom.crop((cx-s//2,cy-s//2,cx+s//2,cy+s//2)).resize((64,64),Image.LANCZOS); logo.save('rose_logo.png')
print('pivot',SX/SIDE,SY/SIDE)
# previews
prev=Image.new('RGBA',(512*4,512),(26,26,30,255))
for i,im in enumerate(out): prev.alpha_composite(im,(512*i,0))
prev.save('prev_layers.png')
full=Image.new('RGBA',(512,512),(26,26,30,255))
for im in out[:2]: full.alpha_composite(im)
full.save('prev_full.png')
