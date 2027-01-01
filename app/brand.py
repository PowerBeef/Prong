#!/usr/bin/env python3
# Draws the mark, its loading animation, the wordmark and the app icons. Run after changing any of them; writes brand/*.svg and icons/*.svg
import os
from fontTools.ttLib import TTFont
from fontTools.pens.svgPathPen import SVGPathPen
from fontTools.pens.transformPen import TransformPen
here=os.path.dirname(os.path.abspath(__file__)); os.makedirs(here+'/brand',exist_ok=True); X=34; Y=27
C={'b':('#7ab4ff','#2f78ff','#2257f0'),'g':('#6df0a6','#1fc76b','#0fa75c'),'y':('#ffe58a','#ffc928','#ffab12'),'r':('#ff8f7d','#ff4a4a','#f0304c')}
def defs(p): return '<defs>'+''.join(f'<linearGradient id="{p}{k}" gradientUnits="userSpaceOnUse" x1="8" y1="2" x2="46" y2="60"><stop stop-color="{c[0]}"/><stop offset=".45" stop-color="{c[1]}"/><stop offset="1" stop-color="{c[2]}"/></linearGradient>' for k,c in C.items())+f'<linearGradient id="{p}e" gradientUnits="userSpaceOnUse" x1="10" y1="0" x2="50" y2="60"><stop stop-color="#fff" stop-opacity=".9"/><stop offset=".4" stop-color="#fff" stop-opacity=".12"/><stop offset=".75" stop-color="#fff" stop-opacity=".1"/><stop offset="1" stop-color="#fff" stop-opacity=".55"/></linearGradient></defs>'
# Three lines, each a stem that runs into three quarters of a ring: together a P, apart the prongs. Their colours are the
# pad's buttons, with Start as the dot in the middle.
LINES=(('b',23,61),('g',17,57),('y',11,53)); W=5.4
def line(p,k,r,end):
    o,i,c=r+W/2,r-W/2,W/2; d=f'M{X-o:.2f} {end-c:.2f}V{Y}A{o:.2f} {o:.2f} 0 1 1 {X} {Y+o:.2f}A{c:.2f} {c:.2f} 0 0 1 {X} {Y+i:.2f}A{i:.2f} {i:.2f} 0 1 0 {X-i:.2f} {Y}V{end-c:.2f}A{c:.2f} {c:.2f} 0 0 1 {X-o:.2f} {end-c:.2f}z'
    return f'<path d="{d}" fill="url(#{p}{k})"/><path d="{d}" fill="none" stroke="url(#{p}e)" stroke-width=".55"/>'
def mark(p): return defs(p)+''.join(line(p,*l) for l in LINES)+f'<circle cx="{X}" cy="{Y}" r="5.6" fill="url(#{p}r)"/><circle cx="{X}" cy="{Y}" r="5.3" fill="none" stroke="url(#{p}e)" stroke-width=".55"/>'
f=TTFont(os.path.dirname(here)+'/node_modules/@fontsource/unbounded/files/unbounded-latin-600-normal.woff2'); gs=f.getGlyphSet(); cmap=f.getBestCmap(); k=26/f['OS/2'].sCapHeight; x=70; word=''
for c in 'Prong':
    pen=SVGPathPen(gs,ntos=lambda v:f'{v:.2f}'.rstrip('0').rstrip('.')); gs[cmap[ord(c)]].draw(TransformPen(pen,(k,0,0,-k,x,44))); word+=pen.getCommands(); x+=gs[cmap[ord(c)]].width*k-1.1
save=lambda n,s:open(here+n,'w').write(s)
save('/brand/mark.svg',f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 64 64">{mark("m")}</svg>')
save('/brand/logo.svg',f'<svg viewBox="6 0 {x-6:.0f} 64" role="img" aria-label="Prong">{mark("k")}<path d="{word}" fill="#fff"/></svg>')
# While a game loads the lines draw themselves, one after the other. Where that isn't animated they are simply there.
strokes=''.join(f'<path d="M{X-r} {end-W/2}V{Y}A{r} {r} 0 1 1 {X} {Y+r}" pathLength="100" stroke="url(#l{k})" style="animation-delay:{i*.14}s"/>' for i,(k,r,end) in enumerate(LINES))
save('/brand/boot.svg',f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 64 64"><style>path{{fill:none;stroke-width:{W};stroke-linecap:round;stroke-dasharray:100 200;animation:d 2.2s cubic-bezier(.5,0,.2,1) infinite}}circle{{transform-origin:{X}px {Y}px;animation:p 2.2s .5s ease-in-out infinite}}@keyframes d{{0%{{stroke-dashoffset:104}}45%,70%{{stroke-dashoffset:0}}100%{{stroke-dashoffset:-104}}}}@keyframes p{{0%,100%{{transform:scale(.2)}}35%,60%{{transform:none}}}}@media(prefers-reduced-motion:reduce){{*{{animation:none!important}}}}</style>{defs("l")}{strokes}<circle cx="{X}" cy="{Y}" r="5.6" fill="url(#lr)"/></svg>')
# The icon that phones cut into their own shape, and the one for Windows and Linux, which show it as it is: with round corners, and
# a larger mark, because a taskbar is small.
GROUND='<linearGradient id="bg" x1="0" y1="0" x2="0" y2="1"><stop stop-color="#3b3f5c"/><stop offset=".55" stop-color="#1b1d2b"/><stop offset="1" stop-color="#0d0e15"/></linearGradient><filter id="sh" x="-20%" y="-20%" width="140%" height="150%"><feDropShadow dx="0" dy="1.6" stdDeviation="2" flood-color="#000" flood-opacity=".5"/></filter>'
def tile(shape,place): return f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 512 512"><defs>{GROUND}</defs>{shape}<g transform="{place}" filter="url(#sh)">{mark("i")}</g></svg>'
save('/icons/icon.svg',tile('<rect width="512" height="512" fill="url(#bg)"/>','translate(101 97) scale(4.9)'))
save('/icons/app.svg',tile('<rect x="12" y="12" width="488" height="488" rx="112" fill="url(#bg)"/><rect x="14" y="14" width="484" height="484" rx="110" fill="none" stroke="#fff" stroke-opacity=".16" stroke-width="4"/>','translate(42 42) scale(6.5)'))
