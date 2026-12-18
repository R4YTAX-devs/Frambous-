from PIL import Image, ImageDraw
import numpy as np, os, glob
from scipy import ndimage as ndi
def hsv(rgb):
    x=rgb.astype(float)/255; mx=x.max(-1); mn=x.min(-1)
    return np.where(mx>0,(mx-mn)/np.maximum(mx,1e-6),0),mx
def trim(a):
    ys,xs=np.where(a[...,3]>0); return a[ys.min():ys.max()+1,xs.min():xs.max()+1]
def keepmain(a):
    m=a[...,3]>0; lab,n=ndi.label(ndi.binary_dilation(m,iterations=3))
    if n>1:
        sz=ndi.sum(m,lab,range(1,n+1)); keep=np.isin(lab,[i+1 for i,s in enumerate(sz) if s>=0.04*sz.max()])&m
        a=a.copy(); a[...,3]=np.where(keep,255,0)
    return trim(a)
def zombie(a):
    s,v=hsv(a[...,:3]); m=a[...,3]>0
    sh=m&(s<0.075)&(v>0.38)&(v<0.82)       # neutral gray ground shadow (skin is greenish, outline is near-black)
    sh=ndi.binary_opening(sh,iterations=1)
    # only the shadow connected to the bottom edge
    lab,n=ndi.label(sh); keep=np.zeros_like(sh)
    for i in range(1,n+1):
        ys,xs=np.where(lab==i)
        if ys.max()>=a.shape[0]-4 and len(ys)>150: keep|=(lab==i)
    keep=ndi.binary_dilation(keep,iterations=2)&m&(s<0.12)
    a=a.copy(); a[keep,3]=0
    return keepmain(a)
def dragon(a,r=4,inner=False):
    # remove thick dark smudge/shadow that touches the outside; thin outlines stay
    s,v=hsv(a[...,:3]); m=a[...,3]>0
    dark=m&(v<0.46)
    thick=ndi.binary_dilation(ndi.binary_erosion(dark,iterations=r),iterations=r)&dark
    out=~m
    out=out.copy(); out[0,:]=True; out[-1,:]=True; out[:,0]=True; out[:,-1]=True
    lab,n=ndi.label(thick|out)           # thick-dark regions connected to the transparent exterior
    ext=np.unique(lab[out]); ext=ext[ext>0]
    rem=np.isin(lab,ext)&thick
    rem=ndi.binary_dilation(rem,iterations=3)&m&(v<0.55)   # eat the soft fringe of the smudge
    a=a.copy()
    if inner:   # dark blotches trapped inside the body/wing: repaint from the nearest real colour instead of leaving holes
        inn=ndi.binary_dilation(thick&~np.isin(lab,ext),iterations=2)&m&(v<0.5)
        good=m&~inn&~rem
        idx=ndi.distance_transform_edt(~good,return_indices=True)[1]
        fill=a[...,:3][idx[0],idx[1]]
        a[inn,:3]=fill[inn]
    a[rem,3]=0
    m2=a[...,3]>0
    m2=ndi.binary_opening(m2,iterations=1); m2=ndi.binary_fill_holes(m2)|m2
    a[...,3]=np.where(m2,255,0)
    return keepmain(a)
for f in sorted(glob.glob('frames/*.png')):
    n=os.path.basename(f)
    a=np.array(Image.open(f))
    if n.startswith('zombie'): a=zombie(a)
    elif n.startswith('blazey'): a=dragon(a,inner=any(k in n for k in ('idle','blink','walk','atk')))
    else: a=keepmain(a)
    os.makedirs('clean',exist_ok=True); Image.fromarray(a).save('clean/'+n)
for ch,cols in [('blazey',6),('zombie',6)]:
    fs=sorted(glob.glob(f'clean/{ch}_*.png'))
    ims=[Image.open(f) for f in fs]
    cw=max(i.width for i in ims)+20; chh=max(i.height for i in ims)+40; rows=(len(ims)+cols-1)//cols
    S=Image.new('RGB',(cols*cw,rows*chh),(255,0,255)); d=ImageDraw.Draw(S)
    for k,(f,i) in enumerate(zip(fs,ims)):
        x=(k%cols)*cw+10; y=(k//cols)*chh+30
        S.paste(i,(x,y+chh-40-i.height),i); d.text((x,y-24),os.path.basename(f)[:-4],fill=(255,255,255))
    S.thumbnail((1800,1800)); S.save(f'test2_{ch}.png')
