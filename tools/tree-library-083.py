"""Build exact-identity trunk upgrades for every retail tree and its variants.

Reference meshes remain under build/. Preserve every original wood vertex,
including roots, then add curved surface subdivisions and canopy-contained
branches. The approved oak keeps its authored extended trunk. No client writes.
"""
import argparse,hashlib,importlib.util,json,math,re,shutil,struct
from pathlib import Path
import numpy as np
from PIL import Image

ROOT=Path(__file__).resolve().parents[1]
WORK=ROOT/'build/horizon-083/forest'
SOURCE=WORK/'tree-library-originals'
PACK=WORK/'payload/randy-vk/packs/ao-trees-083-preview'
spec=importlib.util.spec_from_file_location('tree_pilot',ROOT/'tools/tree-pilot-083.py')
pilot=importlib.util.module_from_spec(spec);spec.loader.exec_module(pilot)


def extract(database):
    meta=ROOT/'build/character-rework/references/modern-icc'
    names=pilot.metadata_json(str(meta/'rdb-names.json'))
    index=pilot.metadata_json(str(meta/'rdb-index.json'))
    pattern=re.compile(r'tree|palm|palme|willow|spruce|birch|banyan|mangrove|poplar|bonsai|(?:^|_)pine(?:_|[0-9.]|$)',re.I)
    props=re.compile(r'helmet|head_|cloak|sign|door|bridge|stairs|platform|tent|statelfence|road_block|dungeon_entrance|treehat|treepinehut|painting|altar|crystall',re.I)
    models=[];excluded=[];errors=[];missing=[];SOURCE.mkdir(exist_ok=True)
    for key,name in names.items():
        if not key.startswith('1010001:') or not pattern.search(name.replace('street','')):continue
        identity=int(key.split(':')[1]);entry=dict(id=identity,name=name)
        if props.search(name):excluded.append(entry);continue
        if key not in index:missing.append(entry);continue
        try:
            path=SOURCE/f'{identity}.json'
            if path.exists():result=json.loads(path.read_text())
            else:result=pilot.extract_original(database,meta,identity,SOURCE)
            models.append(result)
        except Exception as ex:errors.append(dict(entry,error=repr(ex)))
    report=dict(models=models,excludedProps=excluded,absentArchiveNames=missing,errors=errors)
    (WORK/'TREE-LIBRARY-SOURCES.json').write_text(json.dumps(report,indent=2)+'\n')
    if errors:raise RuntimeError(errors)
    print('Extracted',len(models),'tree/variant models; excluded',len(excluded),'non-tree props',flush=True)
    return report


def normalized(n):
    n=np.asarray(n,dtype=float).copy();length=np.linalg.norm(n,axis=1)
    n[length<1e-7]=[0,1,0]
    return n/np.maximum(np.linalg.norm(n,axis=1)[:,None],1e-8)


def subdivide(vertices,triangles,strength=.65):
    """Shared edge points follow the source normal field; old vertices stay put."""
    faces=triangles.reshape(-1,3);edges=np.concatenate([faces[:,[0,1]],faces[:,[1,2]],faces[:,[2,0]]])
    edges.sort(axis=1);unique,inverse=np.unique(edges,axis=0,return_inverse=True)
    a,b=vertices[unique[:,0]],vertices[unique[:,1]];mid=(a+b)*.5
    p=mid[:,:3].copy();qa=p-((p-a[:,:3])*a[:,3:6]).sum(1)[:,None]*a[:,3:6]
    qb=p-((p-b[:,:3])*b[:,3:6]).sum(1)[:,None]*b[:,3:6]
    delta=(qa+qb)*.5-p
    edge_length=np.linalg.norm(a[:,:3]-b[:,:3],axis=1)
    area=np.linalg.norm(np.cross(vertices[faces[:,1],:3]-vertices[faces[:,0],:3],vertices[faces[:,2],:3]-vertices[faces[:,0],:3]),axis=1)
    # Long, thin trunks can have fifteen-metre triangle edges. Their curvature
    # must follow the local triangle width, not that length (the 6254 swelling).
    altitude=np.full(len(unique),np.inf)
    np.minimum.at(altitude,inverse,np.tile(area,3)/np.maximum(edge_length[inverse],1e-8))
    limit=np.minimum(edge_length*.18,altitude*.18)
    delta*=np.minimum(1,limit/np.maximum(np.linalg.norm(delta,axis=1),1e-8))[:,None]
    mid[:,:3]=p+strength*delta;mid[:,3:6]=normalized(mid[:,3:6])
    ab,bc,ca=(inverse+len(vertices)).reshape(3,-1)
    i,j,k=faces.T
    out=np.stack([np.stack([i,ab,ca],1),np.stack([ab,j,bc],1),np.stack([ca,bc,k],1),np.stack([ab,bc,ca],1)],1).reshape(-1,3)
    return np.r_[vertices,mid],out.reshape(-1)


def leaf_part(part):
    name=(part.get('texture_name') or '').lower()
    if re.search(r'web|icicle|flower|hologround|crystal|fakewater|statue|ornam|skjegg',name):return False
    if re.search(r'bark|stamme|stubbe|trunk|roots|spookybranch|deadbranch|shadow_branch|moss',name):return False
    return part['cutout'] or bool(re.search(r'leav|leaf|frond|needle|palmbrush|palbrush',name))


def wood_part(part):
    name=(part.get('texture_name') or '').lower()
    if re.search(r'rock|wall|doora|windu|inngang|rim|alter_|light|pattern|bead|painting|web|icicle|flower|hologround|crystal|fakewater|statue|ornam|skjegg',name):return False
    if part['cutout']:return bool(re.search(r'bark|stamme|stubbe|trunk|roots|spookybranch|deadbranch|shadow_branch|wood',name))
    return not leaf_part(part)


def canopy_samples(model,seed):
    rng=np.random.default_rng(seed);points=[]
    for part in model['parts']:
        if not leaf_part(part):continue
        data=np.load(SOURCE/part['file']);v=np.c_[data['positions'],data['normals'],data['uv']];faces=data['indices'].reshape(-1,3)
        if not len(faces):continue
        area=np.linalg.norm(np.cross(v[faces[:,1],:3]-v[faces[:,0],:3],v[faces[:,2],:3]-v[faces[:,0],:3]),axis=1)
        if area.sum()<1e-9:continue
        selected=rng.choice(len(faces),min(256,len(faces)*3),p=area/area.sum())
        tri=v[faces[selected]];u=rng.random(len(tri));w=rng.random(len(tri));u,w=np.where(u+w>1,1-u,u),np.where(u+w>1,1-w,w)
        samples=tri[:,0]*(1-u-w)[:,None]+tri[:,1]*u[:,None]+tri[:,2]*w[:,None]
        alpha=np.asarray(Image.open(part['texture']).convert('RGBA'))[:,:,3];h,ww=alpha.shape
        valid=alpha[(np.mod(samples[:,7],1)*h).astype(int).clip(0,h-1),(np.mod(samples[:,6],1)*ww).astype(int).clip(0,ww-1)]>160
        points.extend(samples[valid,:3])
    return np.asarray(points,dtype=float).reshape(-1,3)


def branches(part,model,source):
    matrix=np.asarray(part['source_rotation']);position=np.asarray(part['source_position'])
    world=source[:,:3]@matrix+position;height=np.ptp(world[:,1]);low=world[:,1].min()
    if height<1.5 or re.search(r'fallen|stump|rotten|dead|naked|root|shadow\.abiff',model['name'],re.I):return []
    points=canopy_samples(model,int(part['source_geometry_hash'],16)&0xffffffff)
    if not len(points):return []
    paths=[];used=[]
    # Deterministic canopy samples keep extended branches inside the artist's crown.
    for target in points:
        if target[1]<low+.35*height or any(np.linalg.norm(target-t)<height*.12 for t in used):continue
        delta=world-target;score=np.sum(delta*delta,axis=1);score[(world[:,1]<low+.25*height)|(world[:,1]>target[1]+height*.015)]=np.inf
        anchor=int(np.argmin(score));distance=np.sqrt(score[anchor])
        start=world[anchor].copy();local_radius=None
        if len(source)<=24:
            # These trunks are single long tapered polygons. Attach branches at
            # their actual height on the surface, rather than all at the apex.
            y=np.clip(target[1]-height*.06,low+height*.3,low+height*.92)
            faces=np.load(SOURCE/part['file'])['indices'].reshape(-1,3)
            candidates=[]
            for face in faces:
                crossings=[]
                for j,k in [(0,1),(1,2),(2,0)]:
                    a,b=world[face[j]],world[face[k]]
                    if abs(b[1]-a[1])>1e-7 and min(a[1],b[1])<=y<=max(a[1],b[1]):crossings.append(a+(b-a)*(y-a[1])/(b[1]-a[1]))
                if len(crossings)>=2:
                    a,b=crossings[:2];t=np.clip(np.dot(target-a,b-a)/max(np.dot(b-a,b-a),1e-8),0,1);candidates.append(a+(b-a)*t)
            if not candidates:continue
            start=min(candidates,key=lambda p:np.linalg.norm(p-target));distance=np.linalg.norm(start-target)
            lower=world[world[:,1]<low+height*.1];center=lower.mean(0)
            base_radius=np.max(np.linalg.norm((lower-center)[:,[0,2]],axis=1))
            local_radius=max(base_radius*.02,base_radius*(1-(y-low)/height))
        if not np.isfinite(distance) or not height*.035<distance<height*.48:continue
        end=start+(target-start)*.84
        bend=(start+end)*.5; bend[1]-=min(distance*.12,height*.035)
        radius=min(height*.009,max(.015,distance*.035))
        if local_radius is not None:radius=min(radius,local_radius*.35,height*.004)
        paths.append(((np.array([start,bend,end])-position)@matrix.T,radius,anchor));used.append(target)
        if len(paths)>=16:break
    return paths


def source_references(positions,source):
    out=[]
    for start in range(0,len(positions),256):
        distance=((positions[start:start+256,None,:]-source[None,:,:3])**2).sum(2)
        out.extend(np.argmin(distance,axis=1))
    return np.asarray(out,dtype='<u4')


def write_asset(path,levels,source):
    blob=bytearray(b'RVT083W2');counts=[]
    for vertices,indices in levels:
        vertices=np.asarray(vertices,dtype='<f4');indices=np.asarray(indices,dtype='<u2')
        assert len(vertices)<65536 and len(indices)<=48000 and indices.max()<len(vertices)
        assert np.isfinite(vertices).all() and np.all(np.linalg.norm(vertices[:,3:6],axis=1)>.9)
        packed=np.zeros((len(vertices),9),dtype='<f4');packed[:,:6]=vertices[:,:6];packed[:,7:]=vertices[:,6:8]
        packed.view('<u4')[:,6]=source_references(vertices[:,:3],source)
        blob+=struct.pack('<II',len(vertices),len(indices))+packed.tobytes()+indices.tobytes();counts.append(len(indices)//3)
    path.write_bytes(blob)
    return counts,hashlib.sha256(blob).hexdigest(),len(blob)


def generate(report):
    PACK.mkdir(parents=True,exist_ok=True);meshdir=PACK/'trunks';meshdir.mkdir(exist_ok=True)
    wood={};canopies={};coverage=[];textures={}
    for model in report['models']:
        row=dict(id=int(model['identity'].split(':')[1]),name=model['name'],wood=[],canopies=[])
        for part in model['parts']:
            key=part['source_geometry_hash']
            if wood_part(part):wood.setdefault(key,[]).append((part,model));row['wood'].append(key)
            if leaf_part(part):canopies[key]=part;row['canopies'].append(key);textures[part['texture_id']]=part
        coverage.append(row)
    assets=[];entries=[]
    for number,(key,uses) in enumerate(sorted(wood.items())):
        part,model=uses[0];data=np.load(SOURCE/part['file']);source=data['local_vertices'].astype(float);source[:,3:6]=normalized(source[:,3:6]);original=data['indices'].astype(np.int64)
        levels=[];added=0
        if key=='cc6369a9b33cf527':
            matrix=np.asarray(part['source_rotation']);position=np.asarray(part['source_position'])
            for level in range(3):
                authored=np.load(ROOT/f'artwork/trees-083/oak-lod{level}-wood.npz')
                vertices=np.c_[(authored['positions']-position)@matrix.T,authored['normals']@matrix.T,authored['uv']]
                levels.append((vertices,authored['indices']))
        else:
            paths=branches(part,model,source)
            # Shared pieces must fit every model that uses them, even if crowns differ.
            for other_part,other_model in uses[1:]:
                boxes=[p['bounds'] for p in other_model['parts'] if leaf_part(p)]
                if not boxes:paths=[];break
                lo=np.min([b[0] for b in boxes],axis=0);hi=np.max([b[1] for b in boxes],axis=0)
                matrix=np.asarray(other_part['source_rotation']);position=np.asarray(other_part['source_position'])
                paths=[path for path in paths if np.all(path[0][-1]@matrix+position>=lo) and np.all(path[0][-1]@matrix+position<=hi)]
            for level in range(3):
                vertices=source.copy();indices=original.copy()
                rounds=(2,1,1)[level]
                for _ in range(rounds):
                    if len(indices)*4>39000 or len(vertices)*4>60000:break
                    vertices,indices=subdivide(vertices,indices)
                mesh=pilot.Mesh()
                for points,radius,_ in paths:
                    if (len(indices)+len(mesh.ix)+96)>48000:break
                    if level==0:
                        # A five-point curve follows the same branch at every detail level.
                        points=np.array([points[0],.5*(points[0]+points[1]),points[1],.5*(points[1]+points[2]),points[2]])
                    mesh.tube(points,np.linspace(radius,radius*.08,len(points)),(8,6,4)[level])
                if mesh.p:
                    extra=np.c_[mesh.p,mesh.n,mesh.uv];indices=np.r_[indices,np.asarray(mesh.ix)+len(vertices)];vertices=np.r_[vertices,extra]
                levels.append((vertices,indices))
            added=len(paths)
        counts,digest,size=write_asset(meshdir/f'{key}.rvt',levels,source)
        assets.append(dict(geometry=key,models=sorted(set(int(m['identity'].split(':')[1]) for _,m in uses)),
            file=f'trunks/{key}.rvt',triangles=counts,extendedBranches=added,sourceVertices=len(source),
            rootVerticesPreserved=key!='cc6369a9b33cf527',sha256=digest,bytes=size))
        kind,identity=map(int,part['texture_id'].split(':'));entries.append((int(key,16),kind,identity,0,len(source)))
        if number%40==0:print('Built trunks',number+1,'/',len(wood),flush=True)
    for key,part in sorted(canopies.items()):
        kind,identity=map(int,part['texture_id'].split(':'));entries.append((int(key,16),kind,identity,1,part['vertices']))
    (PACK/'tree-library.bin').write_bytes(b'RVT083I1'+struct.pack('<I',len(entries))+b''.join(struct.pack('<QIIII',*e) for e in sorted(entries)))
    result=dict(version='0.8.3-local-preview',models=coverage,assets=assets,canopyGeometries=sorted(canopies),
        leafTextures=[dict(id=k,**{f:v for f,v in p.items() if f in ('texture_name','texture','cutout')}) for k,p in sorted(textures.items())],
        sourceErrors=report['errors'],excludedProps=report['excludedProps'],
        note='Every original wood vertex is retained in all generic detail levels; the approved oak uses its authored extended wood and measured root footprint.')
    (PACK/'tree-library.json').write_text(json.dumps(result,indent=2)+'\n');(WORK/'TREE-LIBRARY.json').write_text(json.dumps(result,indent=2)+'\n')
    print(json.dumps(dict(models=len(coverage),woodGeometries=len(wood),canopyGeometries=len(canopies),modelsWithoutWood=[r for r in coverage if not r['wood']],bytes=sum(a['bytes'] for a in assets)),indent=2),flush=True)


def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--extract',action='store_true');p.add_argument('--database',type=Path,default=Path(r'F:\AO_SInstall\Anarchy Online\cd_image\data\db'));a=p.parse_args()
    report=extract(a.database) if a.extract else json.loads((WORK/'TREE-LIBRARY-SOURCES.json').read_text())
    if report['errors']:raise RuntimeError(report['errors'])
    generate(report)


if __name__=='__main__':main()
