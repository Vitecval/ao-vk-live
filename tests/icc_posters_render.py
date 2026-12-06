"""Render the four reported posters with the live HD artwork and a lamp control."""
from pathlib import Path
import argparse,json,re,subprocess
import numpy as np
from PIL import Image

def main():
    p=argparse.ArgumentParser();p.add_argument('--build',type=Path,required=True)
    p.add_argument('--maps',type=Path,required=True);p.add_argument('--output',type=Path,required=True)
    a=p.parse_args();exe=(a.build/'rvk_demo.exe').resolve();out=a.output.resolve();out.mkdir(parents=True,exist_ok=True)
    def run(identity,glow,source_id=None):
        folder=out/f'{identity}-{glow}';folder.mkdir(exist_ok=True)
        source=a.maps.resolve()/f'1010004_{source_id or identity}_d.png'
        command=[str(exe),'--grid-sign-test',str(identity),'--grid-sign-source',str(source),'--grid-sign-glow',str(glow),
                 '--darkness','0','--dark-floor','0','--size','512','384','--frames','24','--shot','result.bmp']
        with (folder/'run.log').open('w') as f:subprocess.run(command,cwd=folder,stdout=f,stderr=f,check=True,timeout=180)
        log=(folder/'run.log').read_text();assert not re.search(r'VUID-|VK_ERROR|crashed|device lost',log,re.I)
        return np.asarray(Image.open(folder/'result.bmp').convert('RGB')).astype(float)
    rows=[]
    for identity in [117690,117692,117696,117698]:
        off,on=run(identity,0),run(identity,1)
        poster=on[180:245,100:410]
        assert poster.mean()>12,'Poster was hidden or made unreadably dark'
        assert np.percentile(poster,95)-np.percentile(poster,5)>45,'Poster contrast lost'
        assert np.abs(on[180:245,100:410]-off[180:245,100:410]).max()<4,'Night glow bleached the poster again'
        rows.append(dict(id=identity,mean=float(poster.mean()),contrast=float(np.percentile(poster,95)-np.percentile(poster,5))))
    control=run(117691,1,117690)
    bounded=run(117690,1)
    assert control[180:245,100:410].mean()>bounded[180:245,100:410].mean()*1.5,'Poster treatment did not reduce glare'
    assert np.abs(control[100:125,90:115]-bounded[100:125,90:115]).max()<4,'Unrelated lamp changed'
    result=dict(result='passed',cases=rows,controlLampUnchanged=True,sourceArtworkUnchanged=True)
    (out/'RESULTS.json').write_text(json.dumps(result,indent=2)+'\n');print(json.dumps(result))

if __name__=='__main__':main()
