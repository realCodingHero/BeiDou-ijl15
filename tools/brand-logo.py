# Placeholder SilverMoonMS brand artwork, drawn at 4x and reduced.
import math,sys,os
from PIL import Image,ImageDraw,ImageFont,ImageFilter,ImageChops
F='C:/Windows/Fonts/'
def grad(size,top,bottom):
    g=Image.new('RGB',(1,256))
    for y in range(256): g.putpixel((0,y),tuple(round(a+(b-a)*y/255) for a,b in zip(top,bottom)))
    return g.resize(size)
def leaf(n):
    # maple leaf outline, unit box, y down
    p=[(0,-1),(.17,-.62),(.42,-.74),(.36,-.3),(.66,-.52),(.74,-.36),(1,-.4),(.86,-.05),(.98,.06),(.52,.38),(.58,.55),(.06,.46),(.04,1)]
    pts=p+[(-x,y) for x,y in reversed(p[1:])]
    return [(n*(x*.5+.5),n*(y*.5+.5)) for x,y in pts]
def emblem(n):
    s=n*4; m=Image.new('L',(s,s)); d=ImageDraw.Draw(m)
    d.ellipse((s*.04,s*.04,s*.96,s*.96),fill=255)
    cut=Image.new('L',(s,s)); ImageDraw.Draw(cut).ellipse((s*.30,-s*.04,s*1.10,s*.76),fill=255)
    m=ImageChops.subtract(m,cut)
    out=Image.new('RGBA',(s,s)); out.paste(grad((s,s),(250,252,255),(128,146,180)),(0,0),m)
    edge=ImageChops.subtract(m,m.filter(ImageFilter.MinFilter(2*(s//120)+1)))
    out.paste((70,86,122,255),(0,0),edge)
    k=int(s*.52); lm=Image.new('L',(k,k)); ImageDraw.Draw(lm).polygon(leaf(k),fill=255); lm=lm.rotate(-18,resample=Image.BICUBIC)
    L=Image.new('RGBA',(k,k)); L.paste(grad((k,k),(255,92,72),(196,18,22)),(0,0),lm)
    out.alpha_composite(L,(int(s*.42),int(s*.13)))
    return out.resize((n,n),Image.LANCZOS)
def text(t,font,size,top,bottom,stroke,sw):
    f=ImageFont.truetype(F+font,size*4)
    if 'VF' in font: f.set_variation_by_axes([800])
    b=f.getbbox(t,stroke_width=sw*4); w,h=b[2]-b[0]+8,b[3]-b[1]+8
    o=Image.new('L',(w,h)); ImageDraw.Draw(o).text((4-b[0],4-b[1]),t,font=f,fill=255,stroke_width=sw*4,stroke_fill=255)
    i=Image.new('L',(w,h)); ImageDraw.Draw(i).text((4-b[0],4-b[1]),t,font=f,fill=255)
    r=Image.new('RGBA',(w,h)); r.paste(stroke+(255,),(0,0),o); r.paste(grad((w,h),top,bottom),(0,0),i)
    return r.resize((round(w/4),round(h/4)),Image.LANCZOS)
def glow(im,r,color=(255,255,255),gain=2.2):
    a=im.getchannel('A').filter(ImageFilter.MaxFilter(2*(r//2)+1)).filter(ImageFilter.GaussianBlur(r/1.6)).point(lambda v:min(255,int(v*gain)))
    g=Image.new('RGBA',im.size,color+(0,)); g.putalpha(a); g.alpha_composite(im); return g
def title(w=397,h=219):
    c=Image.new('RGBA',(w,h)); e=emblem(150); c.alpha_composite(e,(222,14))
    a=text('銀月冒险岛','NotoSerifSC-VF.ttf',42,(74,98,150),(18,28,66),(255,255,255),2); c.alpha_composite(a,(14,92))
    b=text('SilverMoonMS','georgiab.ttf',27,(70,80,104),(16,20,36),(255,255,255),2); c.alpha_composite(b,(66,157))
    return glow(c,7)
def web(n=1024):
    c=Image.new('RGBA',(n,n)); c.alpha_composite(emblem(560),(232,60))
    a=text('銀月冒险岛','NotoSerifSC-VF.ttf',150,(74,98,150),(18,28,66),(255,255,255),4); c.alpha_composite(a,((n-a.width)//2,660))
    b=text('SilverMoonMS','georgiab.ttf',92,(90,104,136),(36,46,80),(255,255,255),3); c.alpha_composite(b,((n-b.width)//2,860))
    return c
if __name__=='__main__':
    o=sys.argv[1]; os.makedirs(o,exist_ok=True)
    title().save(o+'/title.png'); web().save(o+'/logo.png')
    e=emblem(256); e.save(o+'/icon.png'); e.save(o+'/SilverMoonMS.ico',sizes=[(16,16),(24,24),(32,32),(48,48),(64,64),(128,128),(256,256)])
    s=Image.new('RGB',(1000,620),(70,110,150)); 
    s.paste(title(),(10,10),title()); t=web(500); 
    w=web().resize((560,560),Image.LANCZOS); s.paste(w,(420,20),w)
    for i,k in enumerate((16,32,48,128)): z=e.resize((k,k),Image.LANCZOS); s.paste(z,(10+i*60,300),z)
    s.save(o+'/preview.png')
