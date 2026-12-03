"""Inventory the F: client's vegetation and prepare the local foliage preview.

Original reference images stay under build/. Texture artwork is installed only by
the separately guarded preview installer. No character textures are candidates.
"""
import argparse
import importlib.util
import io
import json
from pathlib import Path
import re
import struct
import hashlib
import shutil

import numpy as np
from PIL import Image,ImageDraw,ImageFont
from rdb_records import read_record_at

ROOT=Path(__file__).resolve().parents[1]
WORK=ROOT/'build/horizon-083/forest'
META=ROOT/'build/character-rework/references/modern-icc'

def copy_art(source,destination):
    if not destination.exists() or hashlib.sha256(source.read_bytes()).digest()!=hashlib.sha256(destination.read_bytes()).digest():
        shutil.copyfile(source,destination)


def inventory(database):
    WORK.mkdir(parents=True,exist_ok=True);references=WORK/'originals';references.mkdir(exist_ok=True)
    names=json.loads((META/'rdb-names.json').read_text(encoding='utf-8-sig'))
    index=json.loads((META/'rdb-index.json').read_text(encoding='utf-8-sig'))
    fmt=json.loads((META/'rdb-format.json').read_text())
    def record(kind,identity):return read_record_at(database,index[f'{kind}:{identity}'],kind,identity,fmt['dataFileSize'],fmt['blockOffset'])
    pattern=re.compile(r'tree|bush|shrub|palm|fern|plant|willow|spruce|pine|birch|oak|banyan|mangrove',re.I)
    models=[];textures={};errors=[]
    for key,name in names.items():
        if not key.startswith('1010001:') or not pattern.search(name) or key not in index:continue
        identity=int(key.split(':')[1])
        try:
            data=record(1010001,identity);version=struct.unpack_from('<I',data,12)[0];off=16
            if version==1:
                n=struct.unpack_from('<I',data,off)[0];off+=4+max(n//1009-1,0)*44
            elif version==3:
                n=struct.unpack_from('<I',data,off)[0];off+=4+n*36
            else:raise ValueError(f'Unsupported static version {version}')
            off+=4
            archive_version,count=struct.unpack_from('<II',data,off);off+=8
            if archive_version!=1 or count>1024:raise ValueError('Unsupported archive table')
            table=[]
            for _ in range(count):
                e=data.index(b'\0',off);off=e+1;e=data.index(b'\0',off);table.append(data[off:e].decode());off=e+1
            if 'inst' not in table or 'type' not in table:continue
            typekey=table.index('type');idkey=table.index('inst');used=[]
            prefix=bytes([typekey])+struct.pack('<III',3,4,4)
            cursor=off
            while True:
                pos=data.find(prefix,cursor)
                if pos<0:break
                cursor=pos+1;kind=struct.unpack_from('<I',data,pos+13)[0]
                following=bytes([idkey])+struct.pack('<III',3,4,4)
                if data[pos+17:pos+30]!=following:continue
                texture=struct.unpack_from('<I',data,pos+30)[0]
                if kind!=1010004 or f'{kind}:{texture}' not in index:continue
                used.append(texture)
                if texture not in textures:
                    raw=record(kind,texture);image=Image.open(io.BytesIO(raw[12:])).convert('RGBA')
                    rgba=np.asarray(image);alpha=rgba[:,:,3];solid=alpha>128
                    rgb=rgba[:,:,:3][solid].mean(0)/255 if solid.any() else np.zeros(3)
                    image.save(references/f'{kind}_{texture}.png')
                    textures[texture]=dict(id=texture,name=names.get(f'{kind}:{texture}',''),size=list(image.size),
                       alpha_coverage=float(solid.mean()),mean_alpha=float(alpha.mean()/255),mean_rgb=rgb.tolist(),models=[])
                textures[texture]['models'].append(dict(id=identity,name=name))
            models.append(dict(id=identity,name=name,textures=sorted(set(used))))
        except Exception as ex:errors.append(dict(id=identity,name=name,error=str(ex)))
    # A contact sheet is for reviewing real vegetation, rather than blindly
    # treating every alpha-bearing texture as a new leafy crown.
    candidates=[]
    for item in textures.values():
        name=item['name'].lower();modelnames=' '.join(m['name'].lower() for m in item['models'])
        if item['alpha_coverage']<.025 or item['alpha_coverage']>.95:continue
        if re.search(r'spooky|deadbranch|shadow_branch|multiplebranch.*front|multiplebranch.*side',name):category='bare'
        elif 'moss' in name:category='moss'
        elif re.search(r'palm|palme|frond|fern',name) or (max(item['size'])/min(item['size'])>=2.5 and re.search(r'palm|fern',modelnames)):category='frond'
        elif re.search(r'pine|spruce|needle',name):category='needles'
        elif re.search(r'leaf|leav|canop|branch',name):category='broadleaf'
        else:category='review'
        item['category']=category;candidates.append(item)
    result=dict(version='0.8.3',models=models,textures=sorted(textures.values(),key=lambda x:x['id']),
                candidates=sorted(candidates,key=lambda x:x['id']),errors=errors,client_modified=False)
    (WORK/'inventory.json').write_text(json.dumps(result,indent=2))
    cols=6;tilew=240;tileh=205;rows=(len(candidates)+cols-1)//cols
    sheet=Image.new('RGB',(cols*tilew,rows*tileh),(18,29,33));draw=ImageDraw.Draw(sheet)
    try:font=ImageFont.truetype('C:/Windows/Fonts/segoeui.ttf',13)
    except OSError:font=ImageFont.load_default()
    for i,item in enumerate(sorted(candidates,key=lambda x:x['id'])):
        x=i%cols*tilew;y=i//cols*tileh;picture=Image.open(references/f'1010004_{item["id"]}.png').convert('RGBA');picture.thumbnail((220,155))
        sheet.paste(picture,(x+(tilew-picture.width)//2,y),picture)
        draw.text((x+8,y+155),f'{item["id"]} / {item["category"]}',font=font,fill='#78d0d8')
        draw.text((x+8,y+175),item['name'][:30],font=font,fill='#d6e2e4')
    sheet.save(WORK/'vegetation-contact-sheet.png')
    print(json.dumps(dict(models=len(models),textures=len(textures),candidates=len(candidates),errors=len(errors),categories={c:sum(i['category']==c for i in candidates) for c in sorted(set(i['category'] for i in candidates))}),indent=2))


def package():
    """Only reviewed foliage identities receive new artwork; retain odd plants."""
    data=json.loads((WORK/'inventory.json').read_text())
    art=ROOT/'artwork/trees-083/source-art'
    families={
        'green-leaves':[6251,20983,21020,24590,42065,42116,206288,20865,20867,20869,20871,20875,29211,36316,213105,216867,223531],
        'oak':[6269,21026,26301,26302,257704,20873,222974,227833],
        'red-leaves':[232938,121451],
        'blue-leaves':[26293,42840,273535],
        'frost-leaves':[207223],
        'green-needles':[245129,245130,245131,259900],
        'dry-needles':[245643,245644,245646],
    }
    known={t['id']:t for t in data['textures']}
    dest=WORK/'payload/randy-vk/packs/ao-trees-083-preview';dest.mkdir(parents=True,exist_ok=True)
    records=[]
    for family,ids in families.items():
        source=art/'oak-leaf-clusters.png' if family=='oak' else art/'forest'/f'{family}.png'
        image=Image.open(source).convert('RGBA')
        assert image.width==image.height and image.getextrema()[3][0]==0,source
        # Keep the generated art's native resolution, rather than upscale it.
        for identity in ids:
            if identity not in known:raise ValueError(f'Unreviewed identity {identity}')
            path=dest/f'1010004_{identity}_leaves.png';copy_art(source,path)
            records.append(dict(id=identity,family=family,mode='canopy clusters',file=path.name,
                dimensions=list(image.size),sha256=hashlib.sha256(path.read_bytes()).hexdigest()))
    for identity,name in [(31929,'palm-frond'),(21012,'fern-frond')]:
        source=art/'forest'/f'{name}.png';path=dest/f'1010004_{identity}_d.png'
        copy_art(source,path)
        records.append(dict(id=identity,family=name,mode='original UV surface; retail alpha',file=path.name,
            dimensions=list(Image.open(source).size),sha256=hashlib.sha256(path.read_bytes()).hexdigest()))
    # Export the extended trunk into the original oak node's local coordinates.
    # Exact geometry matching limits this replacement to the two oak models.
    original=json.loads((WORK.parent/'trees/originals/21025.json').read_text())['parts'][0]
    matrix=np.asarray(original['source_rotation']);position=np.asarray(original['source_position'])
    trunk=bytearray(b'RVT083W1')
    for level in range(3):
        part=np.load(ROOT/f'artwork/trees-083/oak-lod{level}-wood.npz')
        vertices=np.zeros((len(part['positions']),9),dtype='<f4')
        vertices[:,:3]=(part['positions']-position)@matrix.T;vertices[:,3:6]=part['normals']@matrix.T
        vertices.view('<u4')[:,6]=0xffffffff;vertices[:,7:]=part['uv'];indices=part['indices'].astype('<u2')
        trunk+=struct.pack('<II',len(vertices),indices.size)+vertices.tobytes()+indices.tobytes()
    (dest/'oak-wood.rvt').write_bytes(trunk)
    path=dest/'1010004_6300_d.png';copy_art(art/'oak-bark.png',path)
    records.append(dict(id=6300,family='oak bark',mode='bark surface',file=path.name,
        dimensions=list(Image.open(path).size),sha256=hashlib.sha256(path.read_bytes()).hexdigest()))
    changed={r['id'] for r in records}
    models=[m for m in data['models'] if changed.intersection(m['textures'])]
    result=dict(version='0.8.3-local-preview',pack='ao-trees-083-preview',artwork=records,
        coveredModels=models,extendedTrunkModels=[21025,32117],extendedTrunkGeometry='cc6369a9b33cf527',
        rootFootprint='Six broad oak roots follow the original footprint; other species keep original roots.',
        trunkSha256=hashlib.sha256(trunk).hexdigest(),
        fallbackTextures=[dict(id=t['id'],name=t['name']) for t in data['candidates'] if t['id'] not in changed],
        note='Reviewed foliage artwork plus the exact oak trunk pilot. Other trunks retain original geometry. Other eligible canopies use original artwork with the volume pass; unusual plants retain their original surface.')
    libraryPath=WORK/'TREE-LIBRARY.json'
    if libraryPath.exists():
        library=json.loads(libraryPath.read_text())
        result['treeModels']=library['models'];result['treeLibraryAssets']=library['assets']
        result['treeLibraryIndexSha256']=hashlib.sha256((dest/'tree-library.bin').read_bytes()).hexdigest()
        result['extendedTrunkModels']=[m['id'] for m in library['models'] if m['wood']]
        result['extendedTrunkGeometries']=[a['geometry'] for a in library['assets']]
        result.pop('extendedTrunkGeometry',None)
        combined={m['id']:m for m in models};combined.update({m['id']:m for m in library['models']});result['coveredModels']=list(combined.values())
        result['rootFootprint']='All generic trunk detail levels retain every original wood vertex; the approved oak retains its measured broad-root footprint.'
        result['note']='The complete installed tree library has enhanced wood at every detail level. Registered crowns retain cheaper enhanced distant foliage. Two tiny billboard-only bush clusters have foliage upgrades and no original 3D wood.'
    (dest/'manifest.json').write_text(json.dumps(result,indent=2)+'\n')
    (WORK/'foliage-materials.txt').write_text(''.join(f'rdb:{i} type:1010004\n' for i in sorted(changed)))
    (WORK/'PACKAGE.json').write_text(json.dumps(result,indent=2)+'\n')
    print(json.dumps(dict(textures=len(changed),models=len(result['coveredModels']),treeModels=len(result.get('treeModels',[])),pack=str(dest))))


def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--database',type=Path,default=Path(r'F:\AO_SInstall\Anarchy Online\cd_image\data\db'))
    p.add_argument('--package',action='store_true')
    args=p.parse_args()
    if args.package:package()
    else:inventory(args.database)


if __name__=='__main__':main()
