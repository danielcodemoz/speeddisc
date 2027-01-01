from pathlib import Path
from PIL import Image, ImageDraw, ImageFont
import math, os, sys

out = Path(sys.argv[1])
# Use the highest-resolution image contained in the genuine Windows icon.
ico = Image.open(out / "speeddisc.ico")
logo = ico.ico.getimage(max(ico.ico.sizes())).convert("RGBA")
S = 4
def font(size, bold=False):
    name = "seguisb.ttf" if bold else "segoeui.ttf"
    file = Path(os.environ.get("WINDIR", r"C:\Windows")) / "Fonts" / name
    return ImageFont.truetype(str(file), size*S) if file.exists() else ImageFont.load_default(size=size*S)
def centered(draw, pos, text, size, colour, bold=False):
    draw.text((pos[0]*S,pos[1]*S),text,font=font(size,bold),fill=colour,anchor="mm")
def panel(width,height,name,header=False):
    im=Image.new("RGB",(width*S,height*S))
    d=ImageDraw.Draw(im)
    c1=(13,52,42) if not header else (247,244,235)
    c2=(28,103,78) if not header else (220,232,210)
    for y in range(height*S):
        t=y/max(1,height*S-1);c=tuple(round(a+(b-a)*t) for a,b in zip(c1,c2))
        d.line((0,y,width*S,y),fill=c)
    if not header:
        for i in range(4):
            cx,cy=width*.54,height*.84
            rad=55+18*i
            box=((cx-rad)*S,(cy-rad)*S,(cx+rad)*S,(cy+rad)*S)
            d.arc(box,195,345,fill=(183,149,82) if i%2==0 else (119,171,145),width=S)
        d.rounded_rectangle((21*S,40*S,143*S,162*S),radius=24*S,fill=(232,236,220))
        size=94*S; l=logo.resize((size,size),Image.Resampling.LANCZOS); im.paste(l,((width*S-size)//2,54*S),l)
        centered(d,(82,189),"SpeedDisc",18,(246,246,232),True)
        centered(d,(82,211),"WINDOWS",10,(225,204,145),True)
        centered(d,(82,285),"DANIELPRO",9,(238,238,219),True)
    else:
        for i in range(3):
            x=104+10*i;d.arc(((x-48)*S,-20*S,(x+48)*S,76*S),65,245,fill=(186,201,166),width=S)
        size=46*S;l=logo.resize((size,size),Image.Resampling.LANCZOS);im.paste(l,(97*S,5*S),l)
        d.rounded_rectangle((7*S,25*S,61*S,30*S),radius=2*S,fill=(20,84,62))
        d.rounded_rectangle((7*S,34*S,45*S,37*S),radius=2*S,fill=(174,132,66))
    # MUI's fixed bitmap sizes: supersample so native NSIS art is crisp.
    im.resize((width,height),Image.Resampling.LANCZOS).save(out/name,"BMP")
panel(164,314,"setup-welcome.bmp")
panel(150,57,"setup-header.bmp",True)
