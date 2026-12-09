"""Add bounded physical bark relief and soft moss layers to exact-identity tree templates."""
from pathlib import Path
import argparse,hashlib,json,re,struct
import numpy as np

ROOT=Path(__file__).resolve().parents[1]
DT=np.dtype([('p','<f4',(3,)),('n','<f4',(3,)),('colour','<u4'),('uv','<f4',(2,))])
def unit(x):return x/np.maximum(np.linalg.norm(x,axis=1,keepdims=True),1e-12)
def read(path):
    data=path.read_bytes();assert data[:8] in (b'RVT083W1',b'RVT083W2');at=8;levels=[]
    for _ in range(3):
        nv,ni=struct.unpack_from('<II',data,at);at+=8
        v=np.frombuffer(data,DT,nv,at).copy();at+=nv*DT.itemsize
        ix=np.frombuffer(data,'<u2',ni,at).astype(np.int64);at+=ni*2
        if data[:8]==b'RVT083W1':v['colour']=0
        levels.append((v,ix))
    assert at==len(data);return levels
def edges(ix):
    f=ix.reshape(-1,3);e=np.concatenate((f[:,[0,1]],f[:,[1,2]],f[:,[2,0]]));e.sort(1)
    return np.unique(e,axis=0,return_inverse=True)
def subdivide(v,ix,amplitude):
    e,owner=edges(ix);mid=np.zeros(len(e),DT)
    for field in ('p','n','uv'):mid[field]=(v[field][e[:,0]]+v[field][e[:,1]])*.5
    mid['n']=unit(mid['n']);mid['colour']=v['colour'][e[:,0]]
    a,b,c=(owner+len(v)).reshape(3,-1);i,j,k=ix.reshape(-1,3).T
    out=np.stack((np.stack((i,a,c),1),np.stack((a,j,b),1),np.stack((c,b,k),1),np.stack((a,b,c),1)),1).reshape(-1)
    return np.r_[v,mid],out,np.r_[amplitude,np.minimum(amplitude[e[:,0]],amplitude[e[:,1]])]
def relief(v,ix,up,seed,profile,level):
    originalTriangles=len(ix)//3;e,_=edges(ix);length=np.linalg.norm(v['p'][e[:,0]]-v['p'][e[:,1]],axis=1)
    shortest=np.full(len(v),np.inf);np.minimum.at(shortest,e[:,0],length);np.minimum.at(shortest,e[:,1],length)
    moss=profile=='moss'
    amplitude=np.minimum(.12 if moss else .075,np.nan_to_num(shortest,nan=0,posinf=0)*.3)
    if level==0:
        for _ in range(3):
            if len(ix)*4>(12000 if moss else 24000) or len(v)+len(e)>65000:break
            v,ix,amplitude=subdivide(v,ix,amplitude);e,_=edges(ix)
    uv=v['uv'].astype(float);span=np.maximum(np.ptp(uv,axis=0),.1);phase=(seed%8191)/8191*6.2831853
    u=uv[:,0]*np.clip(14/span[0],1,8);h=uv[:,1]
    ridge=(.5+.5*np.sin(6.2831853*u+.55*np.sin(h*2.1+phase)+.25*np.sin(h*.71+u)))**2.5
    grain=.72+.28*np.sin(h*4.3+np.sin(u*1.7+phase))**2
    height=ridge*grain
    if moss:height=(.5+.5*np.sin(uv[:,0]*4.1+.7*np.sin(h*2.8+phase)))*(.65+.35*np.cos(h*1.7+phase+uv[:,0]*.3))
    elif profile=='palm':height=(.5+.5*np.sin(h*6.2831853*1.7+.22*np.sin(u*2.3)))**3;amplitude*=.65
    elif profile=='smooth':amplitude*=.35
    elif profile=='plates':height*=.45+.55*(.5+.5*np.sin(h*7.7+np.sin(u*2.1+phase)))
    along=v['p']@up;foot=np.clip((along-along.min())/.18,0,1)
    sides=np.clip(1-np.abs(v['n']@up),0,1)
    if moss:
        sides=np.ones(len(v))
        if np.ptp(along)<.05:foot=np.ones(len(v))
    height*=amplitude*foot*sides*(1 if level==0 else .35)
    # One displacement at a welded position prevents UV seams opening. Open
    # ends and joins stay exact, including the authored broad roots.
    _,first,weld=np.unique(np.round(v['p'].astype(float)*10000).astype(np.int64),axis=0,return_index=True,return_inverse=True)
    count=np.bincount(weld);mean=np.bincount(weld,weights=height)/count
    normal=np.zeros((len(count),3));np.add.at(normal,weld,v['n']);normal=unit(normal)
    bad=np.linalg.norm(normal,axis=1)<.1;normal[bad]=unit(v['n'][first[bad]])
    f=weld[ix.reshape(-1,3)];we=np.concatenate((f[:,[0,1]],f[:,[1,2]],f[:,[2,0]]));we.sort(1)
    unique,counts=np.unique(we,axis=0,return_counts=True);boundary=np.unique(unique[counts!=2]);mean[boundary]=0
    v['p']+=normal[weld]*mean[weld,None]
    tris=ix.reshape(-1,3);p=v['p'].astype(float);n=np.cross(p[tris[:,1]]-p[tris[:,0]],p[tris[:,2]]-p[tris[:,0]])
    orientation=np.sum(n*v['n'][tris].sum(1),axis=1);n[orientation<0]*=-1
    generated=np.zeros((len(count),3))
    for col in range(3):np.add.at(generated,weld[tris[:,col]],n)
    generated=unit(generated);bad=np.linalg.norm(generated,axis=1)<.1;generated[bad]=normal[bad]
    v['n']=unit(generated[weld]*.8+normal[weld]*.2)
    layered=False
    if moss and level==0 and mean.max()>1e-6 and len(ix)*2<=24000 and len(v)*2<65536:
        back=v.copy();back['p']-=normal[weld]*(mean[weld,None]*.65);back['uv'][:,0]+=.017*np.sin(back['uv'][:,1]*2+phase)*np.clip(mean[weld]/.01,0,1)
        ix=np.r_[ix,ix+len(v)];v=np.r_[v,back];layered=True
    assert np.isfinite(v['p']).all() and np.isfinite(v['n']).all() and np.all(np.linalg.norm(v['n'],axis=1)>.9) and len(v)<65536 and len(ix)<=48000
    return v,ix,dict(sourceTriangles=originalTriangles,triangles=len(ix)//3,maxRelief=float(mean.max()),boundaryVertices=len(boundary),rootShapePreserved=True,softLayers=layered)

def bark_plates(v,ix,source,source_ix,up,seed,profile,level):
    """Closed, attached bark scales with real cap edges and side walls."""
    if level==2:return v,ix,dict(raisedPlates=0,maxPlateHeight=0)
    rng=np.random.default_rng(seed);faces=source_ix.reshape(-1,3);p=source[:,:3].astype(float)
    normals=unit(source[:,3:6].astype(float));uv=source[:,6:8].astype(float)
    corners=p[faces];e0=corners[:,1]-corners[:,0];e1=corners[:,2]-corners[:,0]
    cross=np.cross(e0,e1);area=np.linalg.norm(cross,axis=1)*.5;fn=unit(cross)
    flip=np.sum(fn*normals[faces].sum(1),axis=1)<0;fn[flip]*=-1
    missing=np.linalg.norm(normals,axis=1)<.1
    fallback=np.zeros_like(normals)
    for col in range(3):np.add.at(fallback,faces[:,col],fn*area[:,None])
    normals[missing]=unit(fallback)[missing]
    area[np.abs(fn@up)>.85]=0
    if area.sum()<.01:return v,ix,dict(raisedPlates=0,maxPlateHeight=0)
    cdf=np.cumsum(area);centres=corners.mean(1);radii=np.linalg.norm(corners-centres[:,None,:],axis=2).max(1)
    d00=np.sum(e0*e0,1);d01=np.sum(e0*e1,1);d11=np.sum(e1*e1,1);den=d00*d11-d01*d01
    foot=(p@up).min();maximum=12000 if level==0 else 4500;budget=max(0,maximum-len(ix)//3)
    # Keep the same deterministic scale layout between levels. Medium keeps
    # every fourth plate, with less lift; the original broad roots stay intact.
    wanted=min(240,max(12,int(cdf[-1]*5)));sides=7;plate_triangles=sides*4
    vertices=[];indices=[];anchors=[];plates=0;highest=0.
    def triangle(points,tex,colour,preferred=None):
        n=unit(np.cross(points[1]-points[0],points[2]-points[0])[None,:])[0]
        if preferred is not None and np.dot(n,preferred)<0:points=points[[0,2,1]];tex=tex[[0,2,1]];colour=colour[[0,2,1]];n=-n
        first=len(v)+len(vertices)
        for j in range(3):vertices.append((points[j],n,int(colour[j]),tex[j]))
        indices.extend((first,first+1,first+2))
    for attempt in range(wanted*5):
        if len(anchors)>=wanted:break
        face=int(np.searchsorted(cdf,rng.random()*cdf[-1]));b=rng.dirichlet([1,1,1]);anchor=b@corners[face];n=unit((b@normals[faces[face]])[None,:])[0]
        if np.abs(n@up)>.8 or anchor@up<foot+.35:continue
        along=up-n*np.dot(up,n);along=unit(along[None,:])[0];across=np.cross(along,n)
        width=rng.uniform(.24,.42);length=rng.uniform(.36,.72)
        if profile=='palm':width*=1.6;length*=.48
        if profile=='smooth':width*=1.3;length*=1.15
        if anchors and np.min(np.linalg.norm(np.asarray(anchors)-anchor,axis=1))<.16:continue
        # Project the footprint back onto nearby source faces. This follows
        # curved trunks and prevents the scales hovering across a branch join.
        neighbours=np.flatnonzero((np.linalg.norm(centres-anchor,axis=1)<radii+max(width,length)+.2)&(fn@n>.25)&(np.abs(den)>1e-14))
        if not len(neighbours):continue
        angles=np.arange(sides)*2*np.pi/sides+rng.uniform(-.12,.12,sides);shape=rng.uniform(.82,1.08,sides)
        tilt=rng.uniform(-.5,.5);x=np.cos(angles)*width*.5*shape;y=np.sin(angles)*length*.5*shape
        points=anchor+x[:,None]*across+y[:,None]*along
        projected=None
        for shrink in (1.,.65,.42):
            q=anchor+(points-anchor)*shrink;ids=neighbours
            distance=np.sum((corners[ids,0][None,:,:]-q[:,None,:])*fn[ids][None,:,:],axis=2)/(fn[ids]@n)[None,:]
            hits=q[:,None,:]+distance[:,:,None]*n;relative=hits-corners[ids,0][None,:,:]
            d20=np.sum(relative*e0[ids][None,:,:],2);d21=np.sum(relative*e1[ids][None,:,:],2)
            u=(d11[ids]*d20-d01[ids]*d21)/den[ids];w=(d00[ids]*d21-d01[ids]*d20)/den[ids]
            score=np.where((u>=-1e-5)&(w>=-1e-5)&(u+w<=1.00001)&(np.abs(distance)<.25),np.abs(distance),np.inf)
            choice=np.argmin(score,axis=1)
            if np.isfinite(score[np.arange(sides),choice]).all():
                selected=ids[choice];weights=np.c_[1-u[np.arange(sides),choice]-w[np.arange(sides),choice],u[np.arange(sides),choice],w[np.arange(sides),choice]]
                projected=hits[np.arange(sides),choice];break
        if projected is None:continue
        anchors.append(anchor)
        height=rng.uniform(.09,.19)*(0.48 if profile=='smooth' else .7 if profile=='palm' else 1.)
        height*=min(1.,max(0.,(anchor@up-foot-.25)/.4))
        if level==1 and (len(anchors)-1)%4:continue
        if budget<plate_triangles:break
        if level==1:height*=.6
        skin_normals=unit(np.sum(normals[faces[selected]]*weights[:,:,None],1));skin_normals[np.linalg.norm(skin_normals,axis=1)<.1]=n
        tex=np.sum(uv[faces[selected]]*weights[:,:,None],1)
        refs=faces[selected,np.argmax(weights,1)];bottom=projected-skin_normals*.006
        # A thin attached edge opens into a curling lip, rather than a thick
        # block standing uniformly off the trunk.
        lift=height*(.08+.92*np.maximum(0,np.sin(angles+tilt))**1.6)
        top=projected+skin_normals*lift[:,None];top_uv=tex.copy();top_uv[:,1]+=lift*.08
        cap=top.mean(0);cap_uv=top_uv.mean(0);ref=int(faces[face,np.argmax(b)])
        begin_v=len(vertices);begin_i=len(indices)
        for j in range(sides):
            k=(j+1)%sides
            triangle(np.array([cap,top[j],top[k]]),np.array([cap_uv,top_uv[j],top_uv[k]]),np.array([ref,refs[j],refs[k]]),n)
            triangle(np.array([bottom[j],bottom[k],top[j]]),np.array([tex[j],tex[k],top_uv[j]]),np.array([refs[j],refs[k],refs[j]]))
            triangle(np.array([top[j],bottom[k],top[k]]),np.array([top_uv[j],tex[k],top_uv[k]]),np.array([refs[j],refs[k],refs[k]]))
            triangle(np.array([bottom.mean(0),bottom[k],bottom[j]]),np.array([tex.mean(0),tex[k],tex[j]]),np.array([ref,refs[k],refs[j]]),-n)
        positions=np.asarray([x[0] for x in vertices[begin_v:]],dtype='<f4')
        _,weld=np.unique(positions,axis=0,return_inverse=True);f=weld.reshape(-1,3)
        ee=np.concatenate((f[:,[0,1]],f[:,[1,2]],f[:,[2,0]]));ee.sort(1)
        if np.any(np.unique(ee,axis=0,return_counts=True)[1]!=2):
            del vertices[begin_v:];del indices[begin_i:];continue
        plates+=1;budget-=plate_triangles;highest=max(highest,float(lift.max()))
    extra=np.zeros(len(vertices),DT)
    for i,(position,normal,colour,texture) in enumerate(vertices):extra[i]=(position,normal,colour,texture)
    assert len(v)+len(extra)<65536 and len(ix)+len(indices)<=48000
    return np.r_[v,extra],np.r_[ix,indices],dict(raisedPlates=plates,maxPlateHeight=highest,closedPlateTriangles=plates*plate_triangles,trianglesPerPlate=plate_triangles)
def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--source',type=Path,required=True);p.add_argument('--output',type=Path,required=True);p.add_argument('--only-texture');a=p.parse_args()
    sources=json.loads((ROOT/'build/horizon-083/forest/TREE-LIBRARY-SOURCES.json').read_text());parts={}
    def surface(part):
        name=(part.get('texture_name') or '').lower()
        if re.search(r'metal|door|wind|sign|ornam|claypot|blomst|env|kulakula|fungi|buggers|dirt|gingerbread',name):return None
        if re.search(r'hanging|moss',name) and not re.search(r'bark|barken',name):return 'moss'
        if re.search(r'bark|stamme|trunk|stubbe|roots|spookybranch|shadow_branch|spookytree|frazetta|bigdeserttree|nascense_weirdnwonderful_tilable|drunkfiltered',name):return 'bark'
        return None
    for model in sources['models']:
        for part in model['parts']:
            role=surface(part)
            if role:parts.setdefault((part['source_geometry_hash'],role),[]).append(part)
    out=a.output.resolve();(out/'trunks').mkdir(parents=True,exist_ok=True);(out/'moss').mkdir(exist_ok=True);records=[];ids={'bark':set(),'moss':set()}
    inputs=[(path,role,parts[(path.stem,role)]) for path in sorted((a.source/'trunks').glob('*.rvt')) for role in ('bark','moss') if (path.stem,role) in parts]
    for number,(path,role,candidates) in enumerate(inputs):
        part=candidates[0];name=part.get('texture_name','').lower()
        if a.only_texture and part.get('texture_id')!=a.only_texture:continue
        if (part or {}).get('texture_id')=='1010004:6262':continue
        up=np.asarray(part['source_rotation'],float)[:,1] if part else np.array([0,1,0.]);up/=max(np.linalg.norm(up),1e-9)
        profile='moss' if role=='moss' else 'palm' if re.search('palm|palme',name) else 'smooth' if re.search('birch|white|smooth',name) else 'plates' if re.search('pine|spruce|rough|root',name) else 'furrows'
        levels=read(path)
        if role=='moss':
            # Moss sheets must not inherit the old wood generator's extra
            # branches. Start from their own authored hanging surface.
            original=np.load(ROOT/'build/horizon-083/forest/tree-library-originals'/part['file'])
            source=original['local_vertices'];v=np.zeros(len(source),DT)
            v['p']=source[:,:3];v['n']=unit(source[:,3:6]);v['uv']=source[:,6:8];v['colour']=np.arange(len(source))
            ix=original['indices'].astype(np.int64)
            levels=[(v.copy(),ix.copy()) for _ in range(3)]
        blob=bytearray(b'RVT083W2');details=[]
        original=np.load(ROOT/'build/horizon-083/forest/tree-library-originals'/part['file'])
        for level,(v,ix) in enumerate(levels):
            if level<2:v,ix,detail=relief(v,ix,up,int(path.stem,16)&0xffffffff,profile,level)
            else:detail=dict(triangles=len(ix)//3,maxRelief=0,rootShapePreserved=True)
            if role=='bark':
                v,ix,plates=bark_plates(v,ix,original['local_vertices'],original['indices'],up,int(path.stem,16)&0xffffffff,profile,level)
                detail.update(plates);detail['triangles']=len(ix)//3
            blob+=struct.pack('<II',len(v),len(ix))+v.tobytes()+ix.astype('<u2').tobytes();details.append(detail)
        folder='moss' if role=='moss' else 'trunks';target=out/folder/path.name;target.write_bytes(blob)
        identity=part.get('texture_id');ids[role].update(p['texture_id'] for p in candidates)
        records.append(dict(file=folder+'/'+path.name,geometry=path.stem,texture=identity,profile=profile,role=role,levels=details,sha256=hashlib.sha256(blob).hexdigest(),bytes=len(blob)))
        if number%50==0:print('Built bark',number+1,flush=True)
    assert '1010004:13145' in ids['bark']
    assert ids['bark'].isdisjoint(ids['moss'])
    for role,magic in (('bark',b'RVKBARK1'),('moss',b'RVKMOSS1')):
        keys=sorted((int(key.split(':')[0])<<32)|int(key.split(':')[1]) for key in ids[role])
        (out/(role+'-ids.bin')).write_bytes(magic+struct.pack('<I',len(keys))+struct.pack('<'+'Q'*len(keys),*keys))
    report=dict(version='tree-bark-plates-preview-2',result='passed',sourceModels=len(sources['models']),barkTypes=sorted(ids['bark']),mossTypes=sorted(ids['moss']),assets=records,requestedBarkCovered=True,retailClientChanged=False)
    (out/'manifest.json').write_text(json.dumps(report,indent=2)+'\n');print('Built',len(records),'surface shapes;',len(ids['bark']),'bark and',len(ids['moss']),'moss types',flush=True)
if __name__=='__main__':main()
