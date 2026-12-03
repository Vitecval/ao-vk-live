"""Build the 0.8.3 cores from the published 0.8.2 cores and verified tree payloads."""
from pathlib import Path
import argparse, copy, hashlib, json, zipfile

ROOT=Path(__file__).resolve().parents[1]
WORK=ROOT/'build/horizon-083'
OLD=ROOT/'build/preview24/release-r76'
NEW=ROOT/'build/preview24/release-r77'
ASSETS=ROOT/'apps/horizon/Assets'
BUILD=ROOT/'build/windows-live'
PACK=WORK/'forest/payload'

def sha(p):
    with p.open('rb') as f:return hashlib.file_digest(f,'sha256').hexdigest()
def read(p):return json.loads(p.read_text(encoding='utf-8-sig'))
def encoded(v):return (json.dumps(v,ensure_ascii=False,indent=2)+'\n').encode('utf-8')
def write(p,v):p.parent.mkdir(parents=True,exist_ok=True);p.write_bytes(encoded(v))

def seed_ultra():
    catalog=read(ASSETS/'settings.json')
    ultra=next(p for p in catalog['presets'] if p['name']=='Ultra')
    values={s['key']:s['defaultValue'] for s in catalog['settings']};values.update(ultra['values'])
    assert values['RVK_TreeFar']==values['RVK_TreeFade']==1
    body='[Horizon]\r\nFirstInstallPreset=Ultra\r\n\r\n[Renderer]\r\n'+''.join(f'{k}={v:.9g}\r\n' for k,v in values.items())
    path=WORK/'first-install-ultra.ini';path.write_bytes(body.encode('ascii'));return path

def tree_cache(client, allowed_assets):
    aliases=read(WORK/'TREE-CACHE-ALIASES.json')['aliases']
    rows=[];payload={}
    for line in (WORK/'tree-recipes.tsv').read_text().splitlines()[1:]:
        fields=line.split('\t');assert len(fields)==11
        if any(p and p not in allowed_assets for p in fields[1:]):continue
        original=fields[0];key=aliases[original]
        source=client/'randy-vk/cache/materials'/f'{original}.rvkm'
        canonical=client/'randy-vk/cache/materials'/f'{key}.rvkm'
        # Only the source-key and its checksum may differ. All stored mip bytes,
        # quality limits, dimensions and material flags must match exactly.
        a=bytearray(source.read_bytes());b=bytearray(canonical.read_bytes())
        for data in (a,b):data[8:16]=b'\0'*8;data[32:40]=b'\0'*8
        assert a==b, f'Non-identical prepared material alias: {original} -> {key}'
        fields[0]=key;rows.append('\t'.join(fields))
        payload[f'randy-vk/cache/materials/{key}.rvkm']=canonical.read_bytes()
    assert rows
    payload['randy-vk/cache/materials/tree-recipes.tsv']=('RVK-RECIPES-1\n'+'\n'.join(rows)+'\n').encode()
    return payload,len(rows)

def package(commit,source_manifest,client,replace=False):
    assert len(commit)==40 and source_manifest.is_file()
    old_engine=read(ASSETS/'engine.json');assert old_engine['revision'] in (76,77)
    seed=seed_ultra()
    names=['install-live.ps1','setup-safety.ps1','material-cache.ps1']
    replacements={n:(ROOT/'tools'/n).read_bytes() for n in names}
    for name in ['README.md','RELEASE-NOTES.md','THIRD-PARTY-NOTICES.md','docs/settings.md','docs/trees-083-preview.md']:
        replacements[name]=(ROOT/name).read_bytes()
    replacements.update({'ao-vk.dll':(BUILD/'ao-vk.dll').read_bytes(),
        'ao-vk-cache-warm.exe':(BUILD/'ao-vk-cache-warm.exe').read_bytes(),'first-install-ultra.ini':seed.read_bytes()})
    tree_root=PACK/'randy-vk/packs/ao-trees-083-preview'
    library=read(tree_root/'tree-library.json')
    paths=[p for p in tree_root.iterdir() if p.is_file()]
    # Authoring may retain superseded templates. Only indexed, audited meshes
    # belong to this release; no unrelated scratch template is shipped.
    for asset in library['assets']:
        p=tree_root/asset['file'];assert sha(p)==asset['sha256'];paths.append(p)
    trees={p.relative_to(PACK).as_posix():p.read_bytes() for p in paths}
    assert sum(k.endswith('.rvt') for k in trees)==398
    assert not any('audio/' in k for k in trees)
    replacements.update(trees)
    NEW.mkdir(parents=True,exist_ok=True);archives=[]
    for edition in ['full-setup','lite']:
        stem='ao-vk-live-0.6.0-preview.24-windows-x86-'+edition
        source=OLD/(stem+'.zip');target=NEW/(stem+'.zip')
        if target.exists():
            assert replace and target.resolve().parent==NEW.resolve()
            target.unlink() # This unpublished r77 archive only.
        with zipfile.ZipFile(source) as original:
            mn=next(n for n in original.namelist() if n.count('/')==1 and n.endswith('/manifest.json'))
            top=mn.split('/')[0];previous=json.loads(original.read(mn));current=copy.deepcopy(previous)
            assert previous['candidateRevision']==76 and previous['releaseVersion']=='0.8.2'
            current.update(candidateRevision=77,setupRevision=23,releaseVersion='0.8.3',candidateStatus='stable',
                publicDistributionApproved=True,privateTest=False,localEnvironmentTrial=False,sourceCommit=commit,
                rendererSourceManifestSha256=sha(source_manifest),sourceManifestSha256=sha(source_manifest))
            current['addon']['ao-vk.dll']=sha(BUILD/'ao-vk.dll');current['cacheWarmup']['sha256']=sha(BUILD/'ao-vk-cache-warm.exe')
            assert not previous.get('nativeAudio');current.pop('nativeAudio',None)
            current['firstInstallPreset']=dict(name='Ultra',file=seed.name,sha256=sha(seed),onlyWithoutExistingReceiptOrSettings=True)
            allowed=set(current['assets'])|set(trees)
            cache,recipe_count=tree_cache(client,allowed)
            extra=dict(replacements);extra.update(cache)
            for name,body in extra.items():
                digest=hashlib.sha256(body).hexdigest();current['payload'][name]=digest
                if name.startswith('randy-vk/'):current['assets'][name]=digest
            new_files=len(cache)-1
            if edition=='full-setup':
                current['preparedMaterials']['additionalCatalogs']=['randy-vk/cache/materials/tree-recipes.tsv']
                current['preparedMaterials']['files']+=new_files;current['preparedMaterials']['recipes']+=recipe_count
            else:
                current['preparedMaterials']=dict(format=1,catalog='randy-vk/cache/materials/tree-recipes.tsv',payloadFormat=4,
                    files=new_files,recipes=recipe_count,portable=True)
            for known in [previous['addon'],{'ao-vk.dll':'b8393d4c07131bb855a7e2bec5295595bd68ae65a2e36f9fb8768893cded83d1'}]:
                if not any(x.get('ao-vk.dll')==known['ao-vk.dll'] for x in current['previousAddons']):current['previousAddons'].append(known)
            current['installBytes']=previous.get('installBytes',0)+sum(len(v) for v in trees.values())+sum(len(v) for v in cache.values())
            pending=dict(extra)
            with zipfile.ZipFile(target,'w',compression=zipfile.ZIP_DEFLATED,compresslevel=6,allowZip64=True) as output:
                for info in original.infolist():
                    rel=info.filename[len(top)+1:]
                    if info.filename==mn:body=encoded(current)
                    elif rel in pending:body=pending.pop(rel)
                    else:body=original.read(info)
                    output.writestr(info,body)
                for name,body in sorted(pending.items()):output.writestr(top+'/'+name,body)
            assert current.get('materialParts')==previous.get('materialParts')
            assert current.get('materialDownload')==previous.get('materialDownload')
            assert {k:v for k,v in current['assets'].items() if k.startswith('randy-vk/audio/')}=={k:v for k,v in previous['assets'].items() if k.startswith('randy-vk/audio/')}
            if edition=='full-setup':
                with zipfile.ZipFile(target) as check:
                    assert hashlib.sha256(check.read(top+'/randy-vk/cache/materials/recipes.tsv')).hexdigest()==previous['assets']['randy-vk/cache/materials/recipes.tsv']
        with zipfile.ZipFile(target) as archive:
            assert archive.testzip() is None
            for name,body in extra.items():assert hashlib.sha256(archive.read(top+'/'+name)).hexdigest()==hashlib.sha256(body).hexdigest()
        assert target.stat().st_size+16*1024*1024<512*1024*1024,'Existing updater download limit exceeded'
        write(NEW/stem/'manifest.json',current)
        archives.append(dict(edition=edition,path=str(target),sha256=sha(target),bytes=target.stat().st_size,
            newPreparedRecipes=recipe_count,newPreparedPayloads=new_files,textureCompanionsUnchanged=True))
        print('Packaged',edition,archives[-1],flush=True)
    full=archives[0]
    engine=dict(old_engine,revision=77,version='0.8.3',fullSetupBytes=full['bytes'],fullSetupSha256=full['sha256'],
        rendererSha256=sha(BUILD/'ao-vk.dll'),cacheWarmSha256=sha(BUILD/'ao-vk-cache-warm.exe'),sourceCommit=commit,
        rendererSourceManifestSha256=sha(source_manifest),privateTest=False)
    write(ASSETS/'engine.json',engine)
    catalog=read(ASSETS/'settings.json');catalog['rendererRevision']=77;write(ASSETS/'settings.json',catalog)
    versions=read(ASSETS/'graphics-versions.json');versions[engine['rendererSha256']]='r77 (0.8.3)';write(ASSETS/'graphics-versions.json',versions)
    write(WORK/'CORE.json',dict(engine=engine,archives=archives,textureCompanionsUnchanged=True))

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--source-commit',required=True)
    p.add_argument('--source-manifest',type=Path,required=True);p.add_argument('--client',type=Path,required=True)
    p.add_argument('--replace-unpublished',action='store_true');a=p.parse_args()
    package(a.source_commit,a.source_manifest,a.client,a.replace_unpublished)
