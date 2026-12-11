"""Original geometric store art; no official console logos or product art."""
from pathlib import Path
from PIL import Image,ImageDraw,ImageFont
import shutil
r=Path(__file__).resolve().parents[1]
fp=Path('C:/Windows/Fonts/segoeuib.ttf')
if not fp.exists():fp=Path('/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf')
def font(n):return ImageFont.truetype(str(fp),n)
def title_logo(text,size=94):
    f=font(size);b=f.getbbox(text);im=Image.new('RGBA',(b[2]-b[0]+8,b[3]-b[1]+8));ImageDraw.Draw(im).text((4-b[0],4-b[1]),text,font=f,fill=(246,244,255,255));return im.crop(im.getbbox())
def art(size,kind,title,mode):
    w,h=size;im=Image.new('RGB',size);d=ImageDraw.Draw(im)
    accent={'snes':(100,194,241),'coindash':(255,201,104),'gothicvania':(224,114,183),'noudar':(157,211,121),'rocket':(147,207,247),'pets':(225,156,244)}[kind]
    for y in range(h):
        t=y/h;d.line((0,y,w,y),fill=(int(15+10*t),int(18+7*t),int(34+22*t)))
    hero=mode=='hero';icon=mode=='icon';cover=mode=='cover'
    cx=w*.74 if hero else w*.5;cy=h*.51 if hero or icon else h*.55;s=min(w,h)*(.7 if icon else .65)
    if kind=='snes':
        x=cx-s*.5;y=cy-s*.4
        d.rounded_rectangle((x,y,x+s,y+s*.8),radius=s*.11,fill=(47,43,81),outline=accent,width=max(2,int(s*.014)))
        d.rounded_rectangle((x+s*.14,y+s*.12,x+s*.86,y+s*.54),radius=s*.04,fill=(22,23,45))
        for dx,dy,c in [(.37,.32,(129,190,244)),(.5,.19,(143,223,187)),(.63,.32,(235,149,189)),(.5,.45,(243,204,134))]:
            rad=s*.065;px=x+s*dx;py=y+s*dy;d.ellipse((px-rad,py-rad,px+rad,py+rad),fill=c)
        for i in range(8):
            px=x+s*(.2+i*.08);d.rounded_rectangle((px,y+s*.65,px+s*.035,y+s*.77),radius=s*.01,fill=(227,190,115))
    elif kind=='coindash':
        d.rounded_rectangle((cx-s*.42,cy+s*.23,cx+s*.42,cy+s*.32),radius=s*.035,fill=accent)
        for dx,dy in [(-.3,-.2),(.03,-.4),(.35,.02)]:
            rad=s*.065;px=cx+dx*s;py=cy+dy*s;d.ellipse((px-rad,py-rad,px+rad,py+rad),fill=(220,233,246))
        d.line((cx-s*.2,cy+s*.12,cx+s*.2,cy-s*.26),fill=(80,103,133),width=max(2,int(s*.02)))
    elif kind=='rocket':
        d.ellipse((cx-s*.53,cy-s*.46,cx-s*.15,cy-s*.08),fill=(68,88,112))
        for dx,dy in [(-.5,.1),(.4,-.3),(.52,.18),(-.12,-.47)]:
            px=cx+dx*s;py=cy+dy*s;rad=s*.012;d.ellipse((px-rad,py-rad,px+rad,py+rad),fill=(218,235,245))
        d.polygon([(cx,cy-s*.28),(cx+s*.23,cy+s*.18),(cx-s*.23,cy+s*.18)],fill=(206,222,234))
        d.ellipse((cx-s*.06,cy-s*.02,cx+s*.06,cy+s*.1),fill=(99,151,190))
        d.polygon([(cx-s*.09,cy+s*.2),(cx+s*.09,cy+s*.2),(cx,cy+s*.43)],fill=(249,191,98))
        d.rounded_rectangle((cx-s*.4,cy+s*.47,cx+s*.4,cy+s*.52),radius=s*.015,fill=accent)
    elif kind=='pets':
        for dx,dy,c in [(-.34,.1,(153,211,190)),(0,.1,(153,211,190)),(.34,.1,(153,211,190)),(0,-.25,accent)]:
            x=cx+dx*s-s*.15;y=cy+dy*s-s*.15;d.rounded_rectangle((x,y,x+s*.3,y+s*.3),radius=s*.045,fill=c)
            if dy<0:
                d.polygon([(x,y+s*.05),(x+s*.02,y-s*.1),(x+s*.14,y+s*.05)],fill=c);d.polygon([(x+s*.16,y+s*.05),(x+s*.28,y-s*.1),(x+s*.3,y+s*.05)],fill=c)
                for ex in [.08,.21]:d.ellipse((x+s*ex,y+s*.1,x+s*(ex+.035),y+s*.14),fill=(25,32,49))
    else:
        # An original dungeon doorway and stepped floor; no game art copied.
        x=cx-s*.38;y=cy-s*.4
        d.polygon([(x-s*.15,y+s*.7),(x+s*.75,y+s*.7),(x+s*1.08,y+s*.92),(x-s*.45,y+s*.92)],fill=(43,57,52))
        for side in [0,1]:
            bx=x+side*s*.57
            for row in range(5):
                yy=y+row*s*.14;d.rounded_rectangle((bx,yy,bx+s*.18,yy+s*.12),radius=s*.015,fill=(92+row*5,111+row*4,102+row*3))
        d.rectangle((x+s*.18,y-s*.05,x+s*.58,y+s*.1),fill=(118,139,122))
        d.polygon([(cx-s*.1,cy),(cx,cy-s*.17),(cx+s*.1,cy),(cx,cy+s*.17)],fill=accent)
        d.line((cx,cy+s*.23,cx,cy+s*.45),fill=(217,231,199),width=max(2,int(s*.015)))
    if not hero and not icon:
        fs=int(min(w/(len(title)*.63),h*.095));d.text((w*.08,h*.08),title,font=font(max(14,fs)),fill=(245,245,255))
        d.text((w*.08,h*.89),'PINSTANT  /  '+('CARTRIDGE ENGINE' if kind=='snes' else 'SEGA HOMEBREW'),font=font(max(11,int(w*.022))),fill=accent)
    return im

projects=[('snes','Master System Engine',r/'engines/mastersystem','mastersystem'),('snes','Game Gear Engine',r/'engines/gamegear','gamegear'),('snes','32X Engine',r/'engines/32x','32x'),('coindash','A_KANOID',r/'games/mastersystem-akanoid',None),('coindash','A_KANOID',r/'games/gamegear-akanoid',None),('noudar','Dungeons of Noudar 3D',r/'games/32x-noudar',None),('rocket','Lander1',r/'games/mastersystem-lander1',None),('pets','Petris',r/'games/gamegear-petris',None)]
for kind,title,path,system in projects:
    p=path/'media';p.mkdir(parents=True,exist_ok=True)
    for mode,size in [('icon',(512,512)),('hero',(1920,620)),('card',(1280,720)),('cover',(600,900))]:
        art((size[0]*2,size[1]*2),kind,title,mode).resize(size,Image.Resampling.LANCZOS).save(p/(mode+'.png'))
    title_logo(title).save(p/'logo.png')
    if system:
        out=p/'systems'/system;out.mkdir(parents=True,exist_ok=True)
        for name in ['icon','hero','card']:shutil.copy2(p/(name+'.png'),out/(name+'.png'))
        title_logo(title.replace(' Engine',''),110).save(out/'logo.png')
# Always apply the supplied console marks after the legacy geometry renderer.
from wordmark import main as apply_wordmarks
apply_wordmarks()
print('Sega art and supplied console wordmarks generated.')
