# rasterises an OFL font into one 4-bit alpha sheet per glyph row for the demo cartridge
from PIL import Image,ImageDraw,ImageFont
import os
from fontTools.ttLib import TTFont
f=TTFont(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))+'/node_modules/@fontsource/unbounded/files/unbounded-latin-700-normal.woff2'); f.flavor=None; f.save('unbounded.ttf')
chars='ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789!?.,-+:/ '; H=16; font=ImageFont.truetype('unbounded.ttf',13); out=[]; wid=[]
for c in chars:
    im=Image.new('L',(32,H),0); d=ImageDraw.Draw(im); d.text((1,1),c,font=font,fill=255); w=int(d.textlength(c,font=font))+1; wid.append(min(w,24)); px=im.load()
    im16=[px[x,y]>>4 for y in range(H) for x in range(32)]; out+= [im16[i]<<4|im16[i+1] for i in range(0,len(im16),2)]
open('font.h','w').write('static const char glyphs[] = "%s";\nstatic const u8 glyph_w[] = {%s};\nstatic const u8 font_i4[%d][256] __attribute__((aligned(16))) = {%s};\n'%(chars,','.join(map(str,wid)),len(chars),','.join('{'+','.join(map(str,out[i*256:(i+1)*256]))+'}' for i in range(len(chars)))))
print(len(chars),'glyphs')
