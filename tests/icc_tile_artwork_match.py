"""Verify the same Enhanced Original tile set renders identically in both modes."""
from pathlib import Path
import argparse,hashlib,json,re,subprocess
import numpy as np
from PIL import Image

def main():
    p=argparse.ArgumentParser();p.add_argument('--build',type=Path,required=True)
    p.add_argument('--maps',type=Path,required=True);p.add_argument('--references',type=Path,required=True)
    p.add_argument('--output',type=Path,required=True);a=p.parse_args()
    exe=(a.build/'rvk_demo.exe').resolve();out=a.output.resolve();out.mkdir(parents=True,exist_ok=True)
    files={}
    for identity in [21,22]:
        for suffix in ['d','n','orm']:
            source=a.maps.resolve()/f'1010006_{identity}_{suffix}.png'
            assert source.is_file(),source
            files[source.name]=hashlib.sha256(source.read_bytes()).hexdigest()
    rows=[]
    for identity in [21,22]:
        for refined in [0,1]:
            images=[]
            for mode in [0,1]:
                folder=out/f'{identity}-tiles{refined}-mode{mode}';folder.mkdir(exist_ok=True)
                args=[str(exe),'--shared-terrain-test','--terrain-pebbles','--hdr','--terrain-authored','--terrain-personal',
                      '--terrain-id',str(identity),'--terrain-source',str(a.references.resolve()/f'ground-{identity}.png'),
                      '--shared-ground-maps',str(a.maps.resolve()),'--terrain-blend','2','--hd-ground','1','--sky-zone','655',
                      '--icc-artwork',str(mode),'--improved-tiles',str(refined),'--darkness','0','--dark-floor','0',
                      '--size','512','384','--frames','64','--shot','result.bmp']
                with (folder/'run.log').open('w') as f:subprocess.run(args,cwd=folder,stdout=f,stderr=f,check=True,timeout=180)
                log=(folder/'run.log').read_text();assert not re.search(r'VUID-|VK_ERROR|crashed|device lost',log,re.I)
                images.append(np.asarray(Image.open(folder/'result.bmp').convert('RGB')).astype(int))
            difference=int(abs(images[0]-images[1]).max())
            assert difference==0,(identity,refined,'artwork modes do not match',difference)
            assert images[0][35:345,105:405].std()>5,'Tile detail missing'
            rows.append(dict(id=identity,refinedSetting=refined,maxPixelDifference=difference))
    report=dict(result='passed',sourcePack='ao-icc-enhanced-original',terrainMode='SharedGround+',sourceFiles=files,comparisons=rows)
    (out/'RESULTS.json').write_text(json.dumps(report,indent=2)+'\n');print(json.dumps(report))

if __name__=='__main__':main()
