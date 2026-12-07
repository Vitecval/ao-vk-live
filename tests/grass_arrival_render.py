"""Native image and validation checks for gradual grass arrival, including both shadow passes."""
from pathlib import Path
import argparse,hashlib,json,os,re,subprocess
import numpy as np
from PIL import Image

p=argparse.ArgumentParser(description=__doc__);p.add_argument('--build',type=Path,required=True);p.add_argument('--output',type=Path,required=True)
a=p.parse_args();root=Path(__file__).resolve().parents[1];build=a.build.resolve();out=a.output.resolve();out.mkdir(parents=True,exist_ok=True)
records=[];images=[]
env=dict(os.environ,AOVK_TEST_GRASS_DENSITY='6',VK_LOADER_LAYERS_DISABLE='~implicit~',
         VK_LAYER_PATH=str(root/'build/deps/vulkan-validation-1.4.321/build-x86/layers'),
         VK_INSTANCE_LAYERS='VK_LAYER_KHRONOS_validation',VK_LAYER_VALIDATE_SYNC='1')
def run(name,step,extra=()):
    folder=out/name;folder.mkdir(exist_ok=True)
    cmd=[str(build/'rvk_demo.exe'),'--grass-bench','--grass-bench-still','--grass-field-dist','30',
         '--grass-bench-rise','1','--grass-bench-pitch','.3','--grass-shadow','0','--frames','180',
         '--fixed-clock',str(step),'--size','640','480','--profile-window','--shot','result.bmp',*extra]
    with (folder/'run.log').open('w') as f:subprocess.run(cmd,cwd=folder,env=env,stdout=f,stderr=subprocess.STDOUT,check=True,timeout=300)
    log=(folder/'run.log').read_text(errors='replace');assert not re.search(r'VUID-|Validation Error|SYNC-HAZARD|device lost',log,re.I),name
    dump=(folder/'grass-frame.txt').read_text(errors='replace')
    arrival=re.search(r'# Grass arrival: (\d+) of (\d+) visible tiles transitioning; age ([\d.]+)\.\.([\d.]+)',dump)
    assert arrival,name
    records.append(dict(case=name,arrival=arrival.group(),profiles=[x for x in log.splitlines() if 'window:' in x]))
    print(name,arrival.group(),flush=True)
    return np.asarray(Image.open(folder/'result.bmp').convert('RGB')).astype(np.int16),dump

for name,step in [('early',1),('middle',5),('settled',16.666667)]:
    img,dump=run(name,step);images.append(img)
    count=int(re.search(r'Grass arrival: (\d+)',dump).group(1))
    assert (count>0)==(name!='settled'),(name,count)
early,middle,settled=images
changed=lambda x,y:int(np.count_nonzero(np.max(np.abs(x-y),axis=-1)>2))
assert changed(early,middle)>300 and changed(middle,settled)>300,'Grass did not gradually arrive'
# A texture arriving late and a live near/far change must keep using valid
# packed arrival bits rather than interpreting those bits as the LOD flag.
_,dump=run('late-ground',16.666667,['--grass-bench-loading','90'])
_,dump=run('sun-and-point-shadows',16.666667,['--grass-shadow','1','--grass-bench-lamp','--shadows','--point-shadows','4'])
assert 'point shadows' in dump
(out/'RESULTS.json').write_text(json.dumps(dict(result='passed',rendererSha256=hashlib.sha256((build/'ao-vk.dll').read_bytes()).hexdigest(),
    earlyToMiddlePixels=changed(early,middle),middleToSettledPixels=changed(middle,settled),validationErrors=0,cases=records),indent=2)+'\n')
print('Grass arrival checks passed',flush=True)
