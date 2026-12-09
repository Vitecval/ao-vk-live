"""Dust-only density reduction; other classified ambient particles are unchanged."""
import argparse,hashlib,json,os,re,subprocess
from pathlib import Path
import numpy as np
from PIL import Image
p=argparse.ArgumentParser();p.add_argument('--before',type=Path,required=True);p.add_argument('--build',type=Path,required=True);p.add_argument('--output',type=Path,required=True)
a=p.parse_args();out=a.output.resolve();out.mkdir(parents=True,exist_ok=True);images={};rows=[]
for version,build in [('before',a.before.resolve()),('after',a.build.resolve())]:
 for style,name in [(2,'dust'),(3,'spores'),(1,'fireflies'),(7,'ash')]:
  folder=out/(version+'-'+name);folder.mkdir(exist_ok=True)
  cmd=[str(build/'rvk_demo.exe'),'--shared-terrain-test','--hdr','--terrain-lighting-fixture','--terrain-blend','2',
       '--ambient-life-fixture','3','--area-zone','655','--ambient-life','1.5','--ambient-style',str(style),
       '--size','960','640','--frames','180','--fixed-clock','16.666667','--shot','result.bmp']
  with (folder/'run.log').open('w') as f:subprocess.run(cmd,cwd=folder,stdout=f,stderr=subprocess.STDOUT,check=True,timeout=600)
  log=(folder/'run.log').read_text(errors='replace');dump=(folder/'terrain-frame.txt').read_text()
  assert not re.search(r'VUID-|Validation Error|device lost',log,re.I)
  assert 'density 1.50' in dump,name
  images[version,name]=np.asarray(Image.open(folder/'result.bmp').convert('RGB')).astype(int)
  rows.append(dict(case=folder.name,ambient=re.findall(r'^# Ambient (?:life|kinds):.*$',dump,re.M)))
  print(folder.name+' passed',flush=True)
changed=int(np.any(np.abs(images['before','dust']-images['after','dust'])>1,axis=2).sum());assert changed>10,'Dust density did not visibly change'
for name in ['spores','fireflies','ash']:assert np.array_equal(images['before',name],images['after',name]),name+' was changed with dust'
(out/'RESULTS.json').write_text(json.dumps(dict(result='passed',rendererSha256=hashlib.sha256((a.build/'ao-vk.dll').read_bytes()).hexdigest(),dustMultiplier=.4,otherKindsExact=True,dustChangedPixels=changed,cases=rows),indent=2)+'\n')
