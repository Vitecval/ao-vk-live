"""Exercise real tree crossfades through the colour, depth and sun-shadow paths."""
from pathlib import Path
import json,os,re,subprocess
import numpy as np
from PIL import Image
root=Path(__file__).resolve().parents[1];work=root/'build/horizon-083/fade-check';work.mkdir(parents=True,exist_ok=True)
env=dict(os.environ,RANDYVK_TREE_PREVIEW_DIR=str(root/'build/horizon-083/forest/payload/randy-vk/packs/ao-trees-083-preview'))
base=[str(root/'build/windows-live/rvk_demo.exe'),'--leaf-tree',str(root/'build/horizon-083/forest/tree-library-originals/21025-local.tree'),
    '--mesh-ids',r'F:\AO_SInstall\Anarchy Online\randy-vk\mesh-ids.bin','--size','768','768','--frames','100',
    '--leaf-wind','0','--leaf-fall','0','--shadows','--pixel-lighting']
def run(name,args):
    with (work/(name+'.log')).open('w') as log:subprocess.run(base+args+['--shot',name+'.bmp','--dump',name+'.txt'],cwd=work,env=env,stdout=log,stderr=log,check=True)
    text=(work/(name+'.txt')).read_text();assert '# tree preview:' in text
    return np.asarray(Image.open(work/(name+'.bmp'))).astype(np.int16),text
report={}
for distance in (34.8,90):
    a,dump=run(f'fade-{distance}-depth0',['--leaf-cam-dist',str(distance),'--prepass-eq','0'])
    b,_=run(f'fade-{distance}-depth1',['--leaf-cam-dist',str(distance),'--prepass-eq','1'])
    intervals=[tuple(map(float,m)) for m in re.findall(r'blend ([\d.]+) interval ([\d.]+)\.\.([\d.]+)',dump)]
    assert len(intervals)==2 and abs(intervals[0][2]-intervals[1][1])<.0002
    assert abs(sum(i[0] for i in intervals)-1)<.0002 and intervals[0][1]==0 and intervals[-1][2]==1
    delta=np.abs(a-b);changed=int(np.count_nonzero(np.max(delta,axis=2)>4))
    # Equality mode must use exactly the same per-fragment mask as the colour pass.
    assert changed<100, f'Depth and colour crossfade disagree: {changed} pixels'
    report[str(distance)]={'weights':[x[0] for x in intervals],'depthEqualityChangedPixels':changed,'maximumDepthModeDelta':int(delta.max())}
_,dump=run('camera-sweep',['--frames','180','--leaf-cam-dist','22','--leaf-cam-travel','95','--leaf-film','5','--prepass-eq','1'])
assert 'LOD 2' in dump
assert float(re.search(r'LOD 2[^\n]+blend ([\d.]+)',dump).group(1))>.95
assert len(list(work.glob('film_*.bmp')))>=29
report.update(result='passed',cameraSweepFrames=180,shadowsEnabled=True,retailPlaytest=False)
(work/'RESULTS.json').write_text(json.dumps(report,indent=2)+'\n');print(json.dumps(report,indent=2))
