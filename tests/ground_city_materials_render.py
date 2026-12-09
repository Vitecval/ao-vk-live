"""SharedGround+ road/gravel transitions and paving keep complete AO coverage."""
import argparse,hashlib,json,re,subprocess
from pathlib import Path
import numpy as np
from PIL import Image
def main():
    p=argparse.ArgumentParser();p.add_argument('--demo',type=Path,required=True);p.add_argument('--work',type=Path,required=True)
    a=p.parse_args();exe=a.demo.resolve();work=a.work.resolve();work.mkdir(parents=True,exist_ok=True)
    images=[];rows=[]
    for hd in (0,1):
        folder=work/str(hd);folder.mkdir(exist_ok=True)
        cmd=[str(exe),'--ground-city-seam-fixture','--terrain-blend','2','--hd-ground',str(hd),'--hdr',
             '--pixel-lighting','--sky-zone','710','--terrain-off','--ground-pebbles','0','--ground-rocks','0',
             '--frames','180','--fixed-clock','1000','--size','960','640','--shot','result.bmp']
        with (folder/'run.log').open('w') as f:subprocess.run(cmd,cwd=folder,stdout=f,stderr=subprocess.STDOUT,check=True,timeout=600)
        dump=(folder/'native-frame.txt').read_text();log=(folder/'run.log').read_text(errors='replace')
        assert not re.search(r'VUID-|Validation Error|device lost',log,re.I)
        assert 'hidden-cells 0' in dump and 'original-terrain-consumed=0' in dump
        coverage=re.search(r'terrain coverage: indices (\d+)',dump).group(1)
        tiles=[x for x in dump.splitlines() if x.startswith('# native ground tile ')]
        if hd:
            for identity in ('18','19','180'):
                row=next(x for x in tiles if f'1010006:{identity};' in x)
                assert 'HD-master-available=1' in row and 'final-colour=shared077-HD-master/native-transition' in row,row
            assert 'independent-painting=1' in next(x for x in tiles if '1010006:19;' in x)
        assert 'final-colour=shared077-authored-layout' in next(x for x in tiles if '1010006:20;' in x)
        images.append(np.asarray(Image.open(folder/'result.bmp').convert('RGB')).astype(float))
        rows.append(dict(hd=hd,indices=int(coverage),tiles=tiles));print(f'HD {hd}: complete coverage and material policies passed',flush=True)
    assert rows[0]['indices']==rows[1]['indices']
    difference=float(np.abs(images[0]-images[1]).mean());assert difference>.5,'HD branch not exercised'
    result=dict(result='passed',rendererSha256=hashlib.sha256(exe.with_name('ao-vk.dll').read_bytes()).hexdigest(),
                hdMeanDifference=difference,scenes=rows)
    (work/'RESULTS.json').write_text(json.dumps(result,indent=2)+'\n')
if __name__=='__main__':main()
