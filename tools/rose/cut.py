from PIL import Image, ImageFilter, ImageDraw
import numpy as np
from scipy import ndimage as ndi
src=Image.open('src.png').convert('RGB'); im=np.array(src).astype(float)
r,g,b=im[...,0],im[...,1],im[...,2]
H,W=r.shape
yy,xx=np.mgrid[0:H,0:W]
blue=(b-np.maximum(r,g)>45)&(b>90)
region=(yy<444)&~((xx>842)&(yy>388))&(xx>440)&(xx<960)
m=blue&region
m=ndi.binary_closing(m,iterations=6)
m=ndi.binary_fill_holes(m)
m=ndi.binary_opening(m,iterations=2)
lab,n=ndi.label(m); sizes=ndi.sum(m,lab,range(1,n+1)); m=lab==(np.argmax(sizes)+1)
m=ndi.binary_dilation(m,iterations=3)   # keep the dark outline
m=ndi.binary_fill_holes(m)
soft=ndi.gaussian_filter(m.astype(float),1.0)
# bloom RGBA
bloom=np.dstack([im,soft*255]).astype(np.uint8)
Image.fromarray(bloom,'RGBA').save('bloom_full.png')
# glow: blueness + brightness above the dark background, without bloom, stem, leaves, text
bg=ndi.median_filter(np.minimum(np.minimum(r,g),b),size=61)  # rough background level
lum=(r+g+b)/3
blueness=np.clip(b-np.maximum(r,g)-4,0,None)
glowA=np.clip(blueness/60,0,1)*0.9 + np.clip((lum-bg-25)/120,0,1)
excl=np.zeros((H,W),bool)
excl|=ndi.binary_dilation(m,iterations=2)
stem=blue&~region; excl|=ndi.binary_dilation(ndi.binary_closing(stem,iterations=4),iterations=6)
text=(lum>170)&(yy>530); excl|=ndi.binary_dilation(text,iterations=10)
keep=ndi.gaussian_filter((~excl).astype(float),4)
glowA=np.clip(glowA*keep,0,1)
# fade out far from the rose
cy,cx=290,700
d=np.sqrt(((xx-cx)/330)**2+((yy-cy)/290)**2); glowA*=np.clip(1.3-d,0,1)
glowA[ndi.binary_dilation(m,iterations=1)]=0
col=np.clip(im*1.0,0,255)
# glow color: brighten toward the hue so faint smoke is visible with straight alpha
mx=np.maximum(col.max(axis=2,keepdims=True),1); gcol=np.clip(col/mx*235,0,255)
glow=np.dstack([gcol,glowA*255]).astype(np.uint8)
Image.fromarray(glow,'RGBA').save('glow_full.png')
np.save('mask.npy',m)
print(m.sum())
