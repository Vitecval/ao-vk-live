"""Package 0.8.1 from the pinned 0.8.0 core, reusing texture companions."""
from pathlib import Path
import argparse,copy,gzip,hashlib,json,shutil,zipfile

ROOT=Path(__file__).resolve().parents[1]
WORK=ROOT/'build/horizon-081'
OLD=ROOT/'build/preview24/release-r74'
NEW=ROOT/'build/preview24/release-r75'
ASSETS=ROOT/'apps/horizon/Assets'
BUILD=ROOT/'build/reports-080-followup/x86'

def sha(p):
    with p.open('rb') as f:return hashlib.file_digest(f,'sha256').hexdigest()
def read(p):return json.loads(p.read_text(encoding='utf-8-sig'))
def encoded(value):return (json.dumps(value,ensure_ascii=False,indent=2)+'\n').encode('utf-8')
def write(p,value):p.parent.mkdir(parents=True,exist_ok=True);p.write_bytes(encoded(value))

def stage_sound():
    plan=read(ROOT/'build/sound-local-test/gameplay-plan.json')
    catalog={x['path']:x for x in read(ROOT/'SoundRework/catalog/asset_catalog.json')}
    rows=[];sources={};folder=WORK/'sound-payload'
    for item in plan:
        asset='randy-vk/audio/effects/'+item['target']
        source=ROOT/'build/sound-local-test/gameplay'/item['target']
        assert sha(source)==item['after_sha256']
        target=folder/asset;target.parent.mkdir(parents=True,exist_ok=True);shutil.copyfile(source,target)
        rows.append(dict(path=item['target'],asset=asset,originalSha256=item['before_sha256'],sha256=item['after_sha256'],source=item['source'],sourceSha256=item['source_sha256'],purpose=item['purpose']))
        c=catalog[item['source']]
        sources[item['source']]={k:c[k] for k in ['path','sha256','category','license','provenance','source_credits','attribution'] if k in c}
    report=dict(format=1,version='0.8.1',experimental=True,publicDistributionAuthorized=True,
                actualListeningApproval=False,runtimeEventVerified=False,originalGameAudioIncluded=False,
                gameplayAssignments=rows,sourceFiles=list(sources.values()),
                scope='Native gameplay filename assignments; ambience toggle remains separate. No music, creature or dialogue event assignments.')
    write(ROOT/'release/sound-overhaul-081.json',report)
    write(folder/'randy-vk/audio/effects/manifest.json',report)
    credits={'Rubi-Ka Horizon sound overhaul 0.8.1 — experimental gameplay deliveries',
             'Original procedural sound design and synthesis by the AO-VK SoundRework project.',
             'No original game recordings are distributed. Each player\'s own originals are retained locally for restoration.'}
    for source in sources.values():
        values=source.get('source_credits',[])
        if isinstance(values,str):values=[values]
        credits.update(str(x) for x in values)
        if source.get('attribution'):credits.add(str(source['attribution']))
    (folder/'randy-vk/audio/effects/CREDITS.txt').write_text('\n\n'.join(sorted(credits))+'\n',encoding='utf-8')
    print(json.dumps(dict(gameplayFiles=len(rows),sourceFiles=len(sources),bytes=sum(p.stat().st_size for p in folder.rglob('*') if p.is_file()))))

def seed_ultra():
    catalog=read(ASSETS/'settings.json')
    ultra=next(p for p in catalog['presets'] if p['name']=='Ultra')
    values={s['key']:s['defaultValue'] for s in catalog['settings']};values.update(ultra['values'])
    text='[Horizon]\r\nFirstInstallPreset=Ultra\r\n\r\n[Renderer]\r\n'+''.join(f'{key}={value:.9g}\r\n' for key,value in values.items())
    p=WORK/'first-install-ultra.ini';p.parent.mkdir(parents=True,exist_ok=True);p.write_bytes(text.encode('ascii'))
    assert all(float(dict(line.split('=',1) for line in text.splitlines() if line.startswith('RVK_'))[k])==v for k,v in ultra['values'].items())
    return p

def package(source_commit,source_manifest,replace_unpublished=False):
    assert len(source_commit)==40
    old_engine=read(ASSETS/'engine.json');assert old_engine['revision'] in [74,75]
    sound=read(ROOT/'release/sound-overhaul-081.json');seed=seed_ultra()
    replacements={name:(ROOT/'tools'/name).read_bytes() for name in ['install-live.ps1','setup-safety.ps1','native-audio.ps1']}
    replacements.update({name:(ROOT/name).read_bytes() for name in ['README.md','RELEASE-NOTES.md','THIRD-PARTY-NOTICES.md']})
    replacements.update({'ao-vk.dll':(BUILD/'ao-vk.dll').read_bytes(),'ao-vk-cache-warm.exe':(BUILD/'ao-vk-cache-warm.exe').read_bytes(),'first-install-ultra.ini':seed.read_bytes()})
    for p in (WORK/'sound-payload').rglob('*'):
        if p.is_file():replacements[p.relative_to(WORK/'sound-payload').as_posix()]=p.read_bytes()
    NEW.mkdir(parents=True,exist_ok=True)
    archives=[]
    for edition in ['full-setup','lite']:
        stem='ao-vk-live-0.6.0-preview.24-windows-x86-'+edition
        source=OLD/(stem+'.zip');target=NEW/(stem+'.zip')
        if target.exists():
            assert replace_unpublished and target.resolve().parent==NEW.resolve(),'Refusing to overwrite an already prepared archive'
            target.unlink() # only this unpublished r75 build; r74 remains untouched
        with zipfile.ZipFile(source) as original:
            manifest_name=next(n for n in original.namelist() if n.count('/')==1 and n.endswith('/manifest.json'))
            top=manifest_name.split('/')[0];previous=json.loads(original.read(manifest_name));current=copy.deepcopy(previous)
            assert previous['candidateRevision']==74 and previous['releaseVersion']=='0.8.0'
            current.update(candidateRevision=75,setupRevision=21,releaseVersion='0.8.1',candidateStatus='stable',publicDistributionApproved=True,privateTest=False,localEnvironmentTrial=False,sourceCommit=source_commit,rendererSourceManifestSha256=sha(source_manifest),sourceManifestSha256=sha(source_manifest))
            current['addon']['ao-vk.dll']=sha(BUILD/'ao-vk.dll')
            current['cacheWarmup']['sha256']=sha(BUILD/'ao-vk-cache-warm.exe')
            current['nativeAudio']=[{k:r[k] for k in ['path','asset','originalSha256','sha256']} for r in sound['gameplayAssignments']]
            current['firstInstallPreset']=dict(name='Ultra',file='first-install-ultra.ini',sha256=sha(seed),onlyWithoutExistingReceiptOrSettings=True)
            for name,body in replacements.items():
                digest=hashlib.sha256(body).hexdigest();current['payload'][name]=digest
                if name.startswith('randy-vk/'):
                    current['assets'][name]=digest
            # The existing renderer remains a recognized upgrade source.
            if not any(x.get('ao-vk.dll')==previous['addon']['ao-vk.dll'] for x in current['previousAddons']):current['previousAddons'].append(previous['addon'])
            current['installBytes']=previous.get('installBytes',0)+sum(len(v) for k,v in replacements.items() if k.startswith('randy-vk/audio/effects/'))
            pending=dict(replacements)
            with zipfile.ZipFile(target,'w',compression=zipfile.ZIP_DEFLATED,compresslevel=6,allowZip64=True) as output:
                for info in original.infolist():
                    relative=info.filename[len(top)+1:]
                    if info.filename==manifest_name:body=encoded(current)
                    elif relative in pending:body=pending.pop(relative)
                    else:body=original.read(info)
                    output.writestr(info,body)
                for name,body in sorted(pending.items()):output.writestr(top+'/'+name,body)
            assert current.get('materialParts')==previous.get('materialParts') and current.get('materialDownload')==previous.get('materialDownload')
        with zipfile.ZipFile(target) as archive:
            assert archive.testzip() is None
            for name,body in replacements.items():assert hashlib.sha256(archive.read(top+'/'+name)).digest()==hashlib.sha256(body).digest()
            assert json.loads(archive.read(manifest_name))==current
        folder=NEW/stem;folder.mkdir(exist_ok=True);write(folder/'manifest.json',current)
        archives.append(dict(edition=edition,path=str(target),sha256=sha(target),bytes=target.stat().st_size,textureCompanionsUnchanged=True))
        print('Packaged',edition,target.stat().st_size,flush=True)
    full=archives[0]
    engine=dict(old_engine,revision=75,version='0.8.1',fullSetupBytes=full['bytes'],fullSetupSha256=full['sha256'],rendererSha256=sha(BUILD/'ao-vk.dll'),cacheWarmSha256=sha(BUILD/'ao-vk-cache-warm.exe'),sourceCommit=source_commit,rendererSourceManifestSha256=sha(source_manifest),privateTest=False)
    write(ASSETS/'engine.json',engine)
    catalog=read(ASSETS/'settings.json');catalog['rendererRevision']=75;write(ASSETS/'settings.json',catalog)
    versions=read(ASSETS/'graphics-versions.json');versions[engine['rendererSha256']]='r75 (0.8.1)';write(ASSETS/'graphics-versions.json',versions)
    write(WORK/'CORE.json',dict(engine=engine,archives=archives,textureCompanionsUnchanged=True))

if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('action',choices=['stage-sound','package']);p.add_argument('--source-commit');p.add_argument('--source-manifest',type=Path);p.add_argument('--replace-unpublished',action='store_true');a=p.parse_args()
    stage_sound() if a.action=='stage-sound' else package(a.source_commit,a.source_manifest,a.replace_unpublished)
