"""Build the local 0.8.3 oak pilot and native renderer fixtures.

Retail geometry and textures are read only and stay under build/. Newly authored
meshes and their texture sources stay in artwork/trees-083. No client is changed.
Requires numpy and Pillow; rendering is done by Blender and rvk_demo separately.
"""
import argparse
import hashlib
import io
import json
import math
from functools import lru_cache
from pathlib import Path
import struct

import numpy as np
from PIL import Image
from rdb_records import read_record_at

ROOT = Path(__file__).resolve().parents[1]

@lru_cache(maxsize=4)
def metadata_json(path):
    return json.loads(Path(path).read_text(encoding='utf-8-sig'))


def fields(blob, key, typ):
    """Locate a named archive field with a validated, self-contained payload."""
    prefix = bytes([key]) + struct.pack('<I', typ)
    start = 0
    while True:
        off = blob.find(prefix, start)
        if off < 0:
            return
        start = off + 1
        if off + 13 > len(blob):
            continue
        _, _, element, size = struct.unpack_from('<BIII', blob, off)
        if not 0 < size <= len(blob) - off - 13:
            continue
        data = blob[off + 13:off + 13 + size]
        if typ == 9 and element == 0:
            if len(data) < 4 or struct.unpack_from('<I', data)[0] != len(data) - 4:
                continue
            data = data[4:]
        yield off, element, data


def quaternion(q):
    x, y, z, w = q / np.linalg.norm(q)
    return np.array([[1-2*(y*y+z*z), 2*(x*y+z*w), 2*(x*z-y*w)],
                     [2*(x*y-z*w), 1-2*(x*x+z*z), 2*(y*z+x*w)],
                     [2*(x*z+y*w), 2*(y*z-x*w), 1-2*(x*x+y*y)]])


def geometry_hash(vertices, indices):
    """Same geometry-only identity as rvk/mesh_id.h, before node transforms."""
    mask=(1<<64)-1;h=0;n=0
    words=[len(vertices),len(indices)]
    words.extend(vertices[:,[0,1,2,6,7]].astype('<f4').copy().view('<u4').reshape(-1).tolist())
    words.extend(np.asarray(indices).tolist())
    for word in words:h=(h*0x9E3779B97F4A7C15+int(word))&mask;n+=1
    h^=n;h^=h>>33;h=h*0xFF51AFD7ED558CCD&mask;h^=h>>33
    h=h*0xC4CEB9FE1A85EC53&mask;h^=h>>33
    return f'{h:016x}'


def save_part(path, positions, normals, uv, indices, texture, cutout):
    positions = np.asarray(positions, dtype=np.float32)
    normals = np.asarray(normals, dtype=np.float32)
    uv = np.asarray(uv, dtype=np.float32)
    indices = np.asarray(indices, dtype=np.uint16).reshape(-1)
    assert len(positions) < 65536 and int(indices.max()) < len(positions)
    assert np.isfinite(positions).all() and np.isfinite(normals).all()
    assert np.all(np.linalg.norm(normals, axis=1) > .9)
    np.savez_compressed(path, positions=positions, normals=normals, uv=uv,
                        indices=indices, texture=str(texture.resolve()), cutout=cutout)
    return dict(file=path.name, texture=str(texture.resolve()), cutout=cutout,
                vertices=len(positions), triangles=len(indices)//3,
                bounds=[positions.min(0).tolist(), positions.max(0).tolist()])


def tree_fixture(path, parts, local=False):
    blob = bytearray(b'RVKT' + struct.pack('<II', 2 if local else 1, len(parts)))
    for part in parts:
        with np.load(part) as p:
            image = np.asarray(Image.open(str(p['texture'])).convert('RGBA'))
            height, width = image.shape[:2]
            pixels = image[:, :, [2, 1, 0, 3]].copy()
            vertices = np.c_[p['positions'], p['normals'], p['uv']].astype('<f4')
            if local:vertices=p['local_vertices'].astype('<f4')
            indices = p['indices'].astype('<u2')
            blob += struct.pack('<II', 2 if p['cutout'] else 0, 128)
            if local:blob+=p['source_transform'].astype('<f4').tobytes()
            blob += struct.pack('<II',width,height)
            blob += pixels.tobytes() + struct.pack('<I', len(vertices)) + vertices.tobytes()
            blob += struct.pack('<I', len(indices)) + indices.tobytes()
            blob += bytes((-len(blob)) % 4)
    path.write_bytes(blob)


def extract_original(database, metadata, identity, output):
    index = metadata_json(str(metadata/'rdb-index.json'))
    fmt = metadata_json(str(metadata/'rdb-format.json'))
    names = metadata_json(str(metadata/'rdb-names.json'))
    def record(kind, instance):
        return read_record_at(database, index[f'{kind}:{instance}'], kind, instance,
                              fmt['dataFileSize'], fmt['blockOffset'])
    blob = record(1010001, identity)
    # Both retail wrappers precede the same table of (namespace, name) pairs.
    version=struct.unpack_from('<I',blob,12)[0];off=16
    if version==1:
        count=struct.unpack_from('<I',blob,off)[0];off+=4+max(count//1009-1,0)*44
    elif version==3:
        count=struct.unpack_from('<I',blob,off)[0];off+=4+count*36
    else:raise ValueError('Unsupported static archive version; original retained')
    off+=4
    archive,count=struct.unpack_from('<II',blob,off);off+=8
    if archive!=1 or count>1024:raise ValueError('Unsupported static archive table')
    table=[]
    for _ in range(count):
        end = blob.index(b'\0', off); off = end+1
        end = blob.index(b'\0', off); table.append(blob[off:end].decode()); off = end+1
    keys = {name:table.index(name) for name in ('vb_desc','vertices','triangles','anim_pos','anim_rot','type','inst')}
    descriptors = [(o, d) for o, element, d in fields(blob, keys['vb_desc'], 9) if element == 16 and len(d) == 16]
    parts = []
    for number, (start, desc) in enumerate(descriptors):
        end = descriptors[number+1][0] if number+1 < len(descriptors) else len(blob)
        _, _, fvf, nv = struct.unpack('<4I', desc)
        if fvf not in (0x112,0x152):
            raise ValueError(f'Unsupported static vertex format {fvf:#x}')
        vertices = next(d for o, _, d in fields(blob, keys['vertices'], 9) if start < o < end)
        indices = next(d for o, _, d in fields(blob, keys['triangles'], 9) if start < o < end)
        columns=9 if fvf==0x152 else 8
        raw=np.frombuffer(vertices,'<f4').reshape(-1,columns)
        v=raw[:,[0,1,2,3,4,5,columns-2,columns-1]].astype(np.float64)
        ix = np.frombuffer(indices, '<u2')
        assert len(v) == nv and len(ix) % 3 == 0 and ix.max() < nv
        source_geo=geometry_hash(v,ix)
        local_vertices=v.astype('<f4').copy()
        lengths=np.linalg.norm(v[:,3:6],axis=1)
        bad=lengths<.01
        if bad.any():
            face=np.cross(v[ix.reshape(-1,3)[:,1],:3]-v[ix.reshape(-1,3)[:,0],:3],v[ix.reshape(-1,3)[:,2],:3]-v[ix.reshape(-1,3)[:,0],:3])
            accumulated=np.zeros((len(v),3))
            for corner in range(3):np.add.at(accumulated,ix.reshape(-1,3)[:,corner],face)
            v[bad,3:6]=accumulated[bad]
            empty=np.linalg.norm(v[:,3:6],axis=1)<.01;v[empty,3:6]=[0,1,0]
        v[:,3:6]/=np.maximum(np.linalg.norm(v[:,3:6],axis=1)[:,None],1e-8)
        pos = [d for o, _, d in fields(blob, keys['anim_pos'], 12) if o < start and len(d) == 12][-1]
        rot = [d for o, _, d in fields(blob, keys['anim_rot'], 13) if o < start and len(d) == 16][-1]
        matrix = quaternion(np.frombuffer(rot, '<f4').astype(float))
        v[:, :3] = v[:, :3] @ matrix + np.frombuffer(pos, '<f4')
        v[:, 3:6] = v[:, 3:6] @ matrix
        texture_refs=[]
        for o,_,d in fields(blob,keys['type'],3):
            if len(d)!=4 or struct.unpack('<I',d)[0]!=1010004:continue
            following=bytes([keys['inst']])+struct.pack('<III',3,4,4)
            if blob[o+17:o+30]==following:texture_refs.append((o,struct.unpack_from('<I',blob,o+30)[0]))
        own=[(o,t) for o,t in texture_refs if start<o<end]
        prior=[(o,t) for o,t in texture_refs if o<start]
        if not own and not prior:raise ValueError('No texture identity for tree part')
        kind=1010004;texture=(own[0] if own else prior[-1])[1]
        texdata = record(kind, texture)
        texpath = output/f'{kind}_{texture}.png'
        if struct.unpack_from('<II',texdata) != (kind,texture):
            raise ValueError('Unexpected original texture wrapper')
        image = Image.open(io.BytesIO(texdata[12:])).convert('RGBA'); image.save(texpath)
        alpha = np.asarray(image)[:, :, 3]
        cutout = bool(np.mean(alpha < 128) > .05)
        path = output/f'{identity}-{number}.npz'
        p = save_part(path, v[:, :3], v[:, 3:6], v[:, 6:8], ix, texpath, cutout)
        with np.load(path) as saved:extra=dict(saved)
        transform=np.eye(4,dtype=np.float32);transform[:3,:3]=matrix;transform[3,:3]=np.frombuffer(pos,'<f4')
        np.savez_compressed(path,**extra,local_vertices=local_vertices,source_transform=transform)
        p.update(texture_id=f'{kind}:{texture}', texture_name=names.get(f'{kind}:{texture}'), source_geometry_hash=source_geo, source_position=np.frombuffer(pos,'<f4').tolist(),source_rotation=matrix.tolist(),source_fvf=fvf,
                 material_reference='inline' if own else 'shared preceding material')
        parts.append(p)
    result = dict(identity=f'1010001:{identity}', name=names[f'1010001:{identity}'], parts=parts,
                  original_sha256=hashlib.sha256(blob).hexdigest(), retail_client_changed=False)
    (output/f'{identity}.json').write_text(json.dumps(result, indent=2))
    tree_fixture(output/f'{identity}.tree', [output/p['file'] for p in parts])
    tree_fixture(output/f'{identity}-local.tree', [output/p['file'] for p in parts],local=True)
    return result


class Mesh:
    def __init__(self):
        self.p, self.n, self.uv, self.ix = [], [], [], []

    def tube(self, points, radii, sides):
        points = np.asarray(points)
        base = len(self.p)
        length = np.r_[0, np.cumsum(np.linalg.norm(np.diff(points, axis=0), axis=1))]
        for ring, (point, radius) in enumerate(zip(points, radii)):
            tangent = points[min(ring+1, len(points)-1)]-points[max(ring-1, 0)]
            tangent /= np.linalg.norm(tangent)
            u = np.cross(tangent, [0, 0, 1])
            if np.linalg.norm(u) < .01: u = np.cross(tangent, [1, 0, 0])
            u /= np.linalg.norm(u); v = np.cross(tangent, u)
            for j in range(sides+1):
                angle = math.tau*j/sides
                n = math.cos(angle)*u + math.sin(angle)*v
                self.p.append(point+radius*n); self.n.append(n)
                self.uv.append((j/sides, length[ring]/max(radii[0]*math.tau, .35)))
                if ring and j < sides:
                    a = base+(ring-1)*(sides+1)+j; b = a+sides+1
                    self.ix += [a,b,a+1,a+1,b,b+1]

    def card(self, center, width, height, direction, roll, cell, bend=.13):
        direction = np.asarray(direction, float); direction /= np.linalg.norm(direction)
        u = np.cross(direction, [0,1,0])
        if np.linalg.norm(u) < .01: u = np.array([1.,0,0])
        u /= np.linalg.norm(u); v = np.cross(u,direction)
        u, v = math.cos(roll)*u+math.sin(roll)*v, -math.sin(roll)*u+math.cos(roll)*v
        base = len(self.p)
        # One quad per cluster spends the budget on crown coverage; normals vary
        # across the crown, rather than doubling triangles for a barely seen fold.
        for y in range(2):
            for x in range(2):
                self.p.append(center+u*(x-.5)*width+v*(y-.5)*height)
                normal = direction+u*(.25 if x==0 else -.25)
                normal /= np.linalg.norm(normal)
                self.n.append(normal)
                self.uv.append(((cell%4+(0.02+.96*x))/4, (cell//4+(.02+.96*(1-y)))/4))
        self.ix += [base,base+2,base+1,base+1,base+2,base+3]

    def buttress(self, base, endpoint, level):
        """Broad ground-hugging root, with its shoulder growing out of the trunk."""
        delta=np.asarray(endpoint)-base;delta[1]=0
        length=np.linalg.norm(delta);direction=delta/length
        side=np.cross(direction,[0,1,0]);side/=np.linalg.norm(side)
        count=8 if level==0 else 6 if level==1 else 4
        sides=6 if level==0 else 4
        start=len(self.p)
        for ring,t in enumerate(np.linspace(0,1,count)):
            # The flared shoulder is substantial; the far tip sinks into terrain.
            distance=.30+(length-.30)*t
            center=base+direction*distance+side*(.09*math.sin(t*math.pi))
            center[1]=base[1]-.04-.08*t**3
            width=(.50*(1-t)**1.1+.025)*(1+.08*math.sin(t*5))
            height=1.85*(1-t)**1.15+.012
            for j in range(sides+1):
                a=math.pi*j/sides
                self.p.append(center+side*(math.cos(a)*width)+np.array([0,math.sin(a)*height,0]))
                normal=side*math.cos(a)+np.array([0,math.sin(a)*.65,0]);normal/=np.linalg.norm(normal)
                self.n.append(normal);self.uv.append((j/sides,distance/1.4))
                if ring and j<sides:
                    q=start+(ring-1)*(sides+1)+j;r=q+sides+1
                    self.ix += [q,r,q+1,q+1,r,r+1]

    def save(self, path, texture, cutout=False):
        return save_part(path, self.p, self.n, self.uv, self.ix, texture, cutout)


def pilot(original, originals, assets, output):
    source_parts = [np.load(originals/p['file']) for p in original['parts']]
    bounds = np.vstack([p['positions'] for p in source_parts])
    lo, hi = bounds.min(0), bounds.max(0)
    height = float(hi[1]-lo[1]); base = np.array([(lo[0]+hi[0])*.5, lo[1], (lo[2]+hi[2])*.5])
    original_wood=next(p['positions'] for p in source_parts if not bool(p['cutout']))
    root_vertices=original_wood[original_wood[:,1]<.5]
    root_delta=root_vertices-base
    root_angles=np.arctan2(root_delta[:,2],root_delta[:,0])
    root_directions=np.array([-2.12,-.89,0,1.03,2.02,3.14])
    differences=np.angle(np.exp(1j*(root_angles[:,None]-root_directions)))
    root_groups=np.argmin(abs(differences),axis=1)
    root_tips=[]
    for number in range(len(root_directions)):
        candidates=root_vertices[root_groups==number]
        if len(candidates):root_tips.append(candidates[np.argmax(np.linalg.norm((candidates-base)[:,[0,2]],axis=1))])
    rng = np.random.default_rng(21025)
    # The original's alpha-bearing canopy is the placement envelope. A generic
    # radial crown became a round ball and lost this species' layered silhouette.
    # Sample leaf-bearing parts, then add depth and orientation variation: the
    # resulting mesh contains only the new small clusters, no original big cards.
    canopy=next(p for p in source_parts if bool(p['cutout']))
    cp=canopy['positions'];cn=canopy['normals'];cu=canopy['uv'];ci=canopy['indices'].reshape(-1,3)
    triangles=cp[ci]
    area=np.linalg.norm(np.cross(triangles[:,1]-triangles[:,0],triangles[:,2]-triangles[:,0]),axis=1)*.5
    cumulative=np.cumsum(area);mask=np.asarray(Image.open(str(canopy['texture'])).convert('RGBA'))[:,:,3]
    sites=[]
    while len(sites)<2304:
        index=int(np.searchsorted(cumulative,rng.random()*cumulative[-1]));ix=ci[index]
        a,b=rng.random(2)
        if a+b>1:a,b=1-a,1-b
        weights=np.array([1-a-b,a,b]);uv=weights@cu[ix]
        tx=int((uv[0]%1)*mask.shape[1]);ty=int((uv[1]%1)*mask.shape[0])
        if mask[ty,tx]<128:continue
        normal=weights@cn[ix];normal/=np.linalg.norm(normal)
        c=weights@cp[ix]+normal*rng.uniform(-.35,.65)
        normal=normal*.65+rng.normal(0,.55,3)+np.array([0,.25,0])
        sites.append((c,float(rng.uniform(1.45,2.0)),float(rng.uniform(1.05,1.55)),normal,float(rng.uniform(0,math.tau)),int(rng.integers(16))))
    # Every woody branch terminates inside a real leaf cluster. Keeping the
    # earlier radial skeleton produced exposed spikes beyond the original crown.
    branches,secondary,twigs=[],[],[]
    centers=np.asarray([s[0] for s in sites]);relative=centers-base
    sectors=((np.arctan2(relative[:,2],relative[:,0])+math.pi)*6/math.tau).astype(int)%6
    bands=np.searchsorted(np.quantile(centers[:,1],[.25,.5,.75]),centers[:,1])
    for band in range(4):
        for sector in range(6):
            cloud=centers[(bands==band)&(sectors==sector)]
            if not len(cloud):continue
            distance=np.linalg.norm((cloud-base)[:,[0,2]],axis=1)
            tip=cloud[distance>=np.quantile(distance,.55)].mean(axis=0)
            start=base+np.array([0,(tip[1]-base[1])*.58,0])
            thickness=.15-.025*band
            branches.append((start,tip,thickness))
            for j in range(4):
                root=start+(tip-start)*(.42+.14*j)
                tip2=cloud[int(rng.integers(len(cloud)))]
                secondary.append((root,tip2,thickness*.42))
                for k in range(2):
                    root3=root+(tip2-root)*(.52+.30*k)
                    tip3=cloud[int(rng.integers(len(cloud)))]
                    # Keep tiny twigs within the branch's nearby foliage.
                    delta=tip3-root3
                    tip3=root3+delta*min(1.,.65/max(np.linalg.norm(delta),.001))
                    twigs.append((root3,tip3,thickness*.18))
    # Stable shuffled order gives each reduced crown an even distribution.
    rng.shuffle(sites)
    lods = []
    for level, sides, retain, leaf_scale in [(0,10,1,1),(1,6,.42,1.53),(2,4,.11,2.95)]:
        wood, leaves = Mesh(), Mesh()
        ts = np.linspace(0,1,13 if level==0 else 8 if level==1 else 5)
        path = [base+np.array([.18*math.sin(t*5),height*t,.16*math.sin(t*3)]) for t in ts]
        radii = [.48*(1-t)**1.1+.018 + .30*math.exp(-t*24) for t in ts]
        wood.tube(path,radii,sides+2)
        for group, rings, radial in [(branches,6,max(4,sides)),(secondary,4,max(3,sides-3)),(twigs,3,4)]:
            if level==2 and group is twigs: continue
            for a,b,r in group:
                steps=np.linspace(0,1,rings if level==0 else max(2,rings-2))
                path=[a+(b-a)*t+np.array([0,.14*math.sin(t*math.pi),0]) for t in steps]
                wood.tube(path,[r*(1-t)*.9+.009 for t in steps],radial)
        for c,w,h,n,roll,cell in sites[:round(len(sites)*retain)]:
            leaves.card(c,w*leaf_scale,h*leaf_scale,n,roll,cell)
        # Keep the original root footprint in every LOD. Simplify its surface,
        # not its spread: distant roots must not collapse into tiny spokes.
        for endpoint in root_tips:wood.buttress(base,endpoint,level)
        name=f'oak-lod{level}'
        files=[assets/f'{name}-wood.npz',assets/f'{name}-foliage.npz']
        parts=[wood.save(files[0],assets/'source-art/oak-bark.png'),leaves.save(files[1],assets/'source-art/oak-leaf-clusters.png',True)]
        triangles=sum(p['triangles'] for p in parts)
        assert triangles<=16000
        tree_fixture(output/f'{name}.tree',files)
        lods.append(dict(level=level,parts=parts,triangles=triangles,material_groups=2))
    manifest=dict(version='0.8.3',state='local asset prototype',species='Rubi-Ka brown oak',
                  source_identity=original['identity'],source_name=original['name'],
                  source_geometry_hashes=[p['source_geometry_hash'] for p in original['parts']],
                  original_triangles=sum(p['triangles'] for p in original['parts']),
                  original_bounds=[lo.tolist(),hi.tolist()],lods=lods,
                  root_footprint=dict(source='Original oak lower-trunk extrema',tips=[p.tolist() for p in root_tips],
                                      broad_buttresses=True,footprint_retained_in_every_lod=True),
                  in_game_verified=False,automatic_replacement_enabled=False,
                  note='Actual meshes for visual review. Distance thresholds, transition and runtime mapping remain to validate.')
    (assets/'manifest.json').write_text(json.dumps(manifest,indent=2))
    print(json.dumps(dict(original_bounds=manifest['original_bounds'],original_triangles=manifest['original_triangles'],lod_triangles=[x['triangles'] for x in lods]),indent=2))


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--database',type=Path,default=Path(r'F:\AO_SInstall\Anarchy Online\cd_image\data\db'))
    parser.add_argument('--metadata',type=Path,default=ROOT/'build/character-rework/references/modern-icc')
    parser.add_argument('--output',type=Path,default=ROOT/'build/horizon-083/trees')
    parser.add_argument('--assets',type=Path,default=ROOT/'artwork/trees-083')
    args=parser.parse_args(); originals=args.output/'originals';originals.mkdir(parents=True,exist_ok=True)
    original=extract_original(args.database,args.metadata,21025,originals)
    extract_original(args.database,args.metadata,32117,originals)
    pilot(original,originals,args.assets,args.output)


if __name__=='__main__':main()
