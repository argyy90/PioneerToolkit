from PIL import Image
import numpy as np
from scipy import ndimage as ndi
im=np.array(Image.open('src.png').convert('RGB')).astype(float)
r,g,b=im[...,0],im[...,1],im[...,2]; H,W=r.shape
yy,xx=np.mgrid[0:H,0:W]
lum=(r+g+b)/3
box=(yy>80)&(yy<520)&(xx>440)&(xx<960)
# rose body: saturated blue, or very dark outline, or bright white rim lines
sat=(b-np.maximum(r,g)>60)&(b>80)
dark=lum<32
rim=(lum>150)
navy=(b-np.maximum(r,g)>28)&(lum<110)
c0=(sat|dark)&box
c0=ndi.binary_closing(c0,iterations=3); c0=ndi.binary_fill_holes(c0); c0=ndi.binary_opening(c0,iterations=2)
lab,n=ndi.label(c0); sz=ndi.sum(c0,lab,range(1,n+1)); c0=lab==(1+np.argmax(sz))
c0=ndi.binary_fill_holes(c0)
m=c0|(ndi.binary_dilation(c0,iterations=7)&(rim|navy|dark))
m=ndi.binary_closing(m,iterations=3); m=ndi.binary_fill_holes(m)
m=ndi.binary_opening(m,iterations=2)
lab,n=ndi.label(m); sz=ndi.sum(m,lab,range(1,n+1)); m=lab==(1+np.argmax(sz))
m=ndi.binary_fill_holes(m)
edge=m&~ndi.binary_erosion(m,iterations=4)
fringe=edge&~(sat|(lum<60)|(lum>165))
m=m&~fringe
m=ndi.binary_opening(m,iterations=1)
lab,n=ndi.label(m); sz=ndi.sum(m,lab,range(1,n+1)); m=lab==(1+np.argmax(sz))
np.save('mask.npy',m)
a=ndi.gaussian_filter(m.astype(float),0.8)
Image.fromarray(np.dstack([im,a*255]).astype(np.uint8),'RGBA').save('bloom_full.png')
ys,xs=np.where(m); print(xs.min(),xs.max(),ys.min(),ys.max())
c=Image.new('RGBA',(W,H),(200,60,60,255)); c.alpha_composite(Image.open('bloom_full.png')); c.crop((440,80,960,530)).save('check_bloom.png')
