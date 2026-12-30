#!/usr/bin/env python3
"""GLSL -> SPIR-V (glslang) -> WGSL (naga). Writes out/shaders.json. Only needed after changing a shader."""
import subprocess,sys,os,json,re
D=os.path.dirname(os.path.abspath(__file__)); S=D+'/shaders/'; O=D+'/out/'; os.makedirs(O,exist_ok=True)
G=os.environ.get('GLSLANG','glslang')
out={}
for f in ['tmem_update.comp','span_setup.comp','tile_binning_combined.comp','ubershader.comp']:
    if not os.path.exists(S+f): continue
    n=f.split('.')[0]
    r=subprocess.run([G,'-V','--target-env','vulkan1.1','-I'+S,S+f,'-o',O+n+'.spv'],capture_output=True,text=True)
    if r.returncode: print(n, "\n".join(l for l in r.stdout.split("\n") if l)[:2500]); continue
    r=subprocess.run(['naga',O+n+'.spv',O+n+'.wgsl'],capture_output=True,text=True)
    if r.returncode: print(n,(r.stdout+r.stderr)[:3000]); continue
    out[n]=open(O+n+'.wgsl').read(); print(n,len(out[n]))
C=open(S+'vi_common.wgsl').read()
for f in ['upload','vi_filter','vi_scale','present']:
    if not os.path.exists(S+f+'.wgsl'): continue
    out[f]=open(S+f+'.wgsl').read().replace('//include vi_common\n',C)
    open(O+f+'.wgsl','w').write(out[f])
    r=subprocess.run(['naga',O+f+'.wgsl'],capture_output=True,text=True)
    if r.returncode: print(f,(r.stdout+r.stderr)[:3000])
    else: print(f,len(out[f]))
open(D+'/out/shaders.json','w').write(json.dumps(out))
