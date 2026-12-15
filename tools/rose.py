"""Draws the blue rose of the easter egg (own artwork, no source image): 4 layers for the bloom animation + 64 px logo.
Run: python tools/rose.py (writes rose_*.png into the current folder, copy them to Resources/Icons, then embed into PTIconData.h)."""
import math, random
from PIL import Image, ImageDraw, ImageFilter
S=2048; C=S/2
random.seed(7)
OUT=(14,30,46,255)        # dark navy outline
def col(t):  # t 0 dark .. 1 light
    a=(18,70,105); b=(60,150,190)
    return tuple(int(a[i]+(b[i]-a[i])*t) for i in range(3))+(255,)
def pol(r,ang): return (C+r*math.cos(ang), C+r*math.sin(ang))
def petal(theta, r0, r1, w, curl=0.0, n=40):
    # outline of a petal: base narrow at r0, widest near top, wavy rounded top
    pts=[]
    wb=w*0.35
    # left side up
    for i in range(n+1):
        t=i/n; r=r0+(r1*0.86-r0)*t
        ww=wb+(w-wb)*math.sin(t*math.pi/2)**0.8
        pts.append(pol(r, theta-ww))
    # top arc with waves
    for i in range(1,n):
        t=i/n; a=theta-w+2*w*t
        rr=r1*(0.86+0.14*math.sin(t*math.pi)**0.6) + r1*0.025*math.sin(t*math.pi*3+curl)
        pts.append(pol(rr,a))
    for i in range(n,-1,-1):
        t=i/n; r=r0+(r1*0.86-r0)*t
        ww=wb+(w-wb)*math.sin(t*math.pi/2)**0.8
        pts.append(pol(r, theta+ww))
    return pts
def shrink(pts, f, toward):
    return [(toward[0]+(x-toward[0])*f, toward[1]+(y-toward[1])*f) for x,y in pts]
def draw_petal(d, theta, r0, r1, w, shade=0.5, curl=0.0):
    pts=petal(theta,r0,r1,w,curl)
    d.polygon(pts, fill=OUT)
    base=pol(r0,theta)
    inner=shrink(pts,0.93,pol((r0+r1)/2,theta))
    d.polygon(inner, fill=col(shade*0.55))
    for k,f in enumerate([0.82,0.66,0.5]):
        p=shrink(pts,f,pol(r0+(r1-r0)*0.62,theta))
        d.polygon(p, fill=col(min(1,shade*0.55+0.14*(k+1))))
    # engraving hatch lines from base outward
    # rim line just under the top edge (curled edge look)
    top=[pol(r1*0.80, theta-w*0.8+1.6*w*i/20) for i in range(21)]
    d.line(top, fill=OUT, width=int(S*0.004))
def layer(rings):
    im=Image.new('RGBA',(S,S),(0,0,0,0)); d=ImageDraw.Draw(im)
    for (n,r0,r1,w,off,shade) in rings:
        for i in range(n):
            th=off+2*math.pi*i/n
            draw_petal(d, th, r0, r1, w, shade, curl=i*1.7)
    return im
def crescent(d, r, a0, span, thick, shade, cx=C, cy=C):
    n=60; outer=[]; inner=[]
    for i in range(n+1):
        t=i/n; a=a0+span*t
        outer.append((cx+r*math.cos(a), cy+r*math.sin(a)))
        taper=math.sin(t*math.pi)
        ri=r-thick*taper
        inner.append((cx+ri*math.cos(a)-thick*0.15*taper*math.cos(a0+span/2), cy+ri*math.sin(a)-thick*0.15*taper*math.sin(a0+span/2)))
    pts=outer+inner[::-1]
    d.polygon(pts, fill=OUT)
    # lighter inside, keep a dark rim
    o2=[]; i2=[]
    for i in range(n+1):
        t=i/n; a=a0+span*(0.04+0.92*t)
        taper=math.sin((0.04+0.92*t)*math.pi)
        o2.append((cx+(r-thick*0.12)*math.cos(a), cy+(r-thick*0.12)*math.sin(a)))
        ri=r-thick*taper*0.82
        i2.append((cx+ri*math.cos(a), cy+ri*math.sin(a)))
    d.polygon(o2+i2[::-1], fill=col(shade))
    hl=[(cx+(r-thick*0.3)*math.cos(a0+span*(0.25+0.5*k/20)), cy+(r-thick*0.3)*math.sin(a0+span*(0.25+0.5*k/20))) for k in range(21)]
    d.line(hl, fill=col(min(1,shade+0.25)), width=int(S*0.004))
def spiral(ks):
    im=Image.new('RGBA',(S,S),(0,0,0,0)); d=ImageDraw.Draw(im)
    for k in ks:
        r=560*(0.76**k)
        cx=C+18*math.cos(k*2.3); cy=C+18*math.sin(k*2.3)
        if k==0:
            d.ellipse([C-r,C-r,C+r,C+r], fill=OUT); d.ellipse([C-r*0.96,C-r*0.96,C+r*0.96,C+r*0.96], fill=col(0.3))
        crescent(d, r, k*1.95+0.4, 3.7, r*0.42, 0.45+0.06*k, cx, cy)
    if ks[-1]>=7:
        d.ellipse([C-28,C-24,C+28,C+24], fill=OUT)
    return im
layers=[
  layer([(7, 260, 960, math.radians(31), 0.2, 0.35)]),
  layer([(6, 220, 760, math.radians(35), 0.55, 0.55)]),
  spiral([0,1,2,3]),
  spiral([4,5,6,7,8]),
]
full=Image.new('RGBA',(S,S),(0,0,0,0))
def squash(l, size):
    sm=l.resize((size,int(size*0.86)), Image.LANCZOS)
    out=Image.new('RGBA',(size,size),(0,0,0,0)); out.paste(sm,(0,(size-sm.height)//2)); return out
for i,l in enumerate(layers):
    small=squash(l,512)
    small.save(f'rose_l{i}.png', optimize=True)
    full.alpha_composite(l)
squash(full,512).save('rose_full.png', optimize=True)
squash(full,64).save('rose_logo.png', optimize=True)
prev=Image.new('RGBA',(512,512),(26,26,30,255)); prev.alpha_composite(squash(full,512)); prev.save('preview.png')
# shipped files: 256-color PNGs (much smaller in the DLL)
for n in ['rose_l0','rose_l1','rose_l2','rose_l3','rose_logo']:
    Image.open(n+'.png').convert('RGBA').quantize(colors=256, method=Image.Quantize.FASTOCTREE).save(n+'.png', optimize=True)
