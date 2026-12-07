"""Validate physical bark relief on actual retail tree shapes, including 13145."""
from pathlib import Path
import argparse,hashlib,json,os,re,struct,subprocess
import numpy as np
from PIL import Image
p=argparse.ArgumentParser(description=__doc__);p.add_argument('--work',type=Path,required=True);p.add_argument('--build',type=Path,required=True);p.add_argument('--mesh-ids',type=Path,required=True)
p.add_argument('--surface-pack',type=Path);p.add_argument('--bark-removed',action='store_true')
a=p.parse_args();root=Path(__file__).resolve().parents[1];work=a.work.resolve();build=a.build.resolve();pack=work/'bark-pack';out=work/'bark-render';out.mkdir(exist_ok=True)
pack=a.surface_pack.resolve() if a.surface_pack else work/'tree-surface-pack'
manifest=json.loads((pack/'manifest.json').read_text());source=root/'build/horizon-083/forest/tree-library-originals'
models=json.loads((root/'build/horizon-083/forest/TREE-LIBRARY-SOURCES.json').read_text())['models'];parts={}
for model in models:
    for part in model['parts']:parts.setdefault((part['source_geometry_hash'],part.get('texture_id')),part)
records=[]
for asset in manifest['assets']:
    assert hashlib.sha256((pack/asset['file']).read_bytes()).hexdigest()==asset['sha256']
    maximum=.12 if asset.get('role')=='moss' else .075
    assert asset['levels'][0]['maxRelief']<=maximum+.00001 and asset['levels'][1]['maxRelief']<=maximum*.35+.00001 and asset['levels'][2]['maxRelief']==0
    if asset.get('role')=='bark' and not a.bark_removed:
        assert asset['levels'][0]['maxPlateHeight']<=.24 and asset['levels'][1]['maxPlateHeight']<=.144
        assert asset['levels'][2]['raisedPlates']==0
        # Each scale is a closed cap, five side walls and a buried underside.
        blob=(pack/asset['file']).read_bytes();at=8
        for level in asset['levels']:
            nv,ni=struct.unpack_from('<II',blob,at);at+=8
            vv=np.frombuffer(blob,dtype=np.dtype([('p','<f4',(3,)),('rest','u1',(24,))]),count=nv,offset=at)['p'];at+=nv*36
            ii=np.frombuffer(blob,dtype='<u2',count=ni,offset=at);at+=ni*2
            count=level.get('raisedPlates',0)
            if count:
                per=level['trianglesPerPlate'];scales=vv[ii[-count*per*3:]].reshape(count,per,3,3)
                for plate_number,scale in enumerate(scales):
                    _,weld=np.unique(scale.reshape(-1,3),axis=0,return_inverse=True);f=weld.reshape(-1,3)
                    edge=np.concatenate((f[:,[0,1]],f[:,[1,2]],f[:,[2,0]]));edge.sort(1)
                    assert np.all(np.unique(edge,axis=0,return_counts=True)[1]==2),f'Open bark scale {asset["file"]} plate {plate_number}: '+str(np.unique(edge,axis=0,return_counts=True)[1].tolist())
def fixture(asset):
    part=parts[(asset['geometry'],asset['texture'])];data=np.load(source/part['file']);v=data['local_vertices'].astype('<f4');ix=data['indices'].astype('<u2');world=data['source_transform'].astype('<f4').copy()
    positions=v[:,:3]@world[:3,:3]+world[3,:3];lo=positions.min(0);hi=positions.max(0);world[3,:3]-=np.array([(lo[0]+hi[0])*.5,lo[1],(lo[2]+hi[2])*.5])
    pixels=np.asarray(Image.open(part['texture']).convert('RGBA'));h,w=pixels.shape[:2]
    kind,identity=map(int,part['texture_id'].split(':'));blob=bytearray(b'RVKT'+struct.pack('<II',3,1))
    blob+=struct.pack('<II',2 if part['cutout'] else 0,128)+world.tobytes()+struct.pack('<IIII',kind,identity,w,h)
    blob+=pixels[:,:,[2,1,0,3]].tobytes()+struct.pack('<I',len(v))+v.tobytes()+struct.pack('<I',len(ix))+ix.tobytes()
    if len(ix)%2:blob+=b'\0\0'
    path=work/(asset['geometry']+'.tree');path.write_bytes(blob);return path
target=next(x for x in manifest['assets'] if x['texture']=='1010004:13145');target_path=fixture(target)
if not a.bark_removed:assert target['levels'][0].get('raisedPlates',0)>=100 and target['levels'][0]['maxPlateHeight']>.1,'Requested bark needs visible raised scales'
env=dict(os.environ,RANDYVK_TREE_BARK_DIR=str(pack),RANDYVK_PIPELINE_CACHE=str(work/'pipelines.cache'),VK_LOADER_LAYERS_DISABLE='~implicit~',
         VK_LAYER_PATH=str(root/'build/deps/vulkan-validation-1.4.321/build-x86/layers'),VK_INSTANCE_LAYERS='VK_LAYER_KHRONOS_validation',VK_LAYER_VALIDATE_SYNC='1')
base=['--world-life-lab','--leaf-tree',str(target_path),'--leaf-density','0','--hdr','--pixel-lighting','--light-override','--mesh-ids',str(a.mesh_ids.resolve()),
      '--sky-zone','655','--leaf-cam-dist','2.5','--leaf-cam-height','2','--leaf-look-height','2.3','--sun-dir','.4','-.6','.6',
      '--frames','120','--fixed-clock','16.666667','--size','960','720','--shadows','--profile-window','--dump','frame.txt','--shot','result.bmp']
def run(name,extra=(),require_preview=True):
    folder=out/name;folder.mkdir(exist_ok=True)
    with (folder/'run.log').open('w') as log:subprocess.run([str(build/'rvk_demo.exe'),*base,*map(str,extra)],cwd=folder,env=env,stdout=log,stderr=subprocess.STDOUT,check=True,timeout=300)
    log=(folder/'run.log').read_text(errors='replace');dump=(folder/'frame.txt').read_text(errors='replace')
    assert not re.search(r'VUID-|Validation Error|SYNC-HAZARD|VK_ERROR|device lost',log,re.I),name
    if require_preview:assert '# tree preview:' in dump,name
    records.append(dict(case=name,diagnostics=re.findall(r'^# tree (?:preview|bark):.*$',dump,re.M)))
    print(name,'rendered',flush=True)
    return np.asarray(Image.open(folder/'result.bmp').convert('RGB')).astype(np.int16),dump
same=lambda x,y:int(np.max(np.abs(x-y)))<=1
on,dump=run('requested-13145');assert ('relief active 0' if a.bark_removed else 'relief active 1') in dump and 'refreshed colours 0' in dump
off,dump=run('bark-off',['--bark-geometry','0']);assert 'relief active 0' in dump
changed=int(np.count_nonzero(np.max(np.abs(on-off),axis=-1)>2));assert (same(on,off) if a.bark_removed else changed>500),changed
returned,_=run('live-toggle',['--bark-toggle-test']);assert same(returned,on),'Bark did not return after a toggle'
offshot=np.asarray(Image.open(out/'live-toggle/result.bmp.off.bmp').convert('RGB')).astype(np.int16)
control,_=run('off-control',['--bark-geometry','0','--frames','60']);assert same(offshot,control),'Bark toggle left stale geometry or shadows'
_,dump=run('medium',['--leaf-cam-dist','55']);assert 'LOD 1' in dump
far,dump=run('far',['--leaf-cam-dist','180']);assert 'LOD 2' in dump
faroff,_=run('far-off',['--leaf-cam-dist','180','--bark-geometry','0']);assert same(far,faroff),'Farthest tree level changed'
for profile in ('palm','plates','furrows'):
    asset=next(x for x in manifest['assets'] if x['profile']==profile and x['levels'][0]['maxRelief']>.002)
    _,dump=run(profile,['--leaf-tree',fixture(asset)]);assert ('relief active 0' if a.bark_removed else 'relief active 1') in dump
attachment=next(p for p in parts.values() if p.get('texture_id')=='1010004:214908')
attachment_path=fixture(dict(geometry=attachment['source_geometry_hash'],texture=attachment['texture_id']))
plain,dump=run('moss-attachment',['--leaf-tree',attachment_path]);assert 'relief active 1' in dump and 'surface moss' in dump
assert 'leaves: shrub' not in dump,'Hanging moss must not create floating leaf sprigs'
plainoff,_=run('moss-attachment-off',['--leaf-tree',attachment_path,'--bark-geometry','0'],False);assert not same(plain,plainoff),'Hanging moss did not receive its soft surface treatment'
mossfar,_=run('moss-far',['--leaf-tree',attachment_path,'--leaf-cam-dist','180'])
mossfaroff,_=run('moss-far-off',['--leaf-tree',attachment_path,'--leaf-cam-dist','180','--bark-geometry','0'],False);assert same(mossfar,mossfaroff),'Far moss should retain its original lightweight surface'
prop=next(p for p in parts.values() if p.get('texture_id')=='1010004:26294')
prop_path=fixture(dict(geometry=prop['source_geometry_hash'],texture=prop['texture_id']))
prop_on,dump=run('metal-attachment',['--leaf-tree',prop_path],False);assert 'relief active 1' not in dump
prop_off,_=run('metal-attachment-off',['--leaf-tree',prop_path,'--bark-geometry','0'],False);assert same(prop_on,prop_off),'Tree surface relief affected metal attachments'
report=dict(result='passed',rendererSha256=hashlib.sha256((build/'ao-vk.dll').read_bytes()).hexdigest(),manifestSha256=hashlib.sha256((pack/'manifest.json').read_bytes()).hexdigest(),
            barkRemoved=a.bark_removed,
            lookupSha256={name:hashlib.sha256((pack/name).read_bytes()).hexdigest() for name in ('bark-ids.bin','moss-ids.bin')},
            trunkShapesChecked=len(manifest['assets']),barkTypes=len(manifest['barkTypes']),mossTypes=len(manifest['mossTypes']),nearChangedPixels=changed,requestedBark='1010004:13145',validationErrors=0,cases=records)
(work/'BARK-RESULTS.json').write_text(json.dumps(report,indent=2)+'\n');print('Bark geometry and rendering checks passed',flush=True)
