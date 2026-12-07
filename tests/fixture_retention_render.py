"""Native regression: a culled lamp must still light visible ground, within existing budgets."""
from pathlib import Path
import argparse, hashlib, json, os, re, subprocess
import numpy as np
from PIL import Image

p=argparse.ArgumentParser(description=__doc__)
p.add_argument('--build',type=Path,required=True);p.add_argument('--output',type=Path,required=True)
p.add_argument('--fixture',type=Path,required=True);p.add_argument('--mesh-ids',type=Path,required=True)
a=p.parse_args();build=a.build.resolve();out=a.output.resolve();out.mkdir(parents=True,exist_ok=True);records=[]
common=['--world-life-lab','--leaf-tree',str(a.fixture.resolve()),'--leaf-off','--leaf-lamp-fixture',
        '--hdr','--pixel-lighting','--light-override','--sky-zone','655','--sun-dir','.6','.7','.3',
        '--pt-light','.25','--mesh-ids',str(a.mesh_ids.resolve()),'--leaf-cam-dist','16','--leaf-cam-height','3',
        '--size','960','640','--frames','80','--fixed-clock','250','--dump','frame.txt','--shot','result.bmp']
def run(name,extra):
    folder=out/name;folder.mkdir(exist_ok=True)
    with (folder/'run.log').open('w') as log:
        subprocess.run([str(build/'rvk_demo.exe'),*common,*map(str,extra)],cwd=folder,stdout=log,stderr=subprocess.STDOUT,check=True,timeout=240)
    log=(folder/'run.log').read_text(errors='replace');assert not re.search(r'VUID-|VK_ERROR|device lost',log,re.I),name
    dump=(folder/'frame.txt').read_text(errors='replace')
    img=np.asarray(Image.open(folder/'result.bmp').convert('RGB')).astype(np.int16)
    records.append(dict(case=name,diagnostics=re.findall(r'^# Fixed fixtures:.*$',dump,re.M)))
    print(name,'rendered',flush=True);return img,dump

visible,_=run('visible',[])
hidden,dump=run('culled',['--fixture-hidden-after',16])
assert re.search(r'Fixed fixtures: [1-9]\d* remembered.*[1-9]\d* restored offscreen',dump)
off,offdump=run('culled-off',['--fixture-hidden-after',16,'--world-life',0])
gain=float((hidden-off)[450:].mean());assert gain>.5,gain
# The light pool survives sixteen seconds without a single lamp submission.
# Its own missing geometry can affect shadows above this ground-only region.
error=float(np.abs(visible-hidden)[500:].mean());assert error<.5,error
returned,dump=run('returned',['--fixture-hidden-after',16,'--fixture-return-after',48])
assert float(np.abs(returned-visible)[450:].mean())<.05,'Lamp return doubled or changed the pool'
disabled,dump=run('disabled',['--fixture-hidden-after',16,'--fixture-off-after',32])
assert float(np.abs(disabled-off)[450:].mean())<.05,'Disabled world lighting left a stale pool'
reset,dump=run('new-instance',['--fixture-hidden-after',16,'--fixture-reset-after',32])
assert 'Fixed fixtures: 0 remembered' in dump,'Fixture escaped its scene generation'
assert float(np.abs(reset-off)[450:].mean())<.05,'New instance inherited old lighting'
day,dump=run('day-hidden',['--fixture-hidden-after',16,'--fixture-day-after',32])
dayoff,_=run('day-off',['--fixture-hidden-after',16,'--fixture-day-after',32,'--world-life',0])
assert float(np.abs(day-dayoff)[450:].mean())<.05,'Retained nighttime pool ignored daylight'
shadow,dump=run('culled-shadow',['--fixture-hidden-after',16,'--fixture-occluder','--point-shadows',4,'--shadows'])
assert re.search(r'cube [1-4] at',dump),'Existing shadow budget was not exercised'
assert not re.search(r'cube [5-9] at',dump),'Shadow budget increased'
away=['--fixture-look-away-after',16,'--leaf-cam-dist',6]
control,_=run('behind-control',away)
behind,dump=run('behind-culled',[*away,'--fixture-hidden-after',16])
dark,_=run('behind-off',[*away,'--fixture-hidden-after',16,'--world-life',0])
assert re.search(r'[1-9]\d* restored offscreen',dump),'Light sphere behind eye was culled'
assert float(np.abs(behind-control)[450:].mean())<.05,'Turning away changed visible pool'
assert float((behind-dark)[450:].mean())>.03,'Behind-camera pool not visible'
assert int(np.count_nonzero(np.max(np.abs(behind-dark),axis=-1)>1))>200
_,far=run('departed',['--fixture-hidden-after',16,'--leaf-cam-travel',180])
assert 'Fixed fixtures: 0 remembered' in far,'Distant fixtures retained beyond local cache range'
report=dict(result='passed',rendererSha256=hashlib.sha256((build/'ao-vk.dll').read_bytes()).hexdigest(),
            hiddenGroundGain=gain,visibleGroundDifference=error,cases=records,retailClientsChanged=False)
(out/'RESULTS.json').write_text(json.dumps(report,indent=2)+'\n');print(json.dumps({k:v for k,v in report.items() if k!='cases'}))
