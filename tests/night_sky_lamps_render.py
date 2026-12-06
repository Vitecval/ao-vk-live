"""Native render checks for natural Soft skies, moon shadows and the ICC lamp."""
from pathlib import Path
import argparse,json,re,subprocess,time
import numpy as np
from PIL import Image

def main():
    root=Path(__file__).resolve().parents[1]
    p=argparse.ArgumentParser();p.add_argument('--build',type=Path,default=root/'build/windows-live')
    p.add_argument('--output',type=Path,default=root/'build/night-sky-preview/checks')
    p.add_argument('--lamp',type=Path,required=True);p.add_argument('--moon-art',type=Path,required=True);p.add_argument('--mesh-ids',type=Path,required=True)
    a=p.parse_args();out=a.output.resolve();out.mkdir(parents=True,exist_ok=True);exe=a.build.resolve()/'rvk_demo.exe'
    records=[]
    sky=['--sky-enhance-fixture','--soft-sky','--water-lake','--water-off','--sky-dome','8FAACA','--sky-zone','655',
         '--stars','1','--meteors','0','--aurora','0','--sky-traffic','0','--pixel-lighting','--light-override','--sky-moon-art',str(a.moon_art.resolve())]
    def run(name,args,sky_scene=True):
        folder=out/name;folder.mkdir(exist_ok=True);start=time.monotonic()
        with (folder/'run.log').open('w') as f:subprocess.run([str(exe),*(sky if sky_scene else []),*args,'--size','1024','640','--fixed-clock','250','--frames','64','--shot','result.bmp','--dump','frame.txt'],cwd=folder,stdout=f,stderr=f,check=True,timeout=180)
        log=(folder/'run.log').read_text();assert not re.search(r'VUID-|VK_ERROR|device lost|allocation failed',log,re.I),name
        dump=(folder/('sky-frame.txt' if sky_scene else 'frame.txt')).read_text()
        records.append(dict(case=name,seconds=round(time.monotonic()-start,3),diagnostics=[x for x in dump.splitlines() if x.startswith(('# Night lighting:','# Street lamp:'))]))
        print(name,'rendered',flush=True);return np.asarray(Image.open(folder/'result.bmp').convert('RGB')).astype(np.int16),dump
    day=['--sun-dir','.6','-.7','.3','--water-pitch','-.18']
    day_clear,_=run('day-clear',[*day,'--sky-clouds','0'])
    day_clouds,_=run('day-clouds',[*day,'--sky-clouds','1'])
    changed=lambda x,y:int(np.count_nonzero(np.max(np.abs(x-y),axis=-1)>2))
    assert changed(day_clear[480:],day_clouds[480:])==0,'Sky clouds changed foreground lighting'
    assert changed(day_clear[:300],day_clouds[:300])>1000,'Daytime clouds missing'
    night=['--sun-dir','.6','.7','.3','--water-night','--water-pitch','-.65','--water-yaw','-1.107']
    night_clear,dump=run('night-moon-clear',[*night,'--sky-clouds','0','--shadows'])
    night_clouds,_=run('night-moon-clouds',[*night,'--sky-clouds','1','--shadows'])
    assert 'fallback disc 1' in dump and 'shadow map moon' in dump,'No matching moon shadow map'
    red=(night_clear[:,:,0]>night_clear[:,:,1]*1.5)&(night_clear[:,:,0]>35)
    assert int(red[:450].sum())>100,'Native textured red moon missing'
    primary,dump=run('night-moon-native',[*night,'--sky-clouds','1','--shadows','--sky-moon-above','--water-yaw','-.785','--water-pitch','-.62'])
    assert 'native above 1' in dump and 'soft disc 1' in dump,'A detected game moon disabled the Soft sky disc'
    red_primary=(primary[:,:,0]>primary[:,:,1]*1.5)&(primary[:,:,0]>35)
    assert int(red_primary[:450].sum())>100,'Detected native moon is not visibly rendered'
    # Faint clouds must not bury the population of visible night stars.
    stars=lambda x:int(np.count_nonzero((x[:220].min(axis=2)>35)&(x[:220].max(axis=2)-x[:220].min(axis=2)<30)))
    assert stars(night_clouds)>stars(night_clear)*.70,'Fair-weather clouds hide the stars'
    ground=[*night,'--water-pitch','.10','--water-yaw','0','--sky-clouds','0']
    shadows,_=run('moon-shadows',[*ground,'--shadows'])
    no_shadows,_=run('moon-no-shadows',ground)
    shadow_pixels=changed(shadows[300:],no_shadows[300:]);assert shadow_pixels>50,'Moon fails to cast visible ground shadows'
    combined_shadow,_=run('moon-combined-ground',[*ground,'--sky-ground-combined','--shadows'])
    combined_no_shadow,_=run('moon-combined-ground-off',[*ground,'--sky-ground-combined'])
    # Below row 490 is dry terrain, clear of the close caster's own faces.
    # Comparing the whole image can pass on self-shadowing alone.
    combined_shadow_pixels=changed(combined_shadow[490:],combined_no_shadow[490:])
    assert combined_shadow_pixels>500,'Moon fails to shadow combined terrain on dry land'
    lamp=['--leaf-tree',str(a.lamp.resolve()),'--leaf-off','--hdr','--pixel-lighting','--light-override','--sky-zone','655',
          '--sun-dir','.6','.7','.3','--mesh-ids',str(a.mesh_ids.resolve()),'--leaf-cam-dist','18','--leaf-cam-height','4','--shadows']
    lit,dump=run('street-lamps-on',[*lamp,'--pt-light','.25','--point-shadows','16'],False)
    unlit,_=run('street-lamps-off',[*lamp,'--pt-light','0'],False)
    assert dump.count('# Street lamp:')==4,'The four emitter plates were not matched exactly'
    lamp_pixels=changed(lit[320:],unlit[320:]);assert lamp_pixels>1000,'Street lights do not illuminate the pavement'
    assert lit[400:].mean()>unlit[400:].mean()+1,'Downward light has no visible ground contribution'
    combined,dump=run('street-lamps-ground',[*lamp,'--leaf-lamp-fixture','--pt-light','.25','--point-shadows','16'],False)
    combined_off,_=run('street-lamps-ground-off',[*lamp,'--leaf-lamp-fixture','--pt-light','0','--point-shadows','16'],False)
    assert 'cube 1 at' in dump,'Lamp regression did not exercise local shadow maps'
    assert combined[400:].mean()>combined_off[400:].mean()+2,'LED pools are lost on combined ground at the live .25 intensity'
    report=dict(result='passed',moonShadowPixels=shadow_pixels,combinedMoonShadowPixels=combined_shadow_pixels,streetLightPixels=lamp_pixels,combinedGroundLightGain=float((combined-combined_off)[400:].mean()),nightStarPixels=[stars(night_clear),stars(night_clouds)],retailClientsChanged=False,cases=records)
    (out/'RESULTS.json').write_text(json.dumps(report,indent=2)+'\n');print(json.dumps({k:v for k,v in report.items() if k!='cases'},indent=2))

if __name__=='__main__':main()
