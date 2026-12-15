from PIL import Image
import numpy as np
from scipy import ndimage as ndi
im=np.array(Image.open('src.png').convert('RGB')).astype(float)
m=np.load('mask.npy')
r,g,b=im[...,0],im[...,1],im[...,2]; H,W=r.shape
yy,xx=np.mgrid[0:H,0:W]
lum=(r+g+b)/3
bg=np.percentile(lum[:, :250],50)
blueness=np.clip(b-np.maximum(r,g)-3,0,None)
A0=np.clip(blueness/60,0,1)*0.8+np.clip((lum-bg-18)/110,0,1)*0.6
A0=np.clip(A0,0,1)
# bad zone: stem, leaves, text (generous box below the bloom + text box)
bad=np.zeros_like(m)
bad|=(yy>400)&(xx>530)&(xx<960)
bad|=(yy>520)&(xx>460)&(xx<960)
bad&=~m
bad=ndi.binary_dilation(bad,iterations=6)&~ndi.binary_erosion(m,iterations=3)
keep=(~bad)&(~m)
k=keep.astype(float)
Af=ndi.gaussian_filter(A0*k,45)/np.maximum(ndi.gaussian_filter(k,45),1e-3)
Af=ndi.gaussian_filter(Af,20)
A=np.where(bad,Af,A0)
# blend seam
seam=ndi.gaussian_filter(bad.astype(float),12)
A=A*(1-seam)+Af*seam
# fade out downward under the bloom and radially
A*=np.clip((560-yy)/170,0,1)**0.8
d=np.sqrt(((xx-700)/360)**2+((yy-280)/320)**2); A*=np.clip(1.3-d,0,1)
A[ndi.binary_erosion(m,iterations=2)]=0
# color: glow blue, whiter where bright (sparkles)
wh=(np.clip((lum-120)/100,0,1)*(1-seam))[...,None]
base=np.array([70,140,235],float)
col=base*(1-wh)+np.array([225,240,255])*wh
Image.fromarray(np.dstack([col,np.clip(A,0,1)*255]).astype(np.uint8),'RGBA').save('glow_full.png')
b2=Image.open('bloom_full.png'); gl=Image.open('glow_full.png')
c=Image.new('RGBA',b2.size,(20,20,24,255)); c.alpha_composite(gl); c.alpha_composite(b2); c.crop((330,20,1070,620)).save('check.png')
