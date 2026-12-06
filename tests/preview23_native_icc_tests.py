"""Exercise matte HD paving on the real Shared Ground+ native tile-map path."""
from pathlib import Path
import argparse
import json
import os
import subprocess
import numpy as np
from PIL import Image

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--build',type=Path,required=True);p.add_argument('--output',type=Path,required=True)
    p.add_argument('--maps',type=Path,required=True);p.add_argument('--cache',type=Path,required=True)
    a=p.parse_args();root=Path(__file__).resolve().parents[1];exe=(a.build/'rvk_demo.exe').resolve();out=a.output.resolve();out.mkdir(parents=True,exist_ok=True)
    env=dict(os.environ,RANDYVK_PIPELINE_CACHE=str(a.cache.resolve()));rows=[]
    for style,maps in [('anarchyhd',a.maps.resolve()),('enhanced',root/'material-packs/ao-icc-enhanced-original/maps')]:
        for identity in [21,22]:
            images=[]
            for gloss in [0,1]:
                d=out/f'{style}-{identity}-{gloss}';d.mkdir(exist_ok=True)
                command=[str(exe),'--shared-terrain-test','--terrain-pebbles','--hdr','--terrain-authored','--terrain-personal','--terrain-id',str(identity),'--shared-ground-maps',str(maps),'--terrain-blend','2','--hd-ground','1','--sky-zone','655','--pbr-debug','2','--icc-gloss',str(gloss),'--size','512','384','--frames','8','--shot','result.bmp']
                with (d/'run.log').open('w') as f:subprocess.run(command,cwd=d,env=env,stdout=f,stderr=subprocess.STDOUT,check=True,timeout=120)
                images.append(np.asarray(Image.open(d/'result.bmp')).astype(int))
            delta=abs(images[0]-images[1]);assert delta.max()<=2,(style,identity,'gloss control restored shiny SharedGround+ paving')
            assert np.count_nonzero(images[1][:,:,:3].min(axis=2)>230)>1000,(style,identity,'paving roughness is not matte')
            metal_folder=out/f'{style}-{identity}-metal';metal_folder.mkdir(exist_ok=True)
            metal_command=command.copy();metal_command[metal_command.index('--pbr-debug')+1]='3'
            with (metal_folder/'run.log').open('w') as f:subprocess.run(metal_command,cwd=metal_folder,env=env,stdout=f,stderr=subprocess.STDOUT,check=True,timeout=120)
            metal=np.asarray(Image.open(metal_folder/'result.bmp')).astype(int)
            assert metal[35:345,105:405,:3].max()<3,(style,identity,'paving still classified as metal')
            rows.append(dict(style=style,id=identity,max_pixel_delta=int(delta.max())))
    # The existing gloss response is retained outside SharedGround+.
    controls=[]
    for gloss in [0,1]:
        folder=out/f'shared-ground-control-{gloss}';folder.mkdir(exist_ok=True)
        control=command.copy();control[control.index('--terrain-blend')+1]='1';control[control.index('--icc-gloss')+1]=str(gloss)
        with (folder/'run.log').open('w') as f:subprocess.run(control,cwd=folder,env=env,stdout=f,stderr=subprocess.STDOUT,check=True,timeout=120)
        controls.append(np.asarray(Image.open(folder/'result.bmp')).astype(int))
    assert abs(controls[0]-controls[1]).max()>20,'Matte paving leaked into the other terrain mode'
    result=dict(result='passed',scope='Synthetic Shared Ground+ native tile map/PBR debug fixtures; not captured gameplay',cases=rows)
    (out/'RESULTS.json').write_text(json.dumps(result,indent=2)+'\n');print(result)

if __name__=='__main__':main()
