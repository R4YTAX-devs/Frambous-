from PIL import Image
import numpy as np, os, json
from scipy import ndimage as ndi
C='clean/'
def load(n): return np.array(Image.open(C+n+'.png'))
def bleed(a):
    m=a[...,3]>0
    idx=ndi.distance_transform_edt(~m,return_indices=True)[1]
    rgb=a[...,:3][idx[0],idx[1]]
    return rgb
def compose_blink(idle,blink,faceLeft):
    # align blink to idle (alpha cross-check over small shifts), copy ONLY the changed eye patch
    H,W=idle.shape[:2]
    ia=idle[...,3]>0
    best=None
    for dy in range(-8,9):
        for dx in range(-8,9):
            B=np.zeros((H,W,4),np.uint8)
            ys=slice(max(0,dy),min(H,H+dy)); xs=slice(max(0,dx),min(W,W+dx))
            ys2=slice(max(0,-dy),min(H,H-dy)); xs2=slice(max(0,-dx),min(W,W-dx))
            bh,bw=blink.shape[:2]
            # place blink with its bottom-center aligned to idle's, then shift
            oy=H-bh; ox=(W-bw)//2
            Y0=oy+dy; X0=ox+dx
            y0=max(0,Y0); x0=max(0,X0); y1=min(H,Y0+bh); x1=min(W,X0+bw)
            if y1<=y0 or x1<=x0: continue
            B[y0:y1,x0:x1]=blink[y0-Y0:y1-Y0,x0-X0:x1-X0]
            sc=((B[...,3]>0)&ia).sum()-((B[...,3]>0)^ia).sum()
            if best is None or sc>best[0]: best=(sc,B)
    B=best[1]
    d=np.abs(idle[...,:3].astype(int)-B[...,:3].astype(int)).sum(-1)
    diff=(d>90)&ia&(B[...,3]>0)
    # head zone only: upper 55%, face side
    zone=np.zeros_like(diff); 
    if faceLeft: zone[:int(H*.55),:int(W*.55)]=True
    else: zone[:int(H*.55),int(W*.45):]=True
    diff&=zone
    diff=ndi.binary_dilation(diff,iterations=3)
    lab,n=ndi.label(diff)
    if n==0: return idle
    sz=ndi.sum(diff,lab,range(1,n+1)); k=1+int(np.argmax(sz)); blob=ndi.binary_dilation(lab==k,iterations=2)
    out=idle.copy(); put=blob&ia&(B[...,3]>0)
    out[put]=B[put]; return out
def upscale(a,U):
    if U==1: return a
    nh,nw=int(round(a.shape[0]*U)),int(round(a.shape[1]*U))
    rgb=bleed(a); h,w=a.shape[:2]
    im=Image.fromarray(rgb).resize((nw,nh),Image.LANCZOS)
    al=Image.fromarray(a[...,3]).resize((nw,nh),Image.BICUBIC)
    r=np.array(im); m=np.array(al)>127
    m=ndi.binary_opening(m,iterations=1)|(ndi.binary_closing(m,iterations=1)&m)
    o=np.zeros((nh,nw,4),np.uint8); o[...,:3]=r; o[...,3]=np.where(m,255,0); return o
SETS={
 'dr':(1.5,True,['blazey_idle','blazey_blink']+[f'blazey_walk{i}' for i in range(4)]+[f'blazey_atk{i}' for i in range(6)]+[f'blazey_tr{i}' for i in range(5)]+[f'blazey_ult{i}' for i in range(4)]+['blazey_ex0','blazey_ex1']),
 'tu':(1.5,False,['turtle_idle','turtle_blink']+[f'turtle_walk{i}' for i in range(4)]+[f'turtle_atk{i}' for i in range(6)]+[f'turtle_ult{i}' for i in range(4)]+['turtle_ex0','turtle_ex1']),
 'zb':(1,False,['zombie_idle','zombie_hurt']+[f'zombie_walk{i}' for i in range(4)]+[f'zombie_atk{i}' for i in range(6)]),
}
out=['// generated: traced pixel strips (palette + runs) for the new Frams and zombie\n']
dbg={}
for key,(U,fl,names) in SETS.items():
    frames=[load(n) for n in names]
    if key in('dr','tu'): frames[1]=compose_blink(frames[0],frames[1],fl)
    frames=[upscale(a,U) for a in frames]
    axs=[]; dims=[]
    for i,a in enumerate(frames):
        if key in('dr','tu') and i==1: a=a  # blink already canvas-matched to idle (same size)
        h,w=a.shape[:2]
        m=a[...,3]>0
        rgb=bleed(a)
        q=Image.fromarray(rgb).quantize(colors=64,method=Image.Quantize.MEDIANCUT,dither=Image.Dither.NONE)
        pal=np.array(q.getpalette()[:64*3]).reshape(-1,3); idx=np.array(q)
        for _ in range(1):
            # replace a pixel that differs from both horizontal neighbours (which agree) by that neighbour
            L=np.roll(idx,1,1); R=np.roll(idx,-1,1)
            sp=(L==R)&(idx!=L); sp[:,0]=False; sp[:,-1]=False
            idx=np.where(sp,L,idx)
        runs=[]
        for y in range(h):
            row=m[y]; x=0
            while x<w:
                if not row[x]: x+=1; continue
                c=idx[y,x]; x2=x+1
                while x2<w and row[x2] and idx[y,x2]==c: x2+=1
                runs.append((x,y,x2-x,int(c))); x=x2
        # anchor: centre of mass of the lowest 25% of rows
        ys,xs=np.where(m); lo=ys>=ys.max()-int((ys.max()-ys.min())*.25)
        ax=float(xs[lo].mean()+0.5)/w
        if key in('dr','tu') and i==1: ax=axs[0]; 
        axs.append(round(ax,4)); dims.append((w,h,len(runs)))
        nm=f'{key}{i}'
        out.append('static const unsigned char %s_p[%d][3]={%s};\n'%(nm,len(pal),','.join('{%d,%d,%d}'%tuple(c) for c in pal)))
        out.append('static const Run %s_r[]={%s};\n'%(nm,','.join('{%d,%d,%d,%d}'%r for r in runs)))
        out.append('static const Art %s_a={%d,%d,%d,%s_p,%s_r};\n'%(nm,w,h,len(runs),nm,nm))
    out.append('static const Art* const %s_A[%d]={%s};\n'%(key.upper(),len(frames),','.join(f'&{key}{i}_a' for i in range(len(frames)))))
    out.append('static const float %s_AX[%d]={%s};\n'%(key.upper(),len(frames),','.join(f'{a}f' for a in axs)))
    print(key,sum(d[2] for d in dims),'runs',dims[:3])
    dbg[key]=dims
open('app/art2.h','w').write(''.join(out))
print(os.path.getsize('app/art2.h')/1e6,'MB')
