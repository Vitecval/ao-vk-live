"""Render Ultra grass off/on and exercise movement and live range changes."""
from pathlib import Path
import argparse, hashlib, json, os, re, struct, subprocess, zlib

def read_image(path):
    data=path.read_bytes();offset=struct.unpack_from('<I',data,10)[0]
    w,h=struct.unpack_from('<ii',data,18);bits=struct.unpack_from('<H',data,28)[0]
    assert data[:2]==b'BM' and bits in (24,32)
    stride=((w*bits+31)//32)*4;rows=[]
    for y in range(abs(h)):
        start=offset+(abs(h)-y-1 if h>0 else y)*stride
        row=bytearray()
        for x in range(w):
            at=start+x*(bits//8);row.extend(data[at:at+3][::-1])
        rows.append(bytes(row))
    def chunk(kind,body):return struct.pack('>I',len(body))+kind+body+struct.pack('>I',zlib.crc32(kind+body))
    png=b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',struct.pack('>IIBBBBB',w,abs(h),8,2,0,0,0))
    png+=chunk(b'IDAT',zlib.compress(b''.join(b'\0'+row for row in rows)))+chunk(b'IEND',b'')
    path.with_suffix('.png').write_bytes(png)
    return b''.join(rows)

p=argparse.ArgumentParser();p.add_argument('--build',type=Path,required=True);p.add_argument('--output',type=Path,required=True)
a=p.parse_args();root=Path(__file__).resolve().parents[1];out=a.output.resolve();out.mkdir(parents=True,exist_ok=True)
exe=(a.build/'rvk_demo.exe').resolve();rows=[];images={}
for name,options,frames in [('near',[],1800),('distant',['--grass-far'],1800),('moving',['--grass-far','--grass-far-cycle'],1500)]:
    folder=out/name;folder.mkdir(exist_ok=True)
    env=dict(os.environ,AOVK_TEST_GRASS_DENSITY='12',RANDYVK_PIPELINE_CACHE=str(out/'pipelines.cache'),
             VK_LOADER_LAYERS_DISABLE='~implicit~',VK_LAYER_PATH=str(root/'build/deps/vulkan-validation-1.4.321/build-x86/layers'),
             VK_INSTANCE_LAYERS='VK_LAYER_KHRONOS_validation',VK_LAYER_VALIDATE_SYNC='1')
    command=[str(exe),'--grass-bench','--grass-far-scene','--grass-field-dist','80','--grass-shadow','0',
             '--size','960','540','--frames',str(frames),'--fixed-clock','16.666667','--profile-window','--shot','result.bmp',*options]
    if name!='moving':command+=['--grass-bench-still','--grass-bench-rise','7','--grass-bench-pitch','.15']
    with (folder/'run.log').open('w') as f:subprocess.run(command,cwd=folder,env=env,stdout=f,stderr=subprocess.STDOUT,check=True,timeout=900)
    log=(folder/'run.log').read_text(errors='replace')
    assert not re.search(r'VUID-|Validation Error|SYNC-HAZARD|device lost|allocation failed',log,re.I),(name,'Vulkan failure')
    dump=(folder/'grass-frame.txt').read_text(errors='replace')
    match=re.search(r'Grass distance: near ([\d.]+) far ([\d.]+) full tiles (\d+) sparse tiles (\d+) stored blades (\d+) far draws (\d+)',dump)
    assert match,(name,'Missing grass pass')
    near,far,full,sparse,stored,draws=map(float,match.groups())
    assert full>0 and stored>0
    if name!='near':assert far==160 and sparse>0 and draws>0,(name,match.groups())
    else:assert far==80 and sparse==0
    im=read_image(folder/'result.bmp');assert max(im)-min(im)>30
    images[name]=im
    row=dict(case=name,frames=frames,near=near,far=far,fullTiles=int(full),sparseTiles=int(sparse),storedBlades=int(stored),farDraws=int(draws))
    rows.append(row);print(json.dumps(row),flush=True)
before,after=images['near'],images['distant'];assert len(before)==len(after)
changed=sum(any(abs(before[i+c]-after[i+c])>2 for c in range(3)) for i in range(0,len(before),3))
assert changed>500,'Distant grass produced no visible coverage change'
result=dict(result='passed',rendererSha256=hashlib.sha256((a.build/'ao-vk.dll').read_bytes()).hexdigest(),
            changedPixels=changed,cases=rows,validationErrors=0)
(out/'RESULT.json').write_text(json.dumps(result,indent=2));print(json.dumps(result),flush=True)
