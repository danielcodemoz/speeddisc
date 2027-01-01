from pathlib import Path
from PIL import Image, ImageDraw
import sys

out = Path(sys.argv[1])
logo = Image.open(out / "speeddisc-logo.png").convert("RGBA")
def draw_panel(width, height, name, size, bg, accent):
    im = Image.new("RGB", (width, height), bg)
    draw = ImageDraw.Draw(im)
    # Native Setup art: use the actual SpeedDisc logo and Focus palette.
    for y in range(height):
        frac = y / max(1,height-1)
        c = tuple(round(bg[i]*(1-frac)+accent[i]*frac) for i in range(3))
        draw.line((0,y,width,y),fill=c)
    draw.arc((-width*.75, height*.42, width*1.4, height*1.42),0,360,fill=(194,139,57),width=2)
    draw.arc((-width*.62, height*.47, width*1.26, height*1.35),0,360,fill=(221,207,174),width=1)
    image = logo.copy()
    image.thumbnail(size,Image.Resampling.LANCZOS)
    im.paste(image, ((width-image.width)//2,(height-image.height)//3), image)
    im.save(out/name,format="BMP")
draw_panel(164,314,"setup-welcome.bmp",(110,110),(16,56,45),(38,87,62))
draw_panel(150,57,"setup-header.bmp",(49,49),(245,241,233),(223,234,218))
