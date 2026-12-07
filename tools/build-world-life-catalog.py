"""Identify local fixture surfaces; retail references stay in build/, never in the catalog."""
from pathlib import Path
import argparse, importlib.util, json, re, struct
import numpy as np

ROOT=Path(__file__).resolve().parents[1]
spec=importlib.util.spec_from_file_location('tree_pilot',ROOT/'tools/tree-pilot-083.py')
pilot=importlib.util.module_from_spec(spec);spec.loader.exec_module(pilot)

def groups(vertices,indices):
    parent=list(range(len(vertices)))
    def root(i):
        while parent[i]!=i:parent[i]=parent[parent[i]];i=parent[i]
        return i
    def join(a,b):parent[root(a)]=root(b)
    same={}
    for i,p in enumerate(vertices[:,:3]):
        key=tuple(np.round(p,4))
        if key in same:join(i,same[key])
        same[key]=i
    for a,b,c in indices.reshape(-1,3):join(int(a),int(b));join(int(a),int(c))
    out={}
    for i in range(len(vertices)):out.setdefault(root(i),[]).append(i)
    return list(out.values())

def fixture(model,refs,path):
    body=bytearray(b'RVKT'+struct.pack('<II',3,len(model['parts'])))
    for part in model['parts']:
        data=np.load(refs/part['file']);image=np.asarray(pilot.Image.open(str(data['texture'])).convert('RGBA'))
        height,width=image.shape[:2];typ,identity=map(int,part['texture_id'].split(':'))
        vertices=data['local_vertices'].astype('<f4');indices=data['indices'].astype('<u2')
        body+=struct.pack('<II',2 if part['cutout'] else 0,128)+data['source_transform'].astype('<f4').tobytes()
        body+=struct.pack('<IIII',typ,identity,width,height)+image[:,:,[2,1,0,3]].copy().tobytes()
        body+=struct.pack('<I',len(vertices))+vertices.tobytes()+struct.pack('<I',len(indices))+indices.tobytes()
        body+=bytes((-len(body))%4)
    path.write_bytes(body)

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--database',type=Path,default=Path(r'F:\AO_SInstall\Anarchy Online\cd_image\data\db'))
    p.add_argument('--metadata',type=Path,default=ROOT/'build/character-rework/references/modern-icc')
    p.add_argument('--output',type=Path,default=ROOT/'build/world-life-preview')
    p.add_argument('--fixtures',action='store_true',help='Build local identity-aware render fixtures; never distribute retail references.')
    args=p.parse_args();out=args.output.resolve();refs=out/'references';refs.mkdir(parents=True,exist_ok=True)
    names=pilot.metadata_json(str(args.metadata/'rdb-names.json'));index=pilot.metadata_json(str(args.metadata/'rdb-index.json'))
    special={21740:'spark',95690:'spark',95691:'spark',210995:'spark',302996:'spark',
             3447:'drip',3509:'drip',3512:'drip',6161:'drip',6164:'drip',7673:'drip',7689:'drip',31217:'drip',38451:'drip',
             17491:'roof',17498:'roof',17501:'roof',17571:'roof',25517:'roof',36770:'roof',36771:'roof',8620:'roof',
             41464:'entrance',41479:'entrance',41517:'entrance',41701:'entrance',41707:'entrance',41758:'entrance'}
    rows=[];models=[];skipped=[]
    for key,name in names.items():
        if not key.startswith('1010001:') or key not in index:continue
        identity=int(key.split(':')[1]);kind=special.get(identity)
        if re.search('lamp|lantern|roof_light_neon',name,re.I) and not re.search('off|lava|floating|enigmas|swampghoul|cone|volume|weapon',name,re.I):kind='lamp'
        if re.search('banner|flag',name,re.I):kind='cloth'
        if not kind:continue
        path=refs/f'{identity}.json'
        model=json.loads(path.read_text()) if path.exists() else pilot.extract_original(args.database,args.metadata,identity,refs)
        selected=[]
        for part in model['parts']:
            tex=(part['texture_name'] or '').lower()
            if kind=='lamp' and not re.search('glow|light|neon|bulb|lys',tex):continue
            if kind=='cloth' and (not re.search('banner|flag',tex) or re.search('pole|pillar|stick|metal',tex)):continue
            if kind=='spark' and identity in (95690,95691) and not re.search('screen',tex):continue
            selected.append(part)
        if kind in ('entrance','drip','spark','roof') and selected:
            # One source piece per fixture. Reused geometry still requires the
            # original texture identity as well; a wall cannot become a lamp.
            selected=[min(selected,key=lambda x:x['vertices'])] if kind=='entrance' else [max(selected,key=lambda x:x['vertices'])]
        added=0
        for part in selected:
            if part['source_geometry_hash'] in ('a3f2cd78c98ee58c','c7cdf6934b211d48','e771fd935d7f7321'):continue
            data=np.load(refs/part['file']);v=data['local_vertices'];ix=data['indices'];world=data['positions']
            sets=groups(v,ix) if kind=='lamp' else [list(range(len(v)))]
            for vertices in sets[:4]:
                points=v[vertices,:3];lo=points.min(0);hi=points.max(0);centre=(lo+hi)*.5
                size=np.ptp(world[vertices],axis=0)
                if kind=='lamp' and max(size)>8.:continue
                if kind=='cloth' and (max(size)>22. or min(size)>.8):continue
                positions=[centre]
                if kind=='spark':positions=[points[np.argmin(np.linalg.norm(points-centre,axis=1))]]
                if kind=='roof':
                    # Eave corners lie on real source vertices, slightly below
                    # the rim; do not invent a roof plane across an open yard.
                    positions=[points[np.argmin(points[:,0])],points[np.argmax(points[:,0])]]
                for at in positions:
                    entry=dict(geo=part['source_geometry_hash'],texture=int(part['texture_id'].split(':')[1]),
                               kind=4 if kind=='cloth' else 0 if kind=='lamp' else 1 if kind=='entrance' else 2 if kind=='spark' else 3,
                               point=[float(x) for x in at],model=identity,name=name)
                    if kind in ('roof','drip'):entry['point'][1]-=.04
                    rows.append(entry);added+=1
        models.append(dict(id=identity,name=name,kind=kind,anchors=added))
        if not added:skipped.append(dict(id=identity,name=name,reason='No isolated matching emitter or cloth surface'))
    unique={(r['geo'],r['texture'],r['kind'],tuple(round(x,4) for x in r['point'])):r for r in rows}
    rows=sorted(unique.values(),key=lambda x:(int(x['geo'],16),x['texture'],x['kind'],x['point']))
    text='// Generated by tools/build-world-life-catalog.py. Geometry hashes and local attachment points only.\n'
    for row in rows:
        xyz=','.join(f'{x:.7f}f' for x in row['point'])
        text+=f'{{0x{row["geo"]}ull,{row["texture"]}u,{row["kind"]}u,{{{xyz}}}}}, // {row["name"]}\n'
    (ROOT/'rvk/world_life_catalog.inc').write_text(text)
    report=dict(models=models,anchors=rows,skipped=skipped,retailReferencesShipped=False)
    (out/'CATALOG.json').write_text(json.dumps(report,indent=2)+'\n')
    if args.fixtures:
        fixtures=out/'fixtures';fixtures.mkdir(exist_ok=True)
        for identity in (6460,38477,41214,8269,42602,37171,29589,210995,95691,41464,36770,3509):
            fixture(json.loads((refs/f'{identity}.json').read_text()),refs,fixtures/f'{identity}.tree')
    print(json.dumps(dict(models=len(models),anchors=len(rows),byKind={str(k):sum(x['kind']==k for x in rows) for k in range(5)},matchedModels=sum(x['anchors']>0 for x in models)),indent=2))

if __name__=='__main__':main()
