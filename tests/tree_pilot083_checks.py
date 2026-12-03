"""Check the 0.8.3 pilot's asset integrity, identity and root footprint.

Read-only checks: no renderer or retail client is modified. NumPy/Pillow needed.
Native render/performance evidence is kept separately from these asset checks.
"""
import argparse
import hashlib
import json
from pathlib import Path
import struct

import numpy as np
from PIL import Image

ROOT=Path(__file__).resolve().parents[1]


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--mesh-index',type=Path,default=Path(r'F:\AO_SInstall\Anarchy Online\randy-vk\mesh-ids.bin'))
    a=p.parse_args();assets=ROOT/'artwork/trees-083';work=ROOT/'build/horizon-083'
    manifest=json.loads((assets/'manifest.json').read_text());checks=[]
    def check(value,message):
        assert value,message
        checks.append(message)
    check(manifest['version']=='0.8.3' and not manifest['automatic_replacement_enabled'],
          'Prototype is explicitly 0.8.3 and cannot silently activate gameplay replacements')
    index=a.mesh_index.read_bytes();version,count,names=struct.unpack_from('<III',index,8)
    check(index[:8]==b'AOMESHID' and version==1 and len(index)==20+count*32+names,'Supported model identification index')
    entries=[struct.unpack_from('<QQIIHHI',index,20+i*32) for i in range(count)]
    matches=[]
    for piece,h in enumerate(manifest['source_geometry_hashes']):
        candidates=[e for e in entries if e[0]==int(h,16)]
        check({(e[2],e[3],e[4],e[5]) for e in candidates}=={(1010001,21025,piece,2),(1010001,32117,piece,2)},
              f'Original piece {piece} matches exactly the two supported oak identities')
        matches.append([dict(type=e[2],id=e[3],piece=e[4]) for e in candidates])
    counts=[];textures={};files={}
    tips=np.asarray(manifest['root_footprint']['tips'])
    check(len(tips)==6 and np.max(np.linalg.norm(tips[:,[0,2]],axis=1))>4,'Six original-scale roots include the long original footprint')
    for lod in manifest['lods']:
        level=lod['level'];triangles=0
        check(len(lod['parts'])==2 and lod['material_groups']==2,f'LOD {level} has two material groups')
        for part in lod['parts']:
            path=assets/part['file']
            with np.load(path) as mesh:
                positions=mesh['positions'];normals=mesh['normals'];uv=mesh['uv'];indices=mesh['indices']
                check(np.isfinite(positions).all() and np.isfinite(normals).all() and np.isfinite(uv).all(),f'LOD {level} finite {part["file"]}')
                check(len(indices)%3==0 and len(positions)<65536 and indices.max()<len(positions),f'LOD {level} valid 16-bit indices {part["file"]}')
                verts=positions[indices.reshape(-1,3)]
                area=np.linalg.norm(np.cross(verts[:,1]-verts[:,0],verts[:,2]-verts[:,0]),axis=1)
                check(np.min(area)>1e-8 and np.allclose(np.linalg.norm(normals,axis=1),1,atol=.002),f'LOD {level} nondegenerate triangles and unit normals {part["file"]}')
                triangles+=len(indices)//3
                image_path=Path(str(mesh['texture']));image=Image.open(image_path).convert('RGBA')
                textures[image_path.name]=dict(size=list(image.size),sha256=hashlib.sha256(image_path.read_bytes()).hexdigest())
                if mesh['cutout']:
                    alpha=np.asarray(image)[:,:,3]
                    check(.1<float(np.mean(alpha>128))<.8,f'LOD {level} leaf atlas contains real transparent gaps')
                    check(uv.min()>=0 and uv.max()<=1,f'LOD {level} foliage UVs stay within their atlas')
                else:
                    roots=positions[positions[:,1]<.6]
                    distances=np.linalg.norm(roots[:,None,[0,2]]-tips[None,:,[0,2]],axis=2).min(axis=0)
                    check(float(distances.max())<.06,f'LOD {level} preserves every original root tip within six centimetres')
            files[part['file']]=hashlib.sha256(path.read_bytes()).hexdigest()
        check(triangles==lod['triangles'] and triangles<=16000,f'LOD {level} stays inside the 16,000 triangle target')
        counts.append(triangles)
        glb=(assets/f'oak-lod{level}.glb').read_bytes();size=struct.unpack_from('<I',glb,12)[0]
        doc=json.loads(glb[20:20+size]);materials=doc['materials']
        check(glb[:4]==b'glTF' and struct.unpack_from('<I',glb,8)[0]==len(glb),f'LOD {level} valid GLB length')
        check(len(materials)==2 and len(doc.get('images',[]))==2 and all('bufferView' in i for i in doc['images']),f'LOD {level} exports embedded bark and leaf images')
        leaves=next(m for m in materials if 'cutout' in m['name'])
        check(leaves.get('alphaMode')=='MASK' and leaves.get('alphaCutoff')==.5 and leaves.get('doubleSided'),f'LOD {level} exports two-sided alpha-tested foliage')
    check(counts[0]>counts[1]>counts[2] and counts[1]<counts[0]*.4 and counts[2]<counts[0]*.15,'Medium and far geometry decrease substantially')
    check(manifest['original_triangles']==803,'Original comparison retains the actual 803-triangle oak')
    for filename in ['oak-comparison.png','oak-detail.png','oak-reverse.png','oak-detail-levels.png','oak-root-comparison.png']:
        image=Image.open(work/'trees'/filename).convert('RGB')
        check(min(image.size)>=1000 and float(np.asarray(image).std())>15,filename+' is a nonblank full-size render')
    report=dict(result='passed',checks=checks,triangles=counts,source_matches=matches,textures=textures,
                mesh_sha256=files,client_modified=False,gameplay_replacement_enabled=False,in_game_verified=False)
    (work/'TREE-ASSET-CHECKS.json').write_text(json.dumps(report,indent=2))
    print(json.dumps(dict(result='passed',checks=len(checks),triangles=counts,client_modified=False),indent=2))


if __name__=='__main__':main()
