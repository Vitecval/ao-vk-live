"""Native image comparisons for typed fixtures, restrained light and physical habitats."""
from pathlib import Path
import argparse,hashlib,json,os,re,subprocess,time
import numpy as np
from PIL import Image

def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--build',type=Path,required=True);p.add_argument('--work',type=Path,required=True);p.add_argument('--mesh-ids',type=Path,required=True)
    a=p.parse_args();build=a.build.resolve();work=a.work.resolve();out=work/'render';out.mkdir(exist_ok=True);records=[]
    def run(name,args,common=None):
        folder=out/name;folder.mkdir(exist_ok=True);start=time.monotonic()
        cmd=[str(build/'rvk_demo.exe'),*(common or []),'--world-life-lab','--size','960','640','--frames','64','--fixed-clock','100','--dump','frame.txt','--shot','result.bmp',*map(str,args)]
        with (folder/'run.log').open('w') as f:subprocess.run(cmd,cwd=folder,stdout=f,stderr=subprocess.STDOUT,check=True,timeout=300)
        log=(folder/'run.log').read_text();assert not re.search(r'VK_ERROR|VUID-|device lost|allocation failed',log,re.I),name
        dumps=[x for x in folder.glob('*.txt') if x.name!='run.log'];dump='\n'.join(x.read_text(errors='replace') for x in dumps)
        img=np.asarray(Image.open(folder/'result.bmp').convert('RGB')).astype(np.int16)
        records.append(dict(case=name,seconds=round(time.monotonic()-start,3),diagnostics=[x for x in dump.splitlines() if x.startswith(('# World fixture:','# World activity:'))]));print(name,'rendered',flush=True)
        return img,dump
    def changed(a,b):return int(np.count_nonzero(np.max(np.abs(a-b),axis=-1)>1))
    common=['--sway','1','--leaf-off','--leaf-lamp-fixture','--hdr','--pixel-lighting','--light-override','--sky-zone','655','--sun-dir','.6','.7','.3','--pt-light','.25','--mesh-ids',str(a.mesh_ids.resolve()),'--leaf-cam-dist','16','--leaf-cam-height','3']
    lamps=[]
    for identity in [6460,38477,41214,42602]:
        fixture=work/'fixtures'/f'{identity}.tree'
        placement=['--leaf-lift','8'] if identity==41214 else []
        on,dump=run(f'lamp-{identity}-on',['--leaf-tree',fixture,*placement,'--world-life',1],common)
        off,_=run(f'lamp-{identity}-off',['--leaf-tree',fixture,*placement,'--world-life',0],common)
        assert '# World fixture: street lamp' in dump,identity
        pixels=changed(on[350:],off[350:]);gain=float((on-off)[350:].mean())
        assert pixels>100 and gain>.002,(identity,pixels,gain)
        lamps.append(dict(model=identity,changedGroundPixels=pixels,groundGain=gain))
    day=['--leaf-tree',work/'fixtures/6460.tree','--sun-dir','.6','-.7','.3']
    on,_=run('lamp-day-on',[*day,'--world-life',1],common);off,_=run('lamp-day-off',[*day,'--world-life',0],common)
    assert changed(on,off)==0,'City lamps must not illuminate the street in daylight'
    entry=['--leaf-tree',work/'fixtures/41464.tree','--leaf-cam-dist','8']
    on,dump=run('entrance-on',[*entry,'--world-life',1],common);off,_=run('entrance-off',[*entry,'--world-life',0],common)
    assert '# World fixture: faint entrance' in dump
    entrance=float((on-off)[350:].mean());assert 0<entrance<.8,entrance
    for identity in [37171,29589]:
        args=['--leaf-tree',work/'fixtures'/f'{identity}.tree','--leaf-cam-dist','4','--leaf-cam-height','1','--leaf-lift','3' if identity==37171 else '0','--sun-dir','.6','-.7','.3']
        on,_=run(f'cloth-{identity}-on',[*args,'--world-life',1],common);off,_=run(f'cloth-{identity}-off',[*args,'--world-life',0],common)
        count=changed(on,off);assert 5<count<80000,(identity,count)
    rain=['--leaf-tree',work/'fixtures/36770.tree','--leaf-lift','5','--leaf-cam-dist','13','--leaf-cam-height','4','--rain','1','--wet','.8']
    _,dump=run('wet-roof',[*rain,'--world-life',1],common)
    assert re.search(r'wet outlets [1-9]',dump),'No drips below a wet identified roof'
    _,dry=run('dry-roof',['--leaf-tree',work/'fixtures/36770.tree','--leaf-lift','5','--world-life',1],common)
    assert not re.search(r'wet outlets [1-9]',dry),'A dry roof emitted rain drips'
    _,damaged=run('damaged-switch',['--leaf-tree',work/'fixtures/210995.tree','--leaf-cam-dist','3','--leaf-cam-height','.6','--world-life',1],common)
    assert re.search(r'damaged equipment [1-9]',damaged),'Broken switch was not identified'
    sky=['--sky-enhance-fixture','--soft-sky','--water-lake','--water-off','--sky-dome','8FAACA','--sky-zone','655','--stars','0','--meteors','0','--aurora','0','--sun-dir','.6','-.7','.3']
    # The water fixture defines yaw relative to +Z (adds pi/2).
    birds=['--water-yaw','-2.043','--water-pitch','-.18','--fixed-clock','1484.375']
    on,_=run('birds-on',[*birds,'--world-life',1],sky);off,_=run('birds-off',[*birds,'--world-life',0],sky)
    bird_pixels=changed(on[:400],off[:400]);assert bird_pixels>4,bird_pixels
    assert changed(on[500:],off[500:])==0,'Birds changed opaque foreground'
    launch=['--sky-traffic','1','--water-yaw','-1.036','--water-pitch','-.30','--fixed-clock','7484.375']
    on,_=run('launch-on',[*launch,'--world-life',1],sky);off,_=run('launch-off',[*launch,'--world-life',0],sky)
    launch_pixels=changed(on[:400],off[:400]);assert launch_pixels>4,launch_pixels
    assert changed(on[500:],off[500:])==0,'Distant launch changed opaque foreground'
    _,wet=run('shoreline',['--world-shore-test','1','--world-life','1','--fixed-clock','500'])
    assert re.search(r'shoreline habitats [1-9]',wet),'No bank wildlife on verified shallow water'
    _,dry=run('shoreline-dry',['--world-shore-test','3','--world-life','1'])
    assert not re.search(r'shoreline habitats [1-9]',dry),'Aquatic wildlife appeared on dry terrain'
    report=dict(result='passed',rendererSha256=hashlib.sha256((build/'ao-vk.dll').read_bytes()).hexdigest(),lamps=lamps,entranceGroundGain=entrance,birdPixels=bird_pixels,launchPixels=launch_pixels,cases=records,retailClientsChanged=False)
    (work/'RESULTS.json').write_text(json.dumps(report,indent=2)+'\n');print('World activity render checks passed',flush=True)

if __name__=='__main__':main()
