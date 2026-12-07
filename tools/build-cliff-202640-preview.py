"""Private, single-texture cliff preview. Read retail references; author fixed relief and thin closed ledges."""
from pathlib import Path
import importlib.util,json,math,struct,sys,hashlib
import numpy as np
from PIL import Image

ROOT=Path(__file__).resolve().parents[1];sys.path.insert(0,str(ROOT/'tools'))
spec=importlib.util.spec_from_file_location('life',ROOT/'tools/build-world-life-catalog.py');life=importlib.util.module_from_spec(spec);spec.loader.exec_module(life)
OUT=ROOT/'build/cliff-202640-preview';REF=OUT/'references';PACK=OUT/'pack'
REF.mkdir(parents=True,exist_ok=True);PACK.mkdir(exist_ok=True)
META=ROOT/'build/character-rework/references/modern-icc';DB=Path(r'F:\AO_SInstall\Anarchy Online\cd_image\data\db')
names=life.pilot.metadata_json(str(META/'rdb-names.json'));index=life.pilot.metadata_json(str(META/'rdb-index.json'));fmt=life.pilot.metadata_json(str(META/'rdb-format.json'))

def build(data,image,geo):
    src=data['local_vertices'].astype(float);tri=data['indices'].reshape(-1,3);pos=src[:,:3];uv=src[:,6:8]
    keys=[tuple(x) for x in np.round(pos,5)];owners={};own=np.array([owners.setdefault(k,len(owners)) for k in keys])
    normals=np.zeros((len(owners),3));edges={}
    for ids in tri:
        a,b,c=pos[ids];n=np.cross(b-a,c-a)
        for i in ids:normals[own[i]]+=n
        for k in range(3):
            i,j=int(ids[(k+1)%3]),int(ids[(k+2)%3]);key=tuple(sorted((int(own[i]),int(own[j]))))
            pair=tuple(np.round(uv[i if own[i]<own[j] else j],5))+tuple(np.round(uv[j if own[i]<own[j] else i],5))
            edges.setdefault(key,[]).append(pair)
    # Follow the authored normal orientation even on inverted archive faces.
    normals/=np.maximum(np.linalg.norm(normals,axis=1)[:,None],1e-9)
    for i in range(len(src)):
        if np.dot(normals[own[i]],src[i,3:6])<0:normals[own[i]]*=-1
    ownerPos=np.zeros((len(owners),3))
    for i in range(len(src)):ownerPos[own[i]]=pos[i]
    boundary=[key for key,entries in edges.items() if len(entries)!=2 or entries[0]!=entries[1]]
    starts=np.array([ownerPos[a] for a,b in boundary]);ends=np.array([ownerPos[b] for a,b in boundary]);directions=ends-starts
    lengths=np.maximum(np.sum(directions*directions,axis=1),1e-12)
    height=np.asarray(image.convert('RGB')).astype(float)/255.;height=height@np.array([.30,.59,.11]);H,W=height.shape
    def sample(uv):
        p=(uv%1)*[W,H]-.5;lo=np.floor(p).astype(int);t=p-lo;x,y=lo
        return ((1-t[0])*height[y%H,x%W]+t[0]*height[y%H,(x+1)%W])*(1-t[1])+((1-t[0])*height[(y+1)%H,x%W]+t[0]*height[(y+1)%H,(x+1)%W])*t[1]
    ndiv=8 if len(tri)<=430 else 4
    vertices=[];indices=[];colour=[];pinned=[];maxdepth=0
    def push(p,n,tex,ids,w):
        vertices.append([*p,*n,0,*tex]);colour.append((ids.copy(),w.copy()));return len(vertices)-1
    for ids in tri:
        pp=pos[ids];nn=normals[own[ids]];tt=uv[ids];area=np.linalg.norm(np.cross(pp[1]-pp[0],pp[2]-pp[0]))
        if area<1e-8:continue
        edgeLen=np.array([np.linalg.norm(pp[2]-pp[1]),np.linalg.norm(pp[0]-pp[2]),np.linalg.norm(pp[1]-pp[0])]);alt=area/np.maximum(edgeLen,1e-8)
        border=[]
        for k in range(3):
            i,j=ids[(k+1)%3],ids[(k+2)%3];entries=edges[tuple(sorted((int(own[i]),int(own[j]))))]
            border.append(len(entries)!=2 or entries[0]!=entries[1])
        grid={}
        for i in range(ndiv+1):
            for j in range(ndiv+1-i):
                w=np.array([1-(i+j)/ndiv,i/ndiv,j/ndiv]);p=w@pp;n=w@nn;n/=max(np.linalg.norm(n),1e-8);tex=w@tt
                # A single mesh-wide border distance gives both sides of every
                # shared edge exactly the same displacement, even near a corner.
                if len(boundary):
                    along=np.clip(np.sum((p-starts)*directions,axis=1)/lengths,0,1)
                    distance=np.linalg.norm(p-starts-directions*along[:,None],axis=1).min()
                    pin=min(1.,float(distance)/.9)
                else:pin=1.
                pin=pin*pin*(3-2*pin)
                # Layered mineral shelves and erosion follow object space,
                # while the old painting guides the fine recessed fissures.
                phase=p[1]*2.244+.18*math.sin(p[0]*.31+p[2]*.47)
                ledge=max(0.,math.sin(phase))**.35
                lum=sample(tex);crack=math.exp(-((lum-.17)/.095)**2)
                d=np.clip(.43*ledge-.29*crack+.12*(lum-.35),-.34,.57)*pin
                if n[1]>.45:d*=max(0.,1-(n[1]-.45)/.3)
                q=p+n*d;maxdepth=max(maxdepth,abs(d));v=push(q,n,tex,ids,w);grid[i,j]=v
                if pin<1e-10:pinned.append((v,p.copy()))
        for i in range(ndiv):
            for j in range(ndiv-i):
                indices.extend([grid[i,j],grid[i+1,j],grid[i,j+1]])
                if j<ndiv-i-1:indices.extend([grid[i+1,j],grid[i+1,j+1],grid[i,j+1]])
    # Recompute the actual displaced surface normals, including across UV seams.
    v=np.asarray(vertices,float);ix=np.asarray(indices).reshape(-1,3);ns=np.zeros((len(v),3))
    for ids in ix:
        p=v[ids,:3];n=np.cross(p[1]-p[0],p[2]-p[0]);
        if np.dot(n,v[ids,3:6].mean(0))<0:n=-n
        for i in ids:ns[i]+=n
    shared={}
    for i,p in enumerate(v[:,:3]):
        key=tuple(np.round(p,4));shared[key]=shared.get(key,np.zeros(3))+ns[i]
    for i,p in enumerate(v[:,:3]):
        n=shared[tuple(np.round(p,4))]
        if np.linalg.norm(n)>1e-8:vertices[i][3:6]=n/np.linalg.norm(n)
    def open_edges(points,triangles):
        owners={};ids=[owners.setdefault(tuple(np.round(p,3)),len(owners)) for p in points];counts={}
        for face in triangles:
            for k in range(3):
                edge=tuple(sorted((ids[face[k]],ids[face[(k+1)%3]])));counts[edge]=counts.get(edge,0)+1
        return sum(c==1 for c in counts.values())
    expected=open_edges(pos,tri)*ndiv;actual=open_edges(v[:,:3],ix)
    assert actual==expected,('A shared cliff edge opened',geo,expected,actual)
    rng=np.random.default_rng(int(geo,16)&0xffffffff);areas=np.linalg.norm(np.cross(pos[tri[:,1]]-pos[tri[:,0]],pos[tri[:,2]]-pos[tri[:,0]]),axis=1)
    probability=areas/areas.sum();placed=[];slabs=0
    for attempt in range(240):
        if slabs>=18:break
        ids=tri[rng.choice(len(tri),p=probability)];pp=pos[ids];w=rng.dirichlet([3,3,3]);p=w@pp;n=w@normals[own[ids]];n/=max(np.linalg.norm(n),1e-8)
        if abs(n[1])>.45 or any(np.linalg.norm(p-q)<3 for q in placed):continue
        area=np.linalg.norm(np.cross(pp[1]-pp[0],pp[2]-pp[0]));alt=area/np.maximum([np.linalg.norm(pp[2]-pp[1]),np.linalg.norm(pp[0]-pp[2]),np.linalg.norm(pp[1]-pp[0])],1e-8)
        if min(w*alt)<.8:continue
        u=np.cross([0,1,0],n);u/=np.linalg.norm(u);up=np.cross(n,u)
        width=rng.uniform(.75,1.55);high=rng.uniform(.23,.55);thick=rng.uniform(.18,.43)
        # Two irregular six-sided rings form a closed, thin fractured slab.
        front=[];back=[]
        for k in range(6):
            angle=2*math.pi*k/6;r=rng.uniform(.82,1.08);o=u*(math.cos(angle)*width*r)+up*(math.sin(angle)*high*r)
            front.append(p+o+n*(thick+rng.uniform(-.035,.035)));back.append(p+o*.84-n*.18)
        uvEdges=np.stack([uv[ids[1]]-uv[ids[0]],uv[ids[2]]-uv[ids[0]]]);inv=np.linalg.pinv(np.stack([pp[1]-pp[0],pp[2]-pp[0]]))
        def face(points,out):
            normal=np.cross(points[1]-points[0],points[2]-points[0]);normal/=max(np.linalg.norm(normal),1e-8)
            if np.dot(normal,out)<0:points=list(reversed(points));normal=-normal
            first=len(vertices)
            for q in points:push(q,normal,uv[ids[0]]+(q-pp[0])@inv@uvEdges,ids,w)
            for k in range(1,len(points)-1):indices.extend([first,first+k,first+k+1])
        face(front,n);face(back,-n)
        for k in range(6):
            j=(k+1)%6;out=(front[k]+front[j]+back[k]+back[j])*.25-p
            face([front[k],back[k],back[j],front[j]],out)
        slabs+=1;placed.append(p)
    assert len(vertices)<=65000 and len(indices)<=120000,(len(vertices),len(indices))
    arr=np.asarray(vertices,dtype='<f4');arr[:,6]=0
    for i,p in pinned:assert np.max(np.abs(arr[i,:3]-p))<1e-5,'An original cliff join moved'
    body=bytearray(b'RKCLF01\0'+struct.pack('<Q4I',int(geo,16),len(src),len(vertices),len(indices),202640));body+=arr.tobytes();body+=np.asarray(indices,dtype='<u2').tobytes()
    for ids,w in colour:body+=struct.pack('<3I3f',*map(int,ids),*w)
    path=PACK/f'{geo}.rkc';path.write_bytes(body)
    return dict(file=path.name,sha256=hashlib.sha256(body).hexdigest(),sourceVertices=len(src),vertices=len(vertices),triangles=len(indices)//3,slabs=slabs,pinnedVertices=len(pinned),maxRelief=float(maxdepth),openEdges=actual,expectedOpenEdges=expected)

def main():
    matches=[]
    for key,name in names.items():
        if not key.startswith('1010001:') or not any(x in name.lower() for x in ['rock','mountain','stone','wall','platform']):continue
        if key not in index:continue
        ident=int(key.split(':')[1])
        try:blob=life.pilot.read_record_at(DB,index[key],1010001,ident,fmt['dataFileSize'],fmt['blockOffset'])
        except Exception:continue
        if struct.pack('<I',202640) in blob:matches.append((ident,name))
    records={};models=[]
    for ident,name in matches:
        folder=REF/str(ident);folder.mkdir(exist_ok=True)
        try:model=life.pilot.extract_original(DB,META,ident,folder)
        except Exception as e:print('Skipped',ident,str(e),flush=True);continue
        life.fixture(model,folder,folder/'typed.tree');used=False
        for part in model['parts']:
            if part['texture_id']!='1010004:202640':continue
            used=True;geo=part['source_geometry_hash']
            if geo not in records:
                with np.load(folder/part['file']) as data:records[geo]=build(data,Image.open(folder/'1010004_202640.png'),geo)
                print(ident,records[geo],flush=True)
        if used:models.append(dict(id=ident,name=name,fixture=str((folder/'typed.tree').relative_to(OUT))))
    assert records and models
    report=dict(texture='1010004:202640',privatePreview=True,models=models,meshes=list(records.values()),otherTexturesChanged=False)
    (PACK/'manifest.json').write_text(json.dumps(report,indent=2)+'\n');(OUT/'GEOMETRY.json').write_text(json.dumps(report,indent=2)+'\n')
    print('Built',len(records),'meshes across',len(models),'original models',flush=True)

if __name__=='__main__':main()
