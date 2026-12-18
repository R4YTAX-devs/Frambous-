from PIL import Image, ImageDraw
import numpy as np, json, os
from scipy import ndimage as ndi
U='/mnt/user-data/uploads/'
# manual search boxes (x0,y0,x1,y1) per frame, from the sheet layouts
SH={
'blazey':('1000234126.png',200,[
 ('idle',(310,10,555,216)),('blink',(553,10,797,216)),
 ('walk0',(70,222,325,408)),('walk1',(345,225,640,414)),('walk2',(660,225,945,412)),('walk3',(995,225,1262,414)),
 ('atk0',(40,452,262,610)),('atk1',(268,455,440,610)),('atk2',(462,452,650,610)),('atk3',(672,452,905,610)),('atk4',(915,452,1105,610)),('atk5',(1115,452,1300,610)),
 ('tr0',(40,645,262,805)),('tr1',(268,645,470,805)),('tr2',(470,645,650,805)),('tr3',(650,645,960,805)),('tr4',(968,645,1300,805)),
 ('ult0',(10,850,325,995)),('ult1',(330,850,600,995)),('ult2',(602,850,960,995)),('ult3',(965,850,1300,995)),
 ('ex0',(30,1035,335,1195)),('ex1',(345,1010,650,1195))]),
'turtle':('1000234127.png',200,[
 ('idle',(115,8,372,172)),('blink',(800,8,1080,172)),
 ('walk0',(50,205,320,345)),('walk1',(335,205,600,345)),('walk2',(605,205,880,345)),('walk3',(900,205,1180,345)),
 ('atk0',(5,372,262,535)),('atk1',(268,372,505,535)),('atk2',(510,365,745,535)),('atk3',(750,365,1035,535)),('atk4',(1030,365,1285,535)),('atk5',(1290,372,1530,535)),
 ('ult0',(35,552,395,775)),('ult1',(398,552,740,775)),('ult2',(740,545,1135,775)),('ult3',(1135,552,1532,775)),
 ('ex0',(15,812,400,1022)),('ex1',(400,800,770,1022))]),
'zombie':('1000234128.png',40,[
 ('idle',(300,5,540,330)),('hurt',(580,30,880,340)),
 ('walk0',(140,345,375,645)),('walk1',(480,335,705,645)),('walk2',(790,345,995,645)),('walk3',(1065,350,1295,650)),
 ('atk0',(5,705,235,995)),('atk1',(262,690,510,995)),('atk2',(510,660,740,995)),('atk3',(750,705,1040,995)),('atk4',(1010,712,1300,995)),('atk5',(1275,705,1530,995))]),
}
os.makedirs('frames',exist_ok=True)
meta={}
for ch,(f,thr,fr) in SH.items():
    a=np.array(Image.open(U+f)); H,W=a.shape[:2]
    meta[ch]={}
    for name,(x0,y0,x1,y1) in fr:
        x1=min(x1,W); y1=min(y1,H)
        crop=a[y0:y1,x0:x1].copy()
        m=crop[...,3]>thr
        # keep components of meaningful size (drops stray label text / specks)
        lab,n=ndi.label(ndi.binary_dilation(m,iterations=4))
        if n==0: print('EMPTY',ch,name); continue
        sizes=ndi.sum(m,lab,range(1,n+1)); keep=np.zeros_like(m)
        big=sizes.max()
        for i,s in enumerate(sizes,1):
            if s>=max(60,0.04*big): keep|=(lab==i)&m
        ys,xs=np.where(keep)
        bx0,bx1,by0,by1=xs.min(),xs.max()+1,ys.min(),ys.max()+1
        out=np.zeros((by1-by0,bx1-bx0,4),np.uint8)
        k=keep[by0:by1,bx0:bx1]; out[...,:3]=crop[by0:by1,bx0:bx1,:3]; out[...,3]=np.where(k,255,0)
        Image.fromarray(out).save(f'frames/{ch}_{name}.png')
        meta[ch][name]=(int(bx1-bx0),int(by1-by0))
    print(ch,meta[ch])
json.dump(meta,open('frames/meta.json','w'))
# test sheets on magenta
for ch in SH:
    names=[n for n,_ in SH[ch][2]]
    ims=[Image.open(f'frames/{ch}_{n}.png') for n in names]
    cols=6; cw=max(i.width for i in ims)+20; chh=max(i.height for i in ims)+40
    rows=(len(ims)+cols-1)//cols
    S=Image.new('RGB',(cols*cw,rows*chh),(255,0,255)); d=ImageDraw.Draw(S)
    for k,(n,i) in enumerate(zip(names,ims)):
        x=(k%cols)*cw+10; y=(k//cols)*chh+30
        S.paste(i,(x,y+chh-40-i.height),i); d.text((x,y-24),n,fill=(255,255,255))
    S.thumbnail((1800,1800)); S.save(f'test_{ch}.png'); print(ch,S.size)
