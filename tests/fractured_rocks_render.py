"""Validate the local broad rock preview using the captured retail wall and opaque blend state."""
from pathlib import Path
import argparse, hashlib, json, os, re, struct, subprocess
import numpy as np
from PIL import Image

p=argparse.ArgumentParser(description=__doc__)
p.add_argument('--build',type=Path,required=True);p.add_argument('--work',type=Path,required=True);p.add_argument('--mesh-ids',type=Path,required=True)
p.add_argument('--near-reference',type=Path)
p.add_argument('--retail',type=Path)
a=p.parse_args();root=Path(__file__).resolve().parents[1];work=a.work.resolve();build=a.build.resolve();pack=work/'pack';out=work/'render';out.mkdir(exist_ok=True)
cases=[]
manifest={f.name:hashlib.sha256(f.read_bytes()).hexdigest() for f in pack.iterdir() if f.is_file() and f.name!='manifest.json'}
(pack/'manifest.json').write_text(json.dumps(manifest,indent=2)+'\n')
base=['--world-life-lab','--leaf-tree',str(work/'target.tree'),'--leaf-off','--hdr','--pixel-lighting','--light-override','--enhanced-rocks','1',
      '--cliff-opaque-blend','--mesh-ids',str(a.mesh_ids.resolve()),'--sky-zone','4310','--leaf-cam-dist','22','--leaf-cam-height','27',
      '--sun-dir','.3','-.5','.8','--frames','120','--fixed-clock','16.666667','--size','960','720','--shadows','--profile-window','--dump','frame.txt','--shot','result.bmp']
env=dict(os.environ,RANDYVK_CLIFF_PREVIEW_DIR=str(pack),RANDYVK_PIPELINE_CACHE=str(work/'pipelines.cache'),VK_LOADER_LAYERS_DISABLE='~implicit~',
         VK_LAYER_PATH=str(root/'build/deps/vulkan-validation-1.4.321/build-x86/layers'),VK_INSTANCE_LAYERS='VK_LAYER_KHRONOS_validation',VK_LAYER_VALIDATE_SYNC='1')
def run(name,extra=(),gallery=False,geometry=True):
    folder=out/name;folder.mkdir(exist_ok=True)
    args=['--visual-case','24','--world-life-lab','--mesh-ids',str(a.mesh_ids.resolve()),'--frames','150','--fixed-clock','16.666667','--size','1280','720','--shot','result.bmp'] if gallery else [*base,*(['--rock-geometry','1'] if geometry else [])]
    with (folder/'run.log').open('w') as f:subprocess.run([str(build/'rvk_demo.exe'),*args,*map(str,extra)],cwd=folder,env=env,stdout=f,stderr=subprocess.STDOUT,check=True,timeout=300)
    log=(folder/'run.log').read_text(errors='replace');dump=(folder/('cliff-frame.txt' if gallery else 'frame.txt')).read_text(errors='replace')
    assert not re.search(r'VUID-|Validation Error|SYNC-HAZARD|VK_ERROR|device lost|allocation failed',log,re.I),name
    records=re.findall(r'^# Fractured rock:.*$',dump,re.M)
    surfaces=re.findall(r'^# Continuous rock surface: original components (\d+); rendered components (\d+); detached additions 0$',dump,re.M)
    assert len(surfaces)==len(records) and all(int(before)==int(after)>0 for before,after in surfaces),name
    for blocks,triangles,used,limit in re.findall(r'blocks (\d+); triangles (\d+);.*cache (\d+) / (\d+) bytes',dump):
        assert 0<int(blocks)<=128 and int(triangles)<=6000 and int(used)<=int(limit)==67108864,name
    cases.append(dict(case=name,diagnostics=records,profiles=[x for x in log.splitlines() if 'window:' in x]))
    print(name,'rendered',flush=True)
    return np.asarray(Image.open(folder/'result.bmp').convert('RGB')).astype(np.int16),dump
def fixture(name,kind,number):
    data=bytearray((work/'target.tree').read_bytes());struct.pack_into('<II',data,84,kind,number)
    path=work/(name+'.tree');path.write_bytes(data);return path
same=lambda x,y:int(np.max(np.abs(x-y)))<=1
changed=lambda x,y:int(np.count_nonzero(np.max(np.abs(x-y),axis=-1)>2))
on,dump=run('captured-wall');assert 'Fractured rock: 1010004:202640;' in dump and 'alpha-blended opaque 1' in dump
near_triangles=re.findall(r'^# Fractured rock:.*?triangles (\d+);',dump,re.M)
if a.near_reference:assert same(on,np.asarray(Image.open(a.near_reference).convert('RGB')).astype(np.int16)),'Approved close-up rocks changed'
off,_=run('disabled',['--enhanced-rocks','0']);pixels=changed(on,off);assert pixels>10000,pixels
default,defaultdump=run('default-on',geometry=False);assert '# Fractured rock:' in defaultdump and same(default,on)
geometryoff,offdump=run('geometry-off',['--rock-geometry','0']);assert '# Fractured rock:' not in offdump
for number in [6262,5955,9863,202642,205836,214375,205675,205838]:
    _,dump=run('material-'+str(number),['--leaf-tree',fixture('material-'+str(number),1010004,number)])
    assert f'Fractured rock: 1010004:{number};' in dump,number
_,dump=run('world-alias',['--leaf-tree',fixture('world-alias',1010016,202640)]);assert 'Fractured rock: 1010016:202640;' in dump
for name,kind,number in [('unknown',1010004,9999999),('character',1010011,202640)]:
    _,dump=run(name,['--leaf-tree',fixture(name,kind,number)]);assert '# Fractured rock:' not in dump,name
far,dump=run('far',['--leaf-cam-dist','300']);assert '# Fractured rock:' in dump and 'level shared detail' in dump
assert re.findall(r'^# Fractured rock:.*?triangles (\d+);',dump,re.M)==near_triangles,'Distant rocks lost the approved shape'
assert all(int(n)<=6000 for n in re.findall(r'^# Fractured rock:.*?triangles (\d+);',dump,re.M))
_,dump=run('transition',['--leaf-cam-dist','80']);weights=[float(v) for v in re.findall(r'weight ([\d.]+)',dump)]
assert weights==[1.0] and 'level shared detail' in dump,'Rocks must remain solid through the former transition distance'
far_returned,_=run('far-toggle',['--leaf-cam-dist','300','--cliff-toggle-test']);assert same(far_returned,far),'Far LOD failed to return after a toggle'
far_off=np.asarray(Image.open(out/'far-toggle/result.bmp.off.bmp').convert('RGB')).astype(np.int16)
far_control,_=run('far-off-control',['--leaf-cam-dist','300','--frames','60','--rock-geometry','0']);assert same(far_off,far_control),'Far LOD retained geometry or shadows while disabled'
_,dump=run('travel-to-distant',['--leaf-cam-travel','200']);assert 'level shared detail' in dump and 'weight 1.0000' in dump
returned,_=run('live-toggle',['--cliff-toggle-test']);assert same(returned,on),'Off/on failed to restore the preview'
returned_off=np.asarray(Image.open(out/'live-toggle/result.bmp.off.bmp').convert('RGB')).astype(np.int16)
original60,_=run('toggle-off-control',['--frames','60','--rock-geometry','0']);assert same(returned_off,original60),'Off retained geometry or stale shadows'
_,dump=run('angled',['--leaf-cam-yaw','.55']);assert '# Fractured rock:' in dump
_,dump=run('formations',gallery=True);assert len(re.findall(r'^# Fractured rock:',dump,re.M))>=8
if a.retail:
    for identity,distance,height in [(40784,15,4),(40785,20,4),(40787,20,5)]:
        fixture_args=['--leaf-tree',a.retail.resolve()/str(identity)/'typed.tree','--leaf-cam-dist',distance,'--leaf-cam-height',height]
        image_on,dump=run('retail-'+str(identity),fixture_args);assert '# Continuous rock surface:' in dump
        if identity in (40784,40787):assert 'Fractured rock: 1010004:40846;' in dump,'Desert rock body was not enhanced'
        image_off,_=run('retail-'+str(identity)+'-off',fixture_args+['--rock-geometry','0']);assert changed(image_on,image_off)>1000
report=dict(result='passed',rendererSha256=hashlib.sha256((build/'ao-vk.dll').read_bytes()).hexdigest(),packManifestSha256=hashlib.sha256((pack/'manifest.json').read_bytes()).hexdigest(),
            continuousSurfacesChecked=True,retailBouldersChecked=3 if a.retail else 0,
            scope='identified natural rocks and cliffs',capturedTexture='1010004:202640',opaqueBlendChecked=True,nearChangedPixels=pixels,validationErrors=0,cases=cases)
(work/'RESULTS.json').write_text(json.dumps(report,indent=2)+'\n');print('Fractured rock rendering checks passed',flush=True)
