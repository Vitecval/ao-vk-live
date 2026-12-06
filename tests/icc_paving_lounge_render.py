"""Check ICC paving tone against adjacent asphalt and exact lounge-lamp emitters."""
from pathlib import Path
import argparse,json,re,subprocess
import numpy as np
from PIL import Image

def main():
    p=argparse.ArgumentParser();p.add_argument('--build',type=Path,required=True)
    p.add_argument('--references',type=Path,required=True);p.add_argument('--maps',type=Path,required=True)
    p.add_argument('--lamps',type=Path,required=True);p.add_argument('--mesh-ids',type=Path,required=True)
    p.add_argument('--output',type=Path,required=True);a=p.parse_args()
    out=a.output.resolve();out.mkdir(parents=True,exist_ok=True);exe=(a.build/'rvk_demo.exe').resolve()
    def render(name,args,dump='terrain-frame.txt',frames=64):
        folder=out/name;folder.mkdir(exist_ok=True)
        with (folder/'run.log').open('w') as f:subprocess.run([str(exe),*args,'--darkness','0','--dark-floor','0','--size','512','384','--frames',str(frames),'--shot','result.bmp'],cwd=folder,stdout=f,stderr=f,check=True,timeout=180)
        log=(folder/'run.log').read_text();assert not re.search(r'VUID-|VK_ERROR|crashed|device lost',log,re.I)
        return np.asarray(Image.open(folder/'result.bmp').convert('RGB')).astype(float),(folder/dump).read_text()
    ground=['--shared-terrain-test','--terrain-pebbles','--hdr','--terrain-authored','--terrain-personal',
            '--shared-ground-maps',str(a.maps.resolve()),'--terrain-blend','2','--hd-ground','1','--sky-zone','655','--icc-gloss','.7']
    planes={}
    for identity in [18,21,22]:
        planes[identity],_=render(f'after-{identity}',[*ground,'--terrain-id',str(identity),'--terrain-source',str(a.references.resolve()/f'ground-{identity}.png')])
    roi=lambda x:x[35:345,105:405]
    before18=np.asarray(Image.open(out/'before-18/result.bmp').convert('RGB')).astype(float)
    # Match the old control's frame count separately; native terrain and its
    # probe settle during the first few dozen frames. Colour comparisons below
    # use equally settled 64-frame renders for both surfaces.
    control18,_=render('pavement-control',[*ground,'--terrain-id','18','--terrain-source',str(a.references.resolve()/'ground-18.png')],frames=16)
    assert np.array_equal(control18,before18),'Adjacent pavement changed'
    paving=[]
    for identity in [21,22]:
        new_gap=abs(roi(planes[identity]).mean()-roi(planes[18]).mean())
        assert new_gap<roi(planes[18]).mean()*.10,'Tiles still contrast too strongly with the pavement'
        assert abs(roi(planes[identity]).mean(axis=(0,1))-roi(planes[18]).mean(axis=(0,1))).max()<10,'Tile hue does not fit the surrounding pavement'
        assert roi(planes[identity]).std()>5,'HD grain and joints were flattened away'
        paving.append(dict(id=identity,brightness=float(roi(planes[identity]).mean()),adjacentBrightness=float(roi(planes[18]).mean()),brightnessGap=float(new_gap)))
    lamp=['--leaf-off','--leaf-lamp-fixture','--hdr','--pixel-lighting','--light-override','--sky-zone','655','--sun-dir','.6','.7','.3',
          '--mesh-ids',str(a.mesh_ids.resolve()),'--leaf-cam-dist','6','--leaf-cam-height','1.5','--shadows','--point-shadows','16','--dump','frame.txt']
    lamps=[]
    for identity,heads in [(43531,5),(43537,1)]:
        args=[*lamp,'--leaf-tree',str(a.lamps.resolve()/f'{identity}-local.tree')]
        on,dump=render(f'lamp-{identity}',[*args,'--pt-light','.25'],'frame.txt')
        off,_=render(f'lamp-{identity}-off',[*args,'--pt-light','0'],'frame.txt')
        assert dump.count('# Lounge lamp:')==heads,'Incorrect lampshade/emitter matching'
        delta=(on-off)[220:]
        assert delta.mean()>1,'Lounge lamp does not illuminate the ground'
        assert delta[:,:,0].mean()>delta[:,:,2].mean()+1,'Lamp light is not warm'
        lamps.append(dict(model=identity,heads=heads,groundGain=float(delta.mean())))
    report=dict(result='passed',paving=paving,lamps=lamps,adjacentPavementUnchanged=True,hdArtworkRetained=True)
    (out/'RESULTS.json').write_text(json.dumps(report,indent=2)+'\n');print(json.dumps(report))

if __name__=='__main__':main()
