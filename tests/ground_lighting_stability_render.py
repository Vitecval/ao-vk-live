"""Chunk-local AO lightmap coordinates and native city-fill visibility stability."""
import argparse,hashlib,json,re,subprocess
from pathlib import Path
import numpy as np
from PIL import Image

def main():
    p=argparse.ArgumentParser();p.add_argument('--demo',type=Path,required=True);p.add_argument('--work',type=Path,required=True)
    a=p.parse_args();exe=a.demo.resolve();work=a.work.resolve();work.mkdir(parents=True,exist_ok=True);rows=[]
    def run(name,args,stem):
        folder=work/name;folder.mkdir(exist_ok=True)
        with (folder/'run.log').open('w') as log:
            subprocess.run([str(exe),*args,'--frames','90','--fixed-clock','1000','--size','960','640','--shot','result.bmp'],cwd=folder,stdout=log,stderr=subprocess.STDOUT,check=True,timeout=600)
        log=(folder/'run.log').read_text(errors='replace');dump=(folder/(stem+'.txt')).read_text()
        assert not re.search(r'VUID-|Validation Error|device lost',log,re.I),name
        image=np.asarray(Image.open(folder/(stem+'-scene.bmp')).convert('RGB')).astype(float)
        rows.append(dict(case=name,cityLights=re.findall(r'# City area lights:.*',dump)))
        print(name+': rendered',flush=True);return image,dump
    atlas=[]
    for layout in (1,2):
        image,dump=run('atlas-'+str(layout),['--native-ground-test','--ground-detail-fixture','--grass-combined',
            '--ground-atlas-probe',str(layout),'--terrain-blend','2','--hdr','--pixel-lighting','--pbr-debug','17',
            '--sky-zone','710','--ground-rocks','0','--ground-pebbles','0'],'native-frame')
        assert 'original-terrain-consumed=0' in dump,'AO coverage was replaced'
        atlas.append(image)
    # Both atlases contain precisely the same world-space lighting, sampled at
    # the same physical texel density; only the bound image size/UV origin varies.
    delta=float(np.abs(atlas[0]-atlas[1])[330:620,230:730].mean())
    assert delta<.1,('Local atlas UVs change the ground light',delta)
    art=Path(__file__).resolve().parents[1]/'build/ambient-upgrades-preview/source-textures/297746.png'
    city=['--cyberpunk-city-test','--grid-sign-source',str(art),'--cyberpunk-sign-count','0','--sun-dir','0','.7','1']
    images={}
    for ordinary,scenario in [(False,0),(False,1),(False,2),(False,3),(True,1),(True,2)]:
        name=('ordinary-' if ordinary else 'native-')+str(scenario)
        image,dump=run(name,[*city,'--city-fill-scenario',str(scenario),*(['--city-fill-ordinary'] if ordinary else [])],'grid-sign-frame')
        images[name]=image
        if not ordinary and scenario==1:assert '1 restored' in dump,'Culled native city fill was not restored'
        if ordinary:assert '0 remembered' in dump,'Unreviewed game lights were retained'
        if scenario==3:assert '0 remembered' in dump,'A previous playfield fill leaked across zoning'
    assert np.array_equal(images['native-0'],images['native-1']),'Visibility of an already-seen city fill changes ground lighting'
    gain=float((images['native-0']-images['native-2'])[450:620,250:700].mean())
    assert gain>.05,('The native area light had no measurable contribution',gain)
    assert np.array_equal(images['ordinary-1'],images['ordinary-2']),'Ordinary switched-off light was restored'
    assert np.array_equal(images['native-3'],images['native-2']),'Zone reset retained the old fill'
    report=dict(result='passed',rendererSha256=hashlib.sha256(exe.with_name('ao-vk.dll').read_bytes()).hexdigest(),
                localAtlasMeanError=delta,nativeFillContribution=gain,culledFillExact=True,ordinaryOffExact=True,zoneResetExact=True,scenes=rows)
    (work/'RESULTS.json').write_text(json.dumps(report,indent=2)+'\n');print(json.dumps({k:v for k,v in report.items() if k!='scenes'}),flush=True)
if __name__=='__main__':main()
