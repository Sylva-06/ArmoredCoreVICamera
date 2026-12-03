"""Original AC6 camera VI monogram; editable polygons, transparent SVG/PNG/ICO."""
from pathlib import Path
from PIL import Image,ImageDraw
ROOT=Path(__file__).resolve().parent
# An open V, swept mechanical wings, and a separate red I. No game artwork.
SHAPES=[('#D7DBDE',[(56,128),(164,144),(258,348),(224,408),(124,228)]),
        ('#A8AFB5',[(254,282),(338,142),(440,128),(368,230),(290,350)]),
        ('#E7EEF2',[(358,280),(396,256),(396,398),(358,416)])]
def render(size):
 scale=4;im=Image.new('RGBA',(size*scale,size*scale),(0,0,0,0));draw=ImageDraw.Draw(im)
 for color,points in SHAPES:draw.polygon([(x*size*scale/512,y*size*scale/512) for x,y in points],fill=color)
 return im.resize((size,size),Image.Resampling.LANCZOS)
svg='<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 512 512"><title>Armored Core VI Camera — original VI mark</title>'+''.join('<polygon fill="'+color+'" points="'+' '.join(str(x)+','+str(y) for x,y in points)+'"/>' for color,points in SHAPES)+'</svg>\n'
(ROOT/'camera-icon.svg').write_text(svg,encoding='utf-8')
render(512).save(ROOT/'camera-icon.png')
render(256).save(ROOT/'camera-icon.ico',sizes=[(n,n) for n in (16,20,24,32,40,48,64,128,256)])
print('Generated original VI SVG, transparent PNG and 9-size ICO.')
