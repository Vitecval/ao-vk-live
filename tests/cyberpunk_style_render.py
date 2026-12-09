"""Native Cyberpunk look, off/zero identity, regional palette and GPU timings."""
import argparse, hashlib, json, os, re, subprocess
from pathlib import Path
import numpy as np
from PIL import Image

def main():
    p=argparse.ArgumentParser();p.add_argument('--demo',type=Path,required=True);p.add_argument('--work',type=Path,required=True)
    a=p.parse_args();exe=a.demo.resolve();work=a.work.resolve();work.mkdir(parents=True,exist_ok=True)
    cases=[('horizon',705,0,1,-.7),('zero-strength',705,1,0,-.7),('city-day',705,1,1,-.7),
           ('city-night',705,1,1,.2),('penumbra',4320,1,1,.2),('inferno',4605,1,1,.2)]
    rows=[];images={}
    for name,zone,style,power,sun in cases:
        folder=work/name;folder.mkdir(exist_ok=True)
        args=[str(exe),'--area-haze-test','--hdr','--soft-sky','--sky-zone',str(zone),'--sun-dir','0',str(sun),'1',
              '--cyberpunk-style',str(style),'--style-power',str(power),'--frames','120','--fixed-clock','100',
              '--size','1280','720','--profile-window','--shot','result.bmp','--dump','frame.txt']
        with (folder/'run.log').open('w') as log:subprocess.run(args,cwd=folder,stdout=log,stderr=subprocess.STDOUT,check=True,timeout=600)
        log=(folder/'run.log').read_text(errors='replace');dump=(folder/'frame.txt').read_text()
        assert not re.search(r'VUID-|Validation Error|device lost',log,re.I),name
        if style and power:assert '# Cyberpunk style:' in dump,name
        else:assert '# Cyberpunk style:' not in dump,name
        if zone in (4320,4605):assert 'strength 0.28' in dump,name
        images[name]=np.asarray(Image.open(folder/'result.bmp').convert('RGB')).astype(float)
        rows.append(dict(case=name,diagnostics=[s for s in dump.splitlines() if s.startswith('# Cyberpunk')],
                         gpu=[s for s in log.splitlines() if 'haze window: gpu ms' in s]))
        print(name+': passed',flush=True)
    assert np.array_equal(images['horizon'],images['zero-strength']),'Zero strength changes the original look'
    delta=float(np.abs(images['horizon']-images['city-day']).mean());assert delta>.2,'Style makes no visible difference'
    # These panels intentionally use two flat checker colours: judge visible
    # contrast and clipping, not an arbitrary count of distinct RGB values.
    for name in ['city-day','city-night']:
        pixels=images[name][100:650,80:1200]
        luma=pixels@np.array([.3,.59,.11])
        assert np.quantile(luma,.95)-np.quantile(luma,.05)>10,name
        assert float((pixels.max(2)<4).mean())<.01,name
    result=dict(result='passed',rendererSha256=hashlib.sha256(exe.with_name('ao-vk.dll').read_bytes()).hexdigest(),
                cityMeanDifference=delta,zeroStrengthExact=True,scenes=rows)
    (work/'RESULTS.json').write_text(json.dumps(result,indent=2)+'\n');print(json.dumps(result),flush=True)
if __name__=='__main__':main()
