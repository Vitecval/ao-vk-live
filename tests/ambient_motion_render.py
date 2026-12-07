"""Check ambient density and image visibility in representative native habitats; record timings."""
from pathlib import Path
import argparse,hashlib,json,re,subprocess
import numpy as np
from PIL import Image

p=argparse.ArgumentParser(description=__doc__);p.add_argument('--build',type=Path,required=True);p.add_argument('--output',type=Path,required=True)
a=p.parse_args();build=a.build.resolve();out=a.output.resolve();out.mkdir(parents=True,exist_ok=True);records=[]
for name,zone,fixture in [('city',655,3),('woodland',655,1),('snow',4320,3)]:
    images=[]
    for density in [0,1.5]:
        folder=out/f'{name}-{density}';folder.mkdir(exist_ok=True)
        command=[str(build/'rvk_demo.exe'),'--shared-terrain-test','--hdr','--terrain-lighting-fixture',
                 '--terrain-blend','2','--size','960','640','--fixed-clock','16.666667','--frames','360',
                 '--profile-window','--ambient-life-fixture',str(fixture),'--area-zone',str(zone),
                 '--ambient-life',str(density),'--shot','result.bmp']
        with (folder/'run.log').open('w') as log:subprocess.run(command,cwd=folder,stdout=log,stderr=subprocess.STDOUT,check=True,timeout=240)
        log=(folder/'run.log').read_text(errors='replace');dump=(folder/'terrain-frame.txt').read_text(errors='replace')
        assert not re.search(r'VK_ERROR|VUID-|device lost|allocation failed',log,re.I)
        if density:assert re.search(r'# Ambient life:.*density 1.50',dump),name
        else:assert '# Ambient life:' not in dump
        records.append(dict(case=folder.name,ambient=re.findall(r'^# Ambient (?:life|kinds):.*$',dump,re.M),
                            profiles=[x for x in log.splitlines() if 'window:' in x]))
        images.append(np.asarray(Image.open(folder/'result.bmp').convert('RGB')).astype(np.int16))
        print(folder.name,'passed',flush=True)
    changed=int(np.count_nonzero(np.max(np.abs(images[1]-images[0]),axis=-1)>1))
    assert changed>5,(name,changed)
(out/'RESULTS.json').write_text(json.dumps(dict(result='passed',rendererSha256=hashlib.sha256((build/'ao-vk.dll').read_bytes()).hexdigest(),cases=records),indent=2)+'\n')
print('Ambient rendering checks passed',flush=True)
