"""Actual lighting/material changes: reviewed ICC sign, manufacture/mineral
profiles, zero-strength identity, bounded spill and existing shadow budget.
The small native fixture is a diagnostic scene, not a mockup of the game.
"""
import argparse,hashlib,json,re,subprocess
from pathlib import Path
import numpy as np
from PIL import Image

def main():
    p=argparse.ArgumentParser();p.add_argument('--demo',type=Path,required=True);p.add_argument('--work',type=Path,required=True)
    a=p.parse_args();exe=a.demo.resolve();work=a.work.resolve();work.mkdir(parents=True,exist_ok=True)
    art=Path(__file__).resolve().parents[1]/'build/ambient-upgrades-preview/source-textures/297746.png'
    results=[];images={};locals={};scenes={}
    cases=[('horizon',0,1,1,0,5944,False),('zero',1,0,1,0,5944,False),
           ('city-day',1,1,1,0,5944,False),('city-night',1,1,1,0,5944,True),
           ('no-sign',1,1,0,0,202640,True),('many-signs',1,1,24,0,5944,True),
           ('rough-original',0,1,0,2,5944,False),('rough-style',1,1,0,2,5944,False),
           ('mineral-original',0,1,0,2,202640,False),('mineral-style',1,1,0,2,202640,False)]
    for name,mode,power,count,debug,wall,night in cases:
        folder=work/name;folder.mkdir(exist_ok=True)
        cmd=[str(exe),'--cyberpunk-city-test','--grid-sign-source',str(art),'--cyberpunk-style',str(mode),
             '--style-power',str(power),'--cyberpunk-sign-count',str(count),'--cyberpunk-wall-id',str(wall),
             '--pbr-debug',str(debug),'--sun-dir','0',str(.2 if night else -.7),'1',
             '--frames','120','--fixed-clock','1000','--size','1280','720','--profile-window','--shot','result.bmp']
        with (folder/'run.log').open('w') as log:subprocess.run(cmd,cwd=folder,stdout=log,stderr=subprocess.STDOUT,check=True,timeout=600)
        log=(folder/'run.log').read_text(errors='replace');dump=(folder/'grid-sign-frame.txt').read_text()
        assert not re.search(r'VUID-|Validation Error|device lost',log,re.I),name
        images[name]=np.asarray(Image.open(folder/'result.bmp').convert('RGB')).astype(float)
        locals[name]=np.asarray(Image.open(folder/'grid-sign-frame-local.bmp').convert('RGB')).astype(float)
        scenes[name]=np.asarray(Image.open(folder/'grid-sign-frame-scene.bmp').convert('RGB')).astype(float)
        signs=[int(x) for x in re.findall(r'sign emitters (\d+)/12',dump)]
        if mode and power:
            assert signs and max(signs)<=12,name
            if count:assert max(signs)>0,(name,'No actual sign lights')
            else:assert max(signs)==0,name
        if name=='many-signs':assert max(signs)==12,'Sign budget was not exercised'
        panels=[int(x) for x in re.findall(r'city signs: (\d+) drawn',dump)]
        assert not panels,(name,'Unwanted added city signage')
        results.append(dict(case=name,signCount=max(signs,default=0),panelCount=max(panels,default=0),
                            gpu=[s for s in log.splitlines() if 'city window: gpu ms' in s]))
        print(name+': passed',flush=True)
    assert np.array_equal(images['horizon'],images['zero']),'Zero strength changes original rendering'
    # Inspect the direct local-light render target rather than bloom/reflections
    # in the final image, so an emissive face alone cannot satisfy this test.
    pool=locals['city-night'][530:690,420:860].mean()
    no_pool=locals['no-sign'][530:690,420:860].mean()
    assert pool>no_pool+.1,('Sign does not illuminate the ground',pool,no_pool)
    # Compare the material target before tone mapping: the style's display
    # contrast must not be mistaken for a change in the actual roughness.
    floor_old=scenes['rough-original'][550:680,250:1000].mean()
    floor_new=scenes['rough-style'][550:680,250:1000].mean()
    assert abs(floor_new-floor_old)<12,('Generic floor/carpet was polished',floor_old,floor_new)
    mineral_old=scenes['mineral-original'][110:180,700:1000].mean()
    mineral_new=scenes['mineral-style'][110:180,700:1000].mean()
    assert abs(mineral_old-mineral_new)<12,('Natural rock was polished',mineral_old,mineral_new)
    assert np.abs(images['horizon']-images['city-day']).mean()>3,'No visible lighting change'
    result=dict(result='passed',rendererSha256=hashlib.sha256(exe.with_name('ao-vk.dll').read_bytes()).hexdigest(),
                zeroStrengthExact=True,directSignPoolMean=float(pool),withoutSignPoolMean=float(no_pool),
                floorRoughnessImageMean=[float(floor_old),float(floor_new)],mineralImageMean=[float(mineral_old),float(mineral_new)],scenes=results)
    (work/'RESULTS.json').write_text(json.dumps(result,indent=2)+'\n');print(json.dumps(result),flush=True)
if __name__=='__main__':main()
