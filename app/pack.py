#!/usr/bin/env python3
# puts the whole app into one HTML file: pack.py [output] [--page] [--nojspi]
# pack.py --site writes the same page for GitHub Pages into docs/, with its icons and manifest as files next to it
import base64,gzip,json,os,re,sys
here=os.path.dirname(os.path.abspath(__file__)); root=os.path.dirname(here); web=root+'/core/'; args=[a for a in sys.argv[1:] if not a.startswith('--')]; site='--site' in sys.argv; out=args[0] if args else root+('/docs/index.html' if site else '/dist/prong.html'); address='https://powerbeef.github.io/Prong/'
read=lambda p,m='r':open(p,m).read()
def packed(data): return base64.b64encode(gzip.compress(data if isinstance(data,bytes) else data.encode(),9,mtime=0)).decode()
js=lambda s:s.replace('</script','<\\/script').replace('<!--','<\\!--')
fonts=''
for fam,name,weights in (('unbounded','Unbounded',(600,)),('onest','Onest',(400,500,600))):
    for w in weights: fonts+=f"@font-face{{font-family:{name};font-weight:{w};font-display:swap;src:url(data:font/woff2;base64,{base64.b64encode(read(f'{root}/node_modules/@fontsource/{fam}/files/{fam}-latin-{w}-normal.woff2','rb')).decode()}) format('woff2')}}\n"
engine=read(web+'gpu.js')+'\n'+read(web+'out/core.js')+'\n'+read(here+'/worker.js')
engine=re.sub(r"\nif\s*\(typeof module[^\n]*|\nmodule\.exports[^\n]*",'',engine)
app='\n'.join(read(f'{here}/{n}.js') for n in ('store','layout','pads','net','queue','sound','main','together'))
app=re.sub(r"\nif\s*\(typeof module[^\n]*",'',app)
parts={'page':'--page' in sys.argv,'noJSPI':'--nojspi' in sys.argv}
icons=''
about='A Nintendo 64 emulator in one HTML file, with touch controls, controllers and online play. No games included.'
if site:
    import shutil
    os.makedirs(root+'/docs',exist_ok=True); open(root+'/docs/.nojekyll','w').close(); shutil.copy(here+'/sw.js',root+'/docs/sw.js')
    for n in ('180','192','512'): shutil.copy(f'{here}/icons/{n}.png',f'{root}/docs/icon-{n}.png')
    manifest={'id':'/Prong/','name':'Prong','short_name':'Prong','description':about,'display':'fullscreen','background_color':'#14151c','theme_color':'#14151c','start_url':'./','scope':'./','icons':[{'src':'icon-192.png','sizes':'192x192','type':'image/png','purpose':'any'},{'src':'icon-512.png','sizes':'512x512','type':'image/png','purpose':'any maskable'}]}
    open(root+'/docs/manifest.webmanifest','w').write(json.dumps(manifest,indent=1)+'\n')
    icons=f'<link rel="icon" href="icon-192.png"><link rel="apple-touch-icon" href="icon-180.png"><link rel="manifest" href="manifest.webmanifest"><link rel="canonical" href="{address}"><meta property="og:title" content="Prong"><meta property="og:description" content="{about}"><meta property="og:url" content="{address}"><meta property="og:type" content="website"><meta property="og:image" content="{address}screens.png"><meta name="twitter:card" content="summary_large_image">'
else:
    b=lambda n:'data:image/png;base64,'+base64.b64encode(read(f'{here}/icons/{n}.png','rb')).decode()
    manifest={'name':'Prong','short_name':'Prong','display':'fullscreen','background_color':'#14151c','theme_color':'#14151c','start_url':'.','icons':[{'src':b('192'),'sizes':'192x192','type':'image/png','purpose':'any'},{'src':b('512'),'sizes':'512x512','type':'image/png','purpose':'any maskable'}]}
    icons=f'<link rel="icon" href="{b("192")}"><link rel="apple-touch-icon" href="{b("180")}">'
    app+="\nif(location.protocol.startsWith('http')){const m="+json.dumps(manifest)+";m.start_url=m.scope=location.href.split(/[#?]/)[0];const l=document.createElement('link');l.rel='manifest';l.href=URL.createObjectURL(new Blob([JSON.stringify(m)],{type:'application/manifest+json'}));document.head.append(l);}"
data=lambda i,s:f'<script type="text/plain" id="{i}">{s}</script>\n'
script=f'<script type="application/json" id="engine-parts">{json.dumps(parts)}</script>\n'+data('licences',js(read(here+'/licences.txt')))+data('worklet',js(read(here+'/queue.js')+read(here+'/worklet.js')))+data('core-wasm',packed(read(web+'out/core.wasm','rb')))+data('shaders',packed(read(web+'rdp/out/shaders.json')))+data('engine',packed(engine))+data('demo-label','data:image/webp;base64,'+base64.b64encode(read(here+'/icons/demo.webp','rb')).decode())+data('demo-rom',packed(read(root+'/demo/bumper.z64','rb')))+'<script>\n"use strict";\n'+js(app)+'\n</script>'
html=read(here+'/index.html')
for k,v in (('<!--icons-->',icons),('/*fonts*/',fonts),('/*style*/',read(here+'/style.css').replace('/*boot*/','data:image/svg+xml;base64,'+base64.b64encode(read(here+'/brand/boot.svg','rb')).decode())),('<!--logo-->',read(here+'/brand/logo.svg')),('<!--script-->',script)): assert k in html,k; html=html.replace(k,v)
os.makedirs(os.path.dirname(os.path.abspath(out)),exist_ok=True); open(out,'w').write(html); print(out,round(len(html)/1e6,2),'MB')
