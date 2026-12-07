"""Validate the private single-texture cliff preview against the actual retail mesh."""
from pathlib import Path
import argparse,hashlib,json,os,re,struct,subprocess
import numpy as np
from PIL import Image

p=argparse.ArgumentParser(description=__doc__);p.add_argument('--build',type=Path,required=True);p.add_argument('--work',type=Path,required=True);p.add_argument('--mesh-ids',type=Path,required=True)
a=p.parse_args();root=Path(__file__).resolve().parents[1];work=a.work.resolve();build=a.build.resolve();out=work/'render';out.mkdir(exist_ok=True);empty=work/'empty-pack';empty.mkdir(exist_ok=True)
pack=work/'pack';manifest=json.loads((pack/'manifest.json').read_text());cases=[]
for mesh in manifest['meshes']:
    data=(pack/mesh['file']).read_bytes();assert hashlib.sha256(data).hexdigest()==mesh['sha256']
    geo,original,nv,ni,texture=struct.unpack_from('<Q4I',data,8)
    assert texture==202640 and original==mesh['sourceVertices'] and nv<=65000 and ni<=120000 and ni%3==0
    assert mesh['openEdges']==mesh['expectedOpenEdges'] and mesh['pinnedVertices']>0
    assert len(data)==32+nv*60+ni*2
    verts=np.frombuffer(data,offset=32,count=nv*9,dtype='<f4').reshape(-1,9)
    assert np.isfinite(verts).all() and mesh['maxRelief']<.6

other=bytearray((work/'target.tree').read_bytes());struct.pack_into('<I',other,88,202642);(work/'other.tree').write_bytes(other)
base=['--leaf-tree',str(work/'target.tree'),'--leaf-off','--hdr','--pixel-lighting','--light-override','--enhanced-rocks','1','--rock-geometry','1',
      '--mesh-ids',str(a.mesh_ids.resolve()),'--sky-zone','4310','--leaf-cam-dist','22','--leaf-cam-height','27',
      '--sun-dir','.7','-.45','-.3','--frames','80','--fixed-clock','16.666667','--size','960','720',
      '--shadows','--profile-window','--dump','frame.txt','--shot','result.bmp']
def run(name,extra=(),directory=pack):
    folder=out/name;folder.mkdir(exist_ok=True)
    env=dict(os.environ,RANDYVK_CLIFF_PREVIEW_DIR=str(directory),VK_LOADER_LAYERS_DISABLE='~implicit~',
             VK_LAYER_PATH=str(root/'build/deps/vulkan-validation-1.4.321/build-x86/layers'),
             VK_INSTANCE_LAYERS='VK_LAYER_KHRONOS_validation',VK_LAYER_VALIDATE_SYNC='1')
    with (folder/'run.log').open('w') as f:subprocess.run([str(build/'rvk_demo.exe'),*base,*map(str,extra)],cwd=folder,env=env,stdout=f,stderr=subprocess.STDOUT,check=True,timeout=300)
    log=(folder/'run.log').read_text(errors='replace');dump=(folder/'frame.txt').read_text(errors='replace')
    assert not re.search(r'VUID-|Validation Error|SYNC-HAZARD|VK_ERROR|device lost|allocation failed',log,re.I),name
    cases.append(dict(case=name,preview=re.findall(r'^# Cliff preview:.*$',dump,re.M),profiles=[x for x in log.splitlines() if 'window:' in x]))
    img=np.asarray(Image.open(folder/'result.bmp').convert('RGB')).astype(np.int16);print(name,'rendered',flush=True);return img,dump
changed=lambda x,y:int(np.count_nonzero(np.max(np.abs(x-y),axis=-1)>2))
same=lambda x,y:int(np.max(np.abs(x-y)))<=1 # one output-channel quantization step in native HDR
on,dump=run('near');assert '# Cliff preview:' in dump
off,_=run('original',directory=empty);pixels=changed(on,off);assert pixels>5000,pixels
disabled,dump=run('disabled',['--enhanced-rocks','0']);control,_=run('disabled-control',['--enhanced-rocks','0'],empty)
assert same(disabled,control) and '# Cliff preview:' not in dump
other,dump=run('other-texture',['--leaf-tree',work/'other.tree']);control,_=run('other-control',['--leaf-tree',work/'other.tree'],empty)
assert same(other,control) and '# Cliff preview:' not in dump,'Another texture changed'
far,dump=run('far',['--leaf-cam-dist','170']);control,_=run('far-control',['--leaf-cam-dist','170'],empty)
assert same(far,control) and '# Cliff preview:' not in dump,'Distant geometry did not fall back'
_,dump=run('transition',['--leaf-cam-dist','110']);weights=[float(v) for v in re.findall(r'weight ([\d.]+)',dump)]
assert weights and all(0<v<1 for v in weights),'Missing smooth distance transition'
returned,dump=run('live-toggle',['--cliff-toggle-test']);assert same(returned,on),'Off/on failed to restore the preview'
returned_off=np.asarray(Image.open(out/'live-toggle/result.bmp.off.bmp').convert('RGB')).astype(np.int16)
original60,_=run('toggle-off-control',['--frames','60','--enhanced-rocks','0'],empty);assert same(returned_off,original60),'Off retained new geometry'
_,dump=run('angled',['--leaf-cam-yaw','.55']);assert '# Cliff preview:' in dump
# Reject malformed files by retaining the original mesh and material.
bad=work/'bad-pack';bad.mkdir(exist_ok=True);geo=re.search(r'202640 ([0-9a-f]{16})',cases[0]['preview'][0]).group(1)
(bad/f'{geo}.rkc').write_bytes(b'corrupt')
malformed,dump=run('malformed-fallback',directory=bad);assert same(malformed,off) and '# Cliff preview:' not in dump
report=dict(result='passed',rendererSha256=hashlib.sha256((build/'ao-vk.dll').read_bytes()).hexdigest(),packManifestSha256=hashlib.sha256((pack/'manifest.json').read_bytes()).hexdigest(),
            target='1010004:202640',geometryMeshesChecked=len(manifest['meshes']),nearChangedPixels=pixels,otherTextureChangedPixels=0,validationErrors=0,cases=cases)
(work/'RESULTS.json').write_text(json.dumps(report,indent=2)+'\n');print('Single-cliff preview checks passed',flush=True)
