"""Existing additive signs, Horizon lamp air, floor-glare bounds and post camera."""
import argparse,hashlib,json,re,subprocess
from pathlib import Path
import numpy as np
from PIL import Image

def main():
    p=argparse.ArgumentParser();p.add_argument('--demo',type=Path,required=True);p.add_argument('--work',type=Path,required=True)
    p.add_argument('--sign',type=Path,required=True);p.add_argument('--lamp',type=Path,required=True);p.add_argument('--mesh-ids',type=Path,required=True)
    a=p.parse_args();exe=a.demo.resolve();work=a.work.resolve();work.mkdir(parents=True,exist_ok=True);rows=[]
    def run(name,args,dump='frame.txt'):
        folder=work/name;folder.mkdir(exist_ok=True)
        with (folder/'run.log').open('w') as log:
            subprocess.run([str(exe),*args,'--size','960','640','--frames','90','--fixed-clock','1000','--shot','result.bmp','--dump','frame.txt'],cwd=folder,stdout=log,stderr=subprocess.STDOUT,check=True,timeout=600)
        log=(folder/'run.log').read_text(errors='replace');text=(folder/dump).read_text()
        assert not re.search(r'VUID-|Validation Error|device lost',log,re.I),name
        rows.append(dict(case=name,postCamera=re.findall(r'# Post world camera:.*',text)))
        print(name+': rendered',flush=True)
        def target(suffix):return np.asarray(Image.open(folder/(Path(dump).stem+suffix+'.bmp')).convert('RGB')).astype(float)
        return np.asarray(Image.open(folder/'result.bmp').convert('RGB')).astype(float),text,target
    sign=['--grid-sign-source',str(a.sign.resolve()),'--grid-sign-additive','--grid-sign-glow','0','--proc-sky','0']
    glows=[]
    for mode in (0,1):
        restored,_,target=run('sign-200348-'+str(mode),[*sign,'--grid-sign-test','200348','--cyberpunk-style',str(mode)],'grid-sign-frame.txt')
        glow=target('-glow');glows.append(float(glow.mean()))
        control,_,neutral=run('sign-control-'+str(mode),[*sign,'--grid-sign-test','200349','--cyberpunk-style',str(mode)],'grid-sign-frame.txt')
        assert glow.mean()>neutral('-glow').mean()+.05,('Missing authored sign glow',mode,glow.mean())
        assert np.count_nonzero(np.max(restored-control,axis=2)>2)>200,('Sign not visibly restored',mode)
    # Existing holographic artwork in Horizon must not depend on the city-life toggle.
    art=Path(__file__).resolve().parents[1]/'build/ambient-upgrades-preview/source-textures/297746.png'
    horizon=[]
    for life in (0,1):
        image,_,_=run('horizon-sign-life-'+str(life),['--grid-sign-test','297746','--grid-sign-source',str(art),'--world-life',str(life)],'grid-sign-frame.txt')
        horizon.append(image)
    assert np.array_equal(*horizon),'Horizon sign changed with Cyberpunk/city-life treatment'
    base=['--area-haze-test','--hdr','--pixel-lighting','--light-override','--sky-zone','710','--sun-dir','0','.7','1',
          '--area-haze-eye','0','5','0','--area-fog-lamps','8','--area-fog-banks','0','--mist','0','--far-haze','.5']
    air=[];floor=[]
    for enabled in (0,1):
        image,_,_=run('horizon-air-'+str(enabled),[*base,'--area-fog-lamp-glow','0','--area-fog-lamp-volume',str(.55*enabled)])
        air.append(image)
        image,_,_=run('floor-air-'+str(enabled),[*base,'--area-fog-lamp-height','.2','--area-fog-lamp-range','2','--area-fog-lamp-glow',str(enabled)])
        floor.append(image)
    gain=float(np.abs(air[1]-air[0]).mean());assert gain>.02,('Horizon lamp air missing',gain)
    assert np.array_equal(*floor),'Tiny floor sources still produce a view-dependent air veil'
    # The scene's captured camera must survive a subsequent caller changing its view.
    normal,_,_=run('world-camera',['--cyberpunk-city-test','--grid-sign-source',str(art),'--cyberpunk-style','1'],'grid-sign-frame.txt')
    changed,dump,_=run('changed-ui-camera',['--cyberpunk-city-test','--grid-sign-source',str(art),'--cyberpunk-style','1','--grid-sign-stale-view'],'grid-sign-frame.txt')
    camera=re.search(r'# Post world camera: ([\d.-]+) ([\d.-]+) ([\d.-]+);',dump)
    assert camera and np.allclose([float(v) for v in camera.groups()],[0,2.5,-8]),'Post processing retained a UI camera'
    assert np.array_equal(normal,changed),'Changing the next UI camera changes the completed world'
    lamp=['--leaf-tree',str(a.lamp.resolve()),'--leaf-off','--hdr','--pixel-lighting','--light-override','--sky-zone','655',
          '--sun-dir','.6','.7','.3','--mesh-ids',str(a.mesh_ids.resolve()),'--leaf-cam-dist','18','--leaf-cam-height','4',
          '--leaf-lamp-fixture','--pt-light','.25','--point-shadows','4','--shadows','--mist','1','--far-haze','.65']
    lamps=[]
    for enabled in (0,1):
        image,dump,_=run('horizon-four-head-'+str(enabled),[*lamp,'--volume',str(.55*enabled),'--vol-haze','0'])
        assert dump.count('# Street lamp:')==4,'The real ICC lamp fixture failed to match'
        lamps.append(image)
    lampGain=float(np.abs(lamps[1]-lamps[0]).mean());assert lampGain>.02,('Real Horizon downlight beams missing',lampGain)
    report=dict(result='passed',rendererSha256=hashlib.sha256(exe.with_name('ao-vk.dll').read_bytes()).hexdigest(),
                signGlowMean=glows,horizonLampAirGain=gain,realLampBeamGain=lampGain,floorAirExact=True,postCameraExact=True,scenes=rows)
    (work/'RESULTS.json').write_text(json.dumps(report,indent=2)+'\n');print(json.dumps({k:v for k,v in report.items() if k!='scenes'}),flush=True)
if __name__=='__main__':main()
